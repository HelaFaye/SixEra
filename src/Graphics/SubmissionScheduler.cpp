// Submission scheduling concepts adapted from HelaFaye/Belobug-HUD-Audit-Handoff
// (VIctory), commit 8f27949d74de1da2caf8aa597fdcd328b85ea906, paths:
// crates/victory-gpu/src/list/thin.rs and crates/victory-gpu/src/queue/behind.rs.
// Source workspace licence: GPL-3.0-or-later; see the paired header for attribution.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "SubmissionScheduler.h"

#include <algorithm>
#include <condition_variable>
#include <deque>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace OpenEra::Graphics
{
namespace
{
const void*& CurrentScheduler() noexcept
{
    static thread_local const void* currentScheduler = nullptr;
    return currentScheduler;
}

class ActiveSchedulerScope final
{
public:
    explicit ActiveSchedulerScope(const void* scheduler) noexcept
        : m_previous(CurrentScheduler())
    {
        CurrentScheduler() = scheduler;
    }

    ~ActiveSchedulerScope() { CurrentScheduler() = m_previous; }

    ActiveSchedulerScope(const ActiveSchedulerScope&) = delete;
    ActiveSchedulerScope& operator=(const ActiveSchedulerScope&) = delete;
    ActiveSchedulerScope(ActiveSchedulerScope&&) = delete;
    ActiveSchedulerScope& operator=(ActiveSchedulerScope&&) = delete;

private:
    const void* m_previous;
};
} // namespace

class SubmissionScheduler::Impl
{
public:
    enum class State : std::uint8_t
    {
        Running,
        Draining,
        Cancelling,
        Failed,
        Stopped,
    };

    struct Pending
    {
        Sequence Number = 0;
        size_t Bytes = 0;
        PrepareFunction Prepare;
    };

    struct Ready
    {
        Sequence Number = 0;
        size_t Bytes = 0;
        PreparedSubmission Submission;
        std::exception_ptr Error;
    };

    explicit Impl(Options options)
        : m_options(options)
    {
        if (m_options.WorkerCount == 0 || m_options.MaxOutstandingBatches == 0 || m_options.MaxOutstandingBytes == 0)
        {
            throw std::invalid_argument("submission scheduler limits must be non-zero");
        }

        // The ready vector never grows beyond the admitted-batch cap. This
        // avoids allocating while workers hand prepared operations to the
        // ordered submitter.
        m_ready.resize(m_options.MaxOutstandingBatches);

        try
        {
            m_workers.reserve(m_options.WorkerCount);
            for (size_t i = 0; i < m_options.WorkerCount; ++i)
            {
                m_workers.emplace_back([this]() noexcept { WorkerLoop(); });
            }
            m_submitter = std::thread([this]() noexcept { SubmitLoop(); });
        }
        catch (...)
        {
            {
                const std::scoped_lock lock(m_mutex);
                m_state = State::Cancelling;
                m_cancelledFrom = m_nextSubmitSequence;
            }
            m_stopSource.request_stop();
            m_changed.notify_all();
            for (std::thread& worker : m_workers)
            {
                if (worker.joinable())
                {
                    worker.join();
                }
            }
            if (m_submitter.joinable())
            {
                m_submitter.join();
            }
            throw;
        }
    }

    ~Impl() = default;

    std::optional<Sequence> Enqueue(size_t retainedBytes, PrepareFunction prepare)
    {
        if (IsOwnThread())
        {
            throw std::logic_error("submission scheduler cannot enqueue from one of its callbacks");
        }
        if (!prepare)
        {
            throw std::invalid_argument("submission preparation callback is empty");
        }
        if (retainedBytes > m_options.MaxOutstandingBytes)
        {
            return std::nullopt;
        }

        std::unique_lock lock(m_mutex);
        m_changed.wait(lock,
                       [this, retainedBytes]
                       {
                           return m_state != State::Running ||
                                  (m_outstandingBatches < m_options.MaxOutstandingBatches &&
                                   retainedBytes <= m_options.MaxOutstandingBytes - m_outstandingBytes);
                       });
        if (m_state != State::Running || m_nextSequence == std::numeric_limits<Sequence>::max())
        {
            return std::nullopt;
        }

        const Sequence sequence = m_nextSequence;
        // Increment the ticket only after the queue accepted ownership.
        m_pending.push_back(Pending{.Number = sequence, .Bytes = retainedBytes, .Prepare = std::move(prepare)});
        ++m_nextSequence;
        ++m_outstandingBatches;
        m_outstandingBytes += retainedBytes;
        lock.unlock();
        m_changed.notify_all();
        return sequence;
    }

    WaitResult Wait(Sequence sequence)
    {
        if (IsOwnThread())
        {
            throw std::logic_error("submission scheduler cannot wait from one of its callbacks");
        }
        std::unique_lock lock(m_mutex);
        if (sequence >= m_nextSequence)
        {
            return WaitResult::UnknownTicket;
        }

        m_changed.wait(
            lock,
            [this, sequence]
            {
                return sequence < m_nextSubmitSequence || (m_state == State::Failed && sequence >= m_failedSequence) ||
                       ((m_state == State::Cancelling || m_state == State::Stopped) && sequence >= m_cancelledFrom);
            });

        if (sequence < m_nextSubmitSequence)
        {
            return WaitResult::Submitted;
        }
        if (m_state == State::Failed && sequence == m_failedSequence)
        {
            return WaitResult::Failed;
        }
        return WaitResult::Cancelled;
    }

    void Shutdown(ShutdownMode mode)
    {
        if (IsOwnThread())
        {
            throw std::logic_error("submission scheduler cannot shut down from one of its callbacks");
        }

        bool cancelPending = false;
        {
            const std::scoped_lock lock(m_mutex);
            if (mode == ShutdownMode::Drain && m_state == State::Running)
            {
                m_state = State::Draining;
            }
            else if (mode == ShutdownMode::CancelPending && (m_state == State::Running || m_state == State::Draining))
            {
                m_state = State::Cancelling;
                // A sequence already claimed by the submitter is allowed to
                // finish. Everything after it is cancelled.
                m_cancelledFrom = m_submitting ? m_submittingSequence + 1 : m_nextSubmitSequence;
                for (const Pending& item : m_pending)
                {
                    ReleaseOutstandingLocked(item.Bytes);
                }
                m_pending.clear();
                cancelPending = true;
            }
        }

        if (cancelPending)
        {
            m_stopSource.request_stop();
            for (auto& slot : m_ready)
            {
                PreparedSubmission submission;
                {
                    const std::scoped_lock lock(m_mutex);
                    if (!slot)
                    {
                        continue;
                    }
                    ReleaseOutstandingLocked(slot->Bytes);
                    submission = std::move(slot->Submission);
                    slot.reset();
                }
                CancelWork(submission);
            }
        }
        m_changed.notify_all();

        const std::scoped_lock joinLock(m_joinMutex);
        for (std::thread& worker : m_workers)
        {
            if (worker.joinable())
            {
                worker.join();
            }
        }
        if (m_submitter.joinable())
        {
            m_submitter.join();
        }
    }

    std::exception_ptr Failure() const
    {
        const std::scoped_lock lock(m_mutex);
        return m_failure ? m_failure : m_cleanupFailure;
    }

    bool IsOwnThread() const noexcept { return CurrentScheduler() == this; }

    void ReleaseOutstandingLocked(size_t bytes) noexcept
    {
        if (m_outstandingBatches != 0)
        {
            --m_outstandingBatches;
        }
        if (bytes <= m_outstandingBytes)
        {
            m_outstandingBytes -= bytes;
        }
        else
        {
            m_outstandingBytes = 0;
        }
    }

    void CancelWork(const PreparedSubmission& submission) noexcept
    {
        if (!submission.Cancel)
        {
            return;
        }
        try
        {
            submission.Cancel();
        }
        catch (...)
        {
            const std::scoped_lock lock(m_mutex);
            if (!m_cleanupFailure)
            {
                m_cleanupFailure = std::current_exception();
            }
        }
    }

    void WorkerLoop() noexcept
    {
        [[maybe_unused]] const ActiveSchedulerScope active(this);
        for (;;)
        {
            Pending item;
            {
                std::unique_lock lock(m_mutex);
                m_changed.wait(lock, [this]() noexcept { return !m_pending.empty() || m_state != State::Running; });
                if (m_state == State::Cancelling || m_state == State::Failed || m_state == State::Stopped)
                {
                    return;
                }
                if (m_pending.empty())
                {
                    if (m_state == State::Draining)
                    {
                        return;
                    }
                    continue;
                }
                item = std::move(m_pending.front());
                m_pending.pop_front();
            }

            Ready ready;
            ready.Number = item.Number;
            ready.Bytes = item.Bytes;
            try
            {
                ready.Submission = item.Prepare(m_stopSource.get_token());
                if (!ready.Submission.Submit)
                {
                    throw std::logic_error("prepared submission has no submit callback");
                }
            }
            catch (...)
            {
                ready.Error = std::current_exception();
            }

            bool cancelled = false;
            PreparedSubmission cancelledSubmission;
            {
                const std::scoped_lock lock(m_mutex);
                cancelled = m_state == State::Cancelling || m_state == State::Failed || m_state == State::Stopped;
                if (cancelled)
                {
                    ReleaseOutstandingLocked(item.Bytes);
                    cancelledSubmission = std::move(ready.Submission);
                }
                else
                {
                    const auto emptySlot = std::ranges::find_if(m_ready, [](const std::optional<Ready>& existing)
                                                                { return !existing.has_value(); });
                    if (emptySlot == m_ready.end())
                    {
                        std::terminate();
                    }
                    emptySlot->emplace(std::move(ready));
                }
            }
            if (cancelled)
            {
                CancelWork(cancelledSubmission);
            }
            m_changed.notify_all();
        }
    }

    void Fail(const Ready& current, const std::exception_ptr& error) noexcept
    {
        {
            const std::scoped_lock lock(m_mutex);
            m_state = State::Failed;
            m_failedSequence = current.Number;
            m_cancelledFrom = current.Number + 1;
            m_failure = error;
            m_submitting = false;
            ReleaseOutstandingLocked(current.Bytes);
            for (const Pending& item : m_pending)
            {
                ReleaseOutstandingLocked(item.Bytes);
            }
            m_pending.clear();
        }
        m_stopSource.request_stop();
        CancelWork(current.Submission);
        for (auto& slot : m_ready)
        {
            PreparedSubmission submission;
            {
                const std::scoped_lock lock(m_mutex);
                if (!slot)
                {
                    continue;
                }
                ReleaseOutstandingLocked(slot->Bytes);
                submission = std::move(slot->Submission);
                slot.reset();
            }
            CancelWork(submission);
        }
        m_changed.notify_all();
    }

    void FailWait(const std::exception_ptr& error) noexcept
    {
        {
            const std::scoped_lock lock(m_mutex);
            if (m_state != State::Failed)
            {
                m_state = State::Failed;
                m_failedSequence = m_nextSubmitSequence;
                m_cancelledFrom = m_nextSubmitSequence;
            }
            if (!m_failure)
            {
                m_failure = error;
            }
            m_submitting = false;
            for (const Pending& item : m_pending)
            {
                ReleaseOutstandingLocked(item.Bytes);
            }
            m_pending.clear();
        }
        m_stopSource.request_stop();
        for (auto& slot : m_ready)
        {
            PreparedSubmission submission;
            {
                const std::scoped_lock lock(m_mutex);
                if (!slot)
                {
                    continue;
                }
                ReleaseOutstandingLocked(slot->Bytes);
                submission = std::move(slot->Submission);
                slot.reset();
            }
            CancelWork(submission);
        }
        m_changed.notify_all();
    }

    void SubmitLoop() noexcept
    {
        const ActiveSchedulerScope active(this);
        for (;;)
        {
            Ready current;
            std::exception_ptr waitFailure;
            bool hasCurrent = false;
            bool drained = false;
            {
                std::unique_lock lock(m_mutex);
                try
                {
                    m_changed.wait(lock,
                                   [this]
                                   {
                                       const bool nextReady = std::ranges::any_of(
                                           m_ready, [this](const std::optional<Ready>& item)
                                           { return item && item->Number == m_nextSubmitSequence; });
                                       return nextReady || m_state == State::Cancelling || m_state == State::Failed ||
                                              m_state == State::Stopped ||
                                              (m_state == State::Draining && m_outstandingBatches == 0);
                                   });
                }
                catch (...)
                {
                    waitFailure = std::current_exception();
                }

                if (!waitFailure)
                {
                    if (m_state == State::Cancelling || m_state == State::Failed || m_state == State::Stopped)
                    {
                        return;
                    }
                    if (m_state == State::Draining && m_outstandingBatches == 0)
                    {
                        m_state = State::Stopped;
                        drained = true;
                    }
                    else
                    {
                        const auto position =
                            std::ranges::find_if(m_ready, [this](const std::optional<Ready>& item)
                                                 { return item && item->Number == m_nextSubmitSequence; });
                        if (position != m_ready.end())
                        {
                            current = std::move(**position);
                            position->reset();
                            m_submitting = true;
                            m_submittingSequence = current.Number;
                            hasCurrent = true;
                        }
                    }
                }
            }

            if (waitFailure)
            {
                FailWait(waitFailure);
                return;
            }
            if (drained)
            {
                m_changed.notify_all();
                return;
            }
            if (!hasCurrent)
            {
                continue;
            }

            if (current.Error)
            {
                const std::exception_ptr error = current.Error;
                Fail(current, error);
                return;
            }

            try
            {
                if (current.Submission.BeforeSubmit)
                {
                    current.Submission.BeforeSubmit();
                }
                current.Submission.Submit();
            }
            catch (...)
            {
                Fail(current, std::current_exception());
                return;
            }

            bool stop = false;
            {
                const std::scoped_lock lock(m_mutex);
                m_submitting = false;
                m_nextSubmitSequence = current.Number + 1;
                ReleaseOutstandingLocked(current.Bytes);
                if (m_state == State::Draining && m_outstandingBatches == 0)
                {
                    m_state = State::Stopped;
                }
                stop = m_state == State::Cancelling || m_state == State::Stopped;
            }
            m_changed.notify_all();
            if (stop)
            {
                return;
            }
        }
    }

private:
    const Options m_options;
    mutable std::mutex m_mutex;
    std::mutex m_joinMutex;
    std::condition_variable m_changed;
    std::stop_source m_stopSource;
    State m_state = State::Running;
    std::deque<Pending> m_pending;
    std::vector<std::optional<Ready>> m_ready;
    std::vector<std::thread> m_workers;
    std::thread m_submitter;

    Sequence m_nextSequence = 0;
    Sequence m_nextSubmitSequence = 0;
    Sequence m_submittingSequence = 0;
    Sequence m_failedSequence = std::numeric_limits<Sequence>::max();
    Sequence m_cancelledFrom = std::numeric_limits<Sequence>::max();
    size_t m_outstandingBatches = 0;
    size_t m_outstandingBytes = 0;
    bool m_submitting = false;
    std::exception_ptr m_failure;
    std::exception_ptr m_cleanupFailure;
};

// Keep allocation failure observable to the caller instead of terminating during construction.
#pragma warning(suppress : 26455)
SubmissionScheduler::SubmissionScheduler()
    : SubmissionScheduler(Options{})
{
}

SubmissionScheduler::SubmissionScheduler(Options options)
    : m_impl(std::make_unique<Impl>(options))
{
}

SubmissionScheduler::~SubmissionScheduler() noexcept
{
    if (m_impl)
    {
        try
        {
            m_impl->Shutdown(ShutdownMode::CancelPending);
        }
        catch (...)
        {
            std::terminate();
        }
    }
}

std::optional<SubmissionScheduler::Sequence> SubmissionScheduler::Enqueue(size_t retainedBytes, PrepareFunction prepare)
{
    return m_impl->Enqueue(retainedBytes, std::move(prepare));
}

SubmissionScheduler::WaitResult SubmissionScheduler::Wait(Sequence sequence)
{
    return m_impl->Wait(sequence);
}

void SubmissionScheduler::Shutdown(ShutdownMode mode)
{
    m_impl->Shutdown(mode);
}

std::exception_ptr SubmissionScheduler::Failure() const
{
    return m_impl->Failure();
}
} // namespace OpenEra::Graphics
