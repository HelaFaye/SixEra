#include "CommandRecorder.h"

#include <algorithm>
#include <cassert>
#include <exception>
#include <limits>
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

CommandRecordingRetirement::Ticket::Ticket(CommandRecordingRetirement& owner, std::unique_lock<std::mutex>&& lock,
                                           std::vector<std::shared_ptr<CommandRecorder>>&& segments,
                                           std::vector<std::shared_ptr<void>>&& additionalCaptures) noexcept
    : m_owner(&owner)
    , m_lock(std::move(lock))
    , m_segments(std::move(segments))
    , m_additionalCaptures(std::move(additionalCaptures))
{
}

CommandRecordingRetirement::Ticket::Ticket(Ticket&& other) noexcept
    : m_owner(std::exchange(other.m_owner, nullptr))
    , m_lock(std::move(other.m_lock))
    , m_segments(std::move(other.m_segments))
    , m_additionalCaptures(std::move(other.m_additionalCaptures))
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

void CommandRecordingRetirement::Ticket::Commit(uint64_t fenceValue) noexcept
{
    if (!m_submitted || fenceValue == 0)
    {
        Quarantine();
        return;
    }
    Finish(false, fenceValue);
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
        Entry entry{
            .FenceValue = fenceValue,
            .Quarantined = quarantined,
            .Segments = std::move(m_segments),
            .AdditionalCaptures = std::move(m_additionalCaptures),
        };
        static_assert(std::is_nothrow_move_constructible_v<Entry>);
        // Prepare reserved one entry while holding this same lock. Growth is not expected
        // after native execution; if the invariant is violated, stop rather than unwind and
        // release captures that may still be GPU-visible.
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
    if (m_lock.owns_lock())
    {
        std::mutex* const mutex = m_lock.release();
        assert(mutex != nullptr);
        mutex->unlock();
    }
}

std::optional<CommandRecordingRetirement::Ticket> CommandRecordingRetirement::Prepare(
    std::vector<std::shared_ptr<CommandRecorder>> segments,
    std::vector<std::shared_ptr<void>> additionalCaptures) noexcept
{
    try
    {
        std::unique_lock lock(m_mutex);
        if (m_entries.size() == m_entries.max_size())
        {
            return std::nullopt;
        }
        m_entries.reserve(m_entries.size() + 1);
        Ticket ticket(*this, std::move(lock), std::move(segments), std::move(additionalCaptures));
        return {std::move(ticket)};
    }
    catch (...)
    {
        return std::nullopt;
    }
}

size_t CommandRecordingRetirement::RetireCompleted(uint64_t completedFenceValue) noexcept
{
    try
    {
        const std::scoped_lock lock(m_mutex);
        if (completedFenceValue == std::numeric_limits<uint64_t>::max())
        {
            for (Entry& entry : m_entries)
            {
                entry.Quarantined = true;
            }
            return 0;
        }

        const size_t previous = m_entries.size();
        struct IsCompleted
        {
            uint64_t FenceValue;

            bool operator()(const Entry& entry) const noexcept
            {
                return !entry.Quarantined && entry.FenceValue != 0 && entry.FenceValue <= FenceValue;
            }
        };
        std::erase_if(m_entries, IsCompleted{completedFenceValue});
        return previous - m_entries.size();
    }
    catch (...)
    {
        return 0;
    }
}

void CommandRecordingRetirement::QuarantineAll() noexcept
{
    // A lock failure cannot safely degrade to releasing potentially submitted captures.
    // This noexcept path therefore fails closed rather than swallowing the error.
    const std::scoped_lock lock(m_mutex);
    for (Entry& entry : m_entries)
    {
        entry.Quarantined = true;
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
