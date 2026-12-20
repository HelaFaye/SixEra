#include "CommandRecorder.h"

#include <cassert>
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

bool CommandListRecording::ResetAfterFence() noexcept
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
} // namespace OpenEra::Graphics
