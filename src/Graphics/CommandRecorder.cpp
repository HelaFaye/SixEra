#include "CommandRecorder.h"

#include <algorithm>
#include <cassert>
#include <exception>
#include <limits>
#include <new>
#include <stdexcept>

namespace OpenEra::Graphics
{
CommandRecordingBudget::CommandRecordingBudget(size_t maxBytes) noexcept
    : m_maxBytes(maxBytes)
{
}

bool CommandRecordingBudget::TryReserve(size_t bytes) noexcept
{
    size_t used = m_usedBytes.load(std::memory_order_relaxed);
    for (;;)
    {
        if (used > m_maxBytes || bytes > m_maxBytes - used)
        {
            return false;
        }
        if (m_usedBytes.compare_exchange_weak(used, used + bytes, std::memory_order_acq_rel, std::memory_order_relaxed))
        {
            return true;
        }
    }
}

void CommandRecordingBudget::Release(size_t bytes) noexcept
{
    const size_t previous = m_usedBytes.fetch_sub(bytes, std::memory_order_acq_rel);
    assert(previous >= bytes);
}

CommandRecordingBudgetReservation::CommandRecordingBudgetReservation(std::shared_ptr<CommandRecordingBudget> budget,
                                                                     size_t bytes) noexcept
{
    if (budget != nullptr && budget->TryReserve(bytes))
    {
        m_budget = std::move(budget);
        m_bytes = bytes;
    }
}

CommandRecordingBudgetReservation::CommandRecordingBudgetReservation(CommandRecordingBudgetReservation&& other) noexcept
    : m_budget(std::move(other.m_budget))
    , m_bytes(std::exchange(other.m_bytes, 0))
{
}

CommandRecordingBudgetReservation& CommandRecordingBudgetReservation::operator=(
    CommandRecordingBudgetReservation&& other) noexcept
{
    if (this != &other)
    {
        Reset();
        m_budget = std::move(other.m_budget);
        m_bytes = std::exchange(other.m_bytes, 0);
    }
    return *this;
}

CommandRecordingBudgetReservation::~CommandRecordingBudgetReservation() noexcept
{
    Reset();
}

void CommandRecordingBudgetReservation::Reset() noexcept
{
    if (m_budget != nullptr)
    {
        m_budget->Release(m_bytes);
        m_budget.reset();
        m_bytes = 0;
    }
}

size_t CommandRecordingBudget::MaxBytes() const noexcept
{
    return m_maxBytes;
}

size_t CommandRecordingBudget::UsedBytes() const noexcept
{
    return m_usedBytes.load(std::memory_order_acquire);
}

CommandRecorder::CommandRecorder(std::shared_ptr<CommandRecordingBudget> budget) noexcept
    : m_budget(std::move(budget))
{
    if (m_budget == nullptr)
    {
        m_state = State::Failed;
    }
}

CommandRecorder::~CommandRecorder() noexcept
{
    // Iterative teardown avoids recursive destruction of a long command chain.
    while (m_head != nullptr)
    {
        std::unique_ptr<Command> next = std::move(m_head->Next);
        m_head.reset();
        m_head = std::move(next);
    }
    m_tail = nullptr;

    if (m_budget != nullptr && m_accountedBytes != 0)
    {
        m_budget->Release(m_accountedBytes);
    }
}

bool CommandRecorder::Seal() noexcept
{
    if (m_state != State::Recording)
    {
        return false;
    }
    m_state = State::Sealed;
    return true;
}

void CommandRecorder::Replay()
{
    if (m_state != State::Sealed)
    {
        throw std::logic_error("A command recorder must be sealed before replay.");
    }

    m_state = State::Replaying;
    try
    {
        for (Command* command = m_head.get(); command != nullptr; command = command->Next.get())
        {
            command->Invoke();
        }
    }
    catch (...)
    {
        // Replaying native list operations is not transactional. A partial
        // replay must never be repeated against the same host list.
        m_state = State::Failed;
        throw;
    }
    m_state = State::Replayed;
}

CommandRecorder::State CommandRecorder::CurrentState() const noexcept
{
    return m_state;
}

size_t CommandRecorder::CommandCount() const noexcept
{
    return m_commandCount;
}

size_t CommandRecorder::AccountedBytes() const noexcept
{
    return m_accountedBytes;
}

CommandListRecording::CommandListRecording(std::shared_ptr<CommandRecordingBudget> budget) noexcept
    : m_budget(std::move(budget))
{
    if (m_budget == nullptr || !CreateActiveRecorder())
    {
        m_state = State::Failed;
    }
}

bool CommandListRecording::CreateActiveRecorder() noexcept
{
    if (m_budget == nullptr)
    {
        return false;
    }
    try
    {
        m_active = std::make_shared<CommandRecorder>(m_budget);
    }
    catch (...)
    {
        return false;
    }
    return true;
}

bool CommandListRecording::RetainAndReplayActive() noexcept
{
    if (m_active == nullptr)
    {
        return false;
    }
    if (m_active->CommandCount() == 0)
    {
        m_active.reset();
        return true;
    }

    try
    {
        m_retained.push_back(m_active);
    }
    catch (...)
    {
        m_state = State::Failed;
        return false;
    }

    if (!m_active->Seal())
    {
        m_state = State::Failed;
        return false;
    }
    try
    {
        m_active->Replay();
    }
    catch (...)
    {
        m_state = State::Failed;
        return false;
    }
    m_active.reset();
    return true;
}

bool CommandListRecording::Flush() noexcept
{
    if (m_state != State::Recording || m_active == nullptr)
    {
        return false;
    }
    if (m_active->CommandCount() == 0)
    {
        return true;
    }
    if (!RetainAndReplayActive() || !CreateActiveRecorder())
    {
        m_state = State::Failed;
        return false;
    }
    return true;
}

bool CommandListRecording::Finish() noexcept
{
    if (m_state == State::Finished)
    {
        return true;
    }
    if (m_state != State::Recording || m_active == nullptr)
    {
        return false;
    }
    if (!RetainAndReplayActive())
    {
        m_state = State::Failed;
        return false;
    }
    m_state = State::Finished;
    return true;
}

bool CommandListRecording::ResetAfterNativeReset() noexcept
{
    if (m_state != State::Finished && m_state != State::Failed)
    {
        return false;
    }
    m_active.reset();
    m_retained.clear();
    m_state = State::Recording;
    if (!CreateActiveRecorder())
    {
        m_state = State::Failed;
        return false;
    }
    return true;
}

CommandListRecording::State CommandListRecording::CurrentState() const noexcept
{
    return m_state;
}

size_t CommandListRecording::RetainedSegmentCount() const noexcept
{
    return m_retained.size();
}

bool CommandListRecording::AppendRetainedSegments(
    std::vector<std::shared_ptr<CommandRecorder>>& destination) const noexcept
{
    if (m_state != State::Finished || m_retained.size() > destination.max_size() - destination.size())
    {
        return false;
    }

    try
    {
        destination.reserve(destination.size() + m_retained.size());
        destination.insert(destination.end(), m_retained.begin(), m_retained.end());
        return true;
    }
    catch (...)
    {
        return false;
    }
}

CommandRecordingRetirement::CommandRecordingRetirement(std::shared_ptr<CommandRecordingBudget> budget,
                                                       uint64_t queueId)
    : m_queueId(queueId)
    , m_budget(std::move(budget))
{
    if (m_queueId == 0 || m_budget == nullptr)
    {
        throw std::bad_alloc();
    }

    constexpr size_t kEntryStorageBytes = kMaxInFlightBatches * sizeof(Entry);
    m_entryStorageReservation = CommandRecordingBudgetReservation(m_budget, kEntryStorageBytes);
    if (!m_entryStorageReservation.IsReserved())
    {
        throw std::bad_alloc();
    }
    m_entries.reserve(kMaxInFlightBatches);
    // Account for the allocator's actual capacity, not just the requested minimum.
    m_entryStorageReservation = {};
    m_entryStorageReservation = CommandRecordingBudgetReservation(m_budget, m_entries.capacity() * sizeof(Entry));
    if (!m_entryStorageReservation.IsReserved())
    {
        throw std::bad_alloc();
    }
}

CommandRecordingRetirement::Ticket::Ticket(CommandRecordingRetirement& owner, std::unique_lock<std::mutex>&& lock,
                                           std::vector<std::shared_ptr<CommandRecorder>>&& segments,
                                           std::vector<std::shared_ptr<void>>&& additionalCaptures,
                                           QueueCompletionCallback completionCallback, void* completionContext) noexcept
    : m_owner(&owner)
    , m_lock(std::move(lock))
    , m_segments(std::move(segments))
    , m_additionalCaptures(std::move(additionalCaptures))
    , m_completionCallback(completionCallback)
    , m_completionContext(completionContext)
{
}

CommandRecordingRetirement::Ticket::Ticket(Ticket&& other) noexcept
    : m_owner(std::exchange(other.m_owner, nullptr))
    , m_lock(std::move(other.m_lock))
    , m_segments(std::move(other.m_segments))
    , m_additionalCaptures(std::move(other.m_additionalCaptures))
    , m_completionCallback(std::exchange(other.m_completionCallback, nullptr))
    , m_completionContext(std::exchange(other.m_completionContext, nullptr))
    , m_submitted(std::exchange(other.m_submitted, false))
{
}

CommandRecordingRetirement::Ticket::~Ticket() noexcept
{
    // Once native execution may have occurred, abandoning the ticket must not
    // release captures without a proven completion point.
    Finish(true, 0);
}

void CommandRecordingRetirement::Ticket::MarkSubmitted() noexcept
{
    if (m_owner != nullptr && m_lock.owns_lock())
    {
        m_submitted = true;
    }
}

QueueCompletionToken CommandRecordingRetirement::Ticket::Commit(uint64_t fenceValue) noexcept
{
    if (!m_submitted || fenceValue == 0 || m_owner == nullptr)
    {
        Quarantine();
        return {};
    }

    const QueueCompletionToken token{.QueueId = m_owner->m_queueId, .FenceValue = fenceValue};
    Finish(false, fenceValue);
    return token;
}

void CommandRecordingRetirement::Ticket::Quarantine() noexcept
{
    Finish(true, 0);
}

void CommandRecordingRetirement::Ticket::Finish(bool quarantined, uint64_t fenceValue) noexcept
{
    if (m_owner == nullptr)
    {
        return;
    }

    if (m_submitted && m_lock.owns_lock())
    {
        QueueCompletionToken completionToken;
        if (!quarantined)
        {
            completionToken = {.QueueId = m_owner->m_queueId, .FenceValue = fenceValue};
        }
        Entry entry{
            .FenceValue = fenceValue,
            .Quarantined = quarantined,
            .CompletionToken = completionToken,
            .CompletionCallback = quarantined ? nullptr : m_completionCallback,
            .CompletionContext = quarantined ? nullptr : m_completionContext,
            .Segments = std::move(m_segments),
            .AdditionalCaptures = std::move(m_additionalCaptures),
        };
        static_assert(std::is_nothrow_move_constructible_v<Entry>);
        // Prepare fixed the table capacity before native execution. Growth is not
        // expected after submission; terminate rather than release GPU-visible owners.
        try
        {
            m_owner->m_entries.push_back(std::move(entry));
        }
        catch (...)
        {
            std::terminate();
        }
    }

    m_owner = nullptr;
    m_segments.clear();
    m_additionalCaptures.clear();
    m_completionCallback = nullptr;
    m_completionContext = nullptr;
    if (m_lock.owns_lock())
    {
        std::mutex* const mutex = m_lock.release();
        assert(mutex != nullptr);
        mutex->unlock();
    }
}

std::optional<CommandRecordingRetirement::Ticket> CommandRecordingRetirement::Prepare(
    std::vector<std::shared_ptr<CommandRecorder>> segments, std::vector<std::shared_ptr<void>> additionalCaptures,
    QueueCompletionCallback completionCallback, void* completionContext) noexcept
{
    if ((completionCallback == nullptr) != (completionContext == nullptr))
    {
        return std::nullopt;
    }

    try
    {
        std::unique_lock lock(m_mutex);
        if (m_deviceRemoved || m_entries.size() >= kMaxInFlightBatches)
        {
            return std::nullopt;
        }
        Ticket ticket(*this, std::move(lock), std::move(segments), std::move(additionalCaptures), completionCallback,
                      completionContext);
        return {std::move(ticket)};
    }
    catch (...)
    {
        return std::nullopt;
    }
}

size_t CommandRecordingRetirement::RetireCompleted(uint64_t completedFenceValue) noexcept
{
    static_assert(std::is_nothrow_move_constructible_v<Entry>);
    static_assert(std::is_nothrow_move_assignable_v<Entry>);

    size_t retiredCount = 0;
    for (;;)
    {
        Entry retiredEntry;
        bool found = false;
        try
        {
            std::unique_lock lock(m_mutex);
            if (completedFenceValue == std::numeric_limits<uint64_t>::max())
            {
                m_deviceRemoved = true;
                for (Entry& entry : m_entries)
                {
                    entry.Quarantined = true;
                    entry.CompletionCallback = nullptr;
                    entry.CompletionContext = nullptr;
                }
                return retiredCount;
            }

            m_completedFenceValue = std::max(m_completedFenceValue, completedFenceValue);
            const auto isCompleted = [this](const Entry& entry) noexcept
            {
                return !entry.Quarantined && entry.FenceValue != 0 &&
                       entry.FenceValue <= m_completedFenceValue;
            };
            const auto completed = std::find_if(m_entries.begin(), m_entries.end(), isCompleted);
            if (completed != m_entries.end())
            {
                retiredEntry = std::move(*completed);
                m_entries.erase(completed);
                found = true;
            }
        }
        catch (...)
        {
            // Failure to acquire the lock must retain every remaining owner.
            return retiredCount;
        }

        if (!found)
        {
            return retiredCount;
        }
        if (retiredEntry.CompletionCallback != nullptr)
        {
            retiredEntry.CompletionCallback(retiredEntry.CompletionContext, retiredEntry.CompletionToken);
        }
        // The entry and its budget reservation are destroyed outside m_mutex.
        ++retiredCount;
    }
}

bool CommandRecordingRetirement::IsComplete(QueueCompletionToken token) const noexcept
{
    if (!token.IsValid())
    {
        return false;
    }

    try
    {
        const std::scoped_lock lock(m_mutex);
        return !m_deviceRemoved && token.QueueId == m_queueId && token.FenceValue <= m_completedFenceValue;
    }
    catch (...)
    {
        return false;
    }
}

void CommandRecordingRetirement::QuarantineAll() noexcept
{
    // A lock failure cannot safely degrade to releasing potentially submitted captures.
    // This noexcept path therefore fails closed rather than swallowing the error.
    const std::scoped_lock lock(m_mutex);
    m_deviceRemoved = true;
    for (Entry& entry : m_entries)
    {
        entry.Quarantined = true;
        entry.CompletionCallback = nullptr;
        entry.CompletionContext = nullptr;
    }
}

size_t CommandRecordingRetirement::InFlightCount() const noexcept
{
    try
    {
        const std::scoped_lock lock(m_mutex);
        return static_cast<size_t>(
            std::ranges::count_if(m_entries, [](const Entry& entry) noexcept { return !entry.Quarantined; }));
    }
    catch (...)
    {
        return 0;
    }
}

size_t CommandRecordingRetirement::QuarantinedCount() const noexcept
{
    try
    {
        const std::scoped_lock lock(m_mutex);
        return static_cast<size_t>(
            std::ranges::count_if(m_entries, [](const Entry& entry) noexcept { return entry.Quarantined; }));
    }
    catch (...)
    {
        return 0;
    }
}

size_t CommandRecordingRetirement::BatchCount() const noexcept
{
    try
    {
        const std::scoped_lock lock(m_mutex);
        return m_entries.size();
    }
    catch (...)
    {
        return 0;
    }
}
} // namespace OpenEra::Graphics
