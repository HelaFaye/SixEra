// Submission scheduling concepts adapted from HelaFaye/Belobug-HUD-Audit-Handoff
// (VIctory), commit 8f27949d74de1da2caf8aa597fdcd328b85ea906, paths:
// crates/victory-gpu/src/list/thin.rs and crates/victory-gpu/src/queue/behind.rs.
// Source workspace licence: GPL-3.0-or-later; retain this attribution with the port.
// This is a native C++ adaptation for SixEra, not a verbatim copy.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <memory>
#include <optional>
#include <stop_token>

namespace OpenEra::Graphics
{
// A bounded worker-preparation pool with one ordered submitter. Create one
// instance per native D3D12 command queue: sequence numbers then represent
// that queue's admission order, while independent queues can progress alone.
class SubmissionScheduler final
{
public:
    using Sequence = uint64_t;

    enum class WaitResult : std::uint8_t
    {
        Submitted, // The CPU-side submit callback returned successfully; not a GPU fence completion.
        Failed,    // Preparation, pre-submit synchronization or submission failed for this sequence.
        Cancelled, // Accepted work was cancelled before the submitter claimed it.
        UnknownTicket,
    };

    enum class ShutdownMode : std::uint8_t
    {
        Drain,         // Submit every accepted operation in sequence order.
        CancelPending, // Cancel queued/prepared work; an operation already in the submit callback may finish.
    };

    struct Options
    {
        size_t WorkerCount = 2;
        size_t MaxOutstandingBatches = 64;
        size_t MaxOutstandingBytes = size_t{64} * 1024 * 1024;
    };

    struct PreparedSubmission
    {
        // Optional injected boundary, called once immediately before Submit.
        // Engineer 1's descriptor synchronizer will be adapted to this seam.
        std::function<void()> BeforeSubmit;
        // Must enqueue one queue operation or throw before it is enqueued.
        // GPU-visible resources must be transferred to fence-based retirement
        // before this callback returns.
        std::function<void()> Submit;
        // Called once when prepared work is cancelled or fails before submit.
        std::function<void()> Cancel;
    };

    using PrepareFunction = std::function<PreparedSubmission(std::stop_token)>;

    SubmissionScheduler();
    explicit SubmissionScheduler(Options options);
    ~SubmissionScheduler() noexcept;

    SubmissionScheduler(const SubmissionScheduler&) = delete;
    SubmissionScheduler& operator=(const SubmissionScheduler&) = delete;
    SubmissionScheduler(SubmissionScheduler&&) = delete;
    SubmissionScheduler& operator=(SubmissionScheduler&&) = delete;

    // Blocks when either outstanding limit is reached. retainedBytes is the
    // caller's upper-bound estimate for recorded arguments/blobs retained
    // until the CPU-side submit callback returns. Returns nullopt when the
    // scheduler is stopping or this single batch exceeds the byte budget.
    [[nodiscard]] std::optional<Sequence> Enqueue(size_t retainedBytes, PrepareFunction prepare);

    // Waits for the CPU-side submit callback, not for GPU completion.
    [[nodiscard]] WaitResult Wait(Sequence sequence);

    // Idempotent. Shutdown must not be called from this scheduler's own
    // prepare, pre-submit, submit or cancel callbacks.
    void Shutdown(ShutdownMode mode);

    // First preparation/submission/cleanup exception, if any.
    [[nodiscard]] std::exception_ptr Failure() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};
} // namespace OpenEra::Graphics
