// Bounded per-list command recording concepts adapted from HelaFaye/Belobug-HUD-Audit-Handoff
// (VIctory), commit 8f27949d74de1da2caf8aa597fdcd328b85ea906, path:
// crates/victory-gpu/src/list/thin.rs. The source workspace is GPL-3.0-or-later.
// This is a native C++ adaptation, not a verbatim copy.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <type_traits>
#include <utility>
#include <vector>

namespace OpenEra::Graphics
{
// Shared across the command lists admitted to one submission lane. A reservation
// remains held while its recorder exists, including after replay, so callers can
// retain a sealed recorder through the queue's GPU-fence retirement point.
class CommandRecordingBudget final
{
public:
    explicit CommandRecordingBudget(size_t maxBytes) noexcept;

    [[nodiscard]] bool TryReserve(size_t bytes) noexcept;
    void Release(size_t bytes) noexcept;

    [[nodiscard]] size_t MaxBytes() const noexcept;
    [[nodiscard]] size_t UsedBytes() const noexcept;

private:
    const size_t m_maxBytes;
    std::atomic<size_t> m_usedBytes{0};
};

// RAII charge for retained capture storage. A quarantined queue entry keeps this
// object alive, so an uncertain submission cannot silently return budget.
class CommandRecordingBudgetReservation final
{
public:
    CommandRecordingBudgetReservation() noexcept = default;
    CommandRecordingBudgetReservation(std::shared_ptr<CommandRecordingBudget> budget, size_t bytes) noexcept;
    CommandRecordingBudgetReservation(CommandRecordingBudgetReservation&& other) noexcept;
    CommandRecordingBudgetReservation& operator=(CommandRecordingBudgetReservation&& other) noexcept;
    CommandRecordingBudgetReservation(const CommandRecordingBudgetReservation&) = delete;
    CommandRecordingBudgetReservation& operator=(const CommandRecordingBudgetReservation&) = delete;
    ~CommandRecordingBudgetReservation() noexcept;

    [[nodiscard]] bool IsReserved() const noexcept { return m_budget != nullptr; }
    [[nodiscard]] size_t Bytes() const noexcept { return m_bytes; }

private:
    void Reset() noexcept;

    std::shared_ptr<CommandRecordingBudget> m_budget;
    size_t m_bytes = 0;
};

struct QueueCompletionToken
{
    uint64_t QueueId = 0;
    uint64_t FenceValue = 0;

    [[nodiscard]] bool IsValid() const noexcept { return QueueId != 0 && FenceValue != 0; }
};

// A non-null context must remain alive (normally via additionalCaptures) until the callback runs.\nusing QueueCompletionCallback = void (*)(void* context, QueueCompletionToken token) noexcept;

// Records one list from one producer thread, seals it, then replays it from one
// consumer thread. Commands are move-only callables so their captures own the
// call-time copies and COM references needed by replay. Dynamic capture storage
// must be included in additionalOwnedBytes when Record is called.
class CommandRecorder final
{
public:
    enum class State : std::uint8_t
    {
        Recording,
        Sealed,
        Replaying,
        Replayed,
        Failed,
    };

    enum class RecordResult : std::uint8_t
    {
        Recorded,
        NotRecording,
        Failed,
        BudgetExceeded,
        AllocationFailure,
    };

    explicit CommandRecorder(std::shared_ptr<CommandRecordingBudget> budget) noexcept;
    ~CommandRecorder() noexcept;

    CommandRecorder(const CommandRecorder&) = delete;
    CommandRecorder& operator=(const CommandRecorder&) = delete;
    CommandRecorder(CommandRecorder&&) = delete;
    CommandRecorder& operator=(CommandRecorder&&) = delete;

    template <typename Callable>
    [[nodiscard]] RecordResult Record(Callable&& callable, size_t additionalOwnedBytes) noexcept
    {
        using StoredCallable = std::decay_t<Callable>;
        static_assert(std::is_move_constructible_v<StoredCallable>);
        static_assert(std::is_invocable_v<StoredCallable&>);

        if (m_state != State::Recording)
        {
            return m_state == State::Failed ? RecordResult::Failed : RecordResult::NotRecording;
        }
        if (m_budget == nullptr)
        {
            m_state = State::Failed;
            return RecordResult::Failed;
        }

        constexpr size_t kCommandBytes = sizeof(CommandModel<StoredCallable>);
        constexpr size_t kMaxSize = std::numeric_limits<size_t>::max();
        if (additionalOwnedBytes > kMaxSize - kCommandBytes)
        {
            m_state = State::Failed;
            return RecordResult::BudgetExceeded;
        }
        const size_t reservation = kCommandBytes + additionalOwnedBytes;
        if (reservation > kMaxSize - m_accountedBytes || m_commandCount == kMaxSize)
        {
            m_state = State::Failed;
            return RecordResult::BudgetExceeded;
        }
        if (!m_budget->TryReserve(reservation))
        {
            m_state = State::Failed;
            return RecordResult::BudgetExceeded;
        }

        std::unique_ptr<Command> command;
        try
        {
            command = std::make_unique<CommandModel<StoredCallable>>(std::forward<Callable>(callable));
        }
        catch (...)
        {
            m_budget->Release(reservation);
            m_state = State::Failed;
            return RecordResult::AllocationFailure;
        }

        Command* const appended = command.get();
        if (m_tail == nullptr)
        {
            m_head = std::move(command);
        }
        else
        {
            m_tail->Next = std::move(command);
        }
        m_tail = appended;
        m_accountedBytes += reservation;
        ++m_commandCount;
        return RecordResult::Recorded;
    }

    // Irreversible: after sealing, the stream is immutable and replayable.
    [[nodiscard]] bool Seal() noexcept;

    // Invokes commands once in original call order. A thrown operation fails
    // the stream closed; it is never safe to retry a partially replayed list.
    // The caller owns synchronization and seals before replay.
    void Replay();

    [[nodiscard]] State CurrentState() const noexcept;
    [[nodiscard]] size_t CommandCount() const noexcept;
    [[nodiscard]] size_t AccountedBytes() const noexcept;

private:
    struct Command
    {
        virtual ~Command() = default;
        virtual void Invoke() = 0;

        std::unique_ptr<Command> Next;
    };

    template <typename Callable>
    struct CommandModel final : Command
    {
        explicit CommandModel(Callable callable)
            : Operation(std::move(callable))
        {
        }

        void Invoke() override { Operation(); }

        Callable Operation;
    };

    std::shared_ptr<CommandRecordingBudget> m_budget;
    std::unique_ptr<Command> m_head;
    Command* m_tail = nullptr;
    size_t m_commandCount = 0;
    size_t m_accountedBytes = 0;
    State m_state = State::Recording;
};
class CommandListRecording final
{
public:
    enum class State : std::uint8_t
    {
        Recording,
        Finished,
        Failed,
    };

    explicit CommandListRecording(std::shared_ptr<CommandRecordingBudget> budget) noexcept;

    CommandListRecording(const CommandListRecording&) = delete;
    CommandListRecording& operator=(const CommandListRecording&) = delete;
    CommandListRecording(CommandListRecording&&) = delete;
    CommandListRecording& operator=(CommandListRecording&&) = delete;
    ~CommandListRecording() = default;

    template <typename Callable>
    [[nodiscard]] CommandRecorder::RecordResult Record(Callable&& callable, size_t additionalOwnedBytes = 0) noexcept
    {
        if (m_state != State::Recording)
        {
            return m_state == State::Failed ? CommandRecorder::RecordResult::Failed
                                            : CommandRecorder::RecordResult::NotRecording;
        }
        if (m_active == nullptr)
        {
            m_state = State::Failed;
            return CommandRecorder::RecordResult::Failed;
        }
        const auto result = m_active->Record(std::forward<Callable>(callable), additionalOwnedBytes);
        if (result != CommandRecorder::RecordResult::Recorded)
        {
            m_state = State::Failed;
        }
        return result;
    }

    // Flushes recorded operations before a synchronous native-list method.
    // Returns false after Finish, budget/allocation failure, or partial replay.
    [[nodiscard]] bool Flush() noexcept;

    // Seals and replays the final segment before native ID3D12GraphicsCommandList::Close.
    [[nodiscard]] bool Finish() noexcept;

    // Called after the native command list Reset succeeds. The queue owns independent
    // segment references until each submission's same-queue fence marker completes.
    [[nodiscard]] bool ResetAfterNativeReset() noexcept;

    [[nodiscard]] State CurrentState() const noexcept;
    [[nodiscard]] size_t RetainedSegmentCount() const noexcept;

    // Appends shared references to every replayed segment. A closed list must
    // be snapshotted before queue execution so a later list Reset cannot release
    // its captures while the GPU is still consuming them.
    [[nodiscard]] bool AppendRetainedSegments(
        std::vector<std::shared_ptr<CommandRecorder>>& destination) const noexcept;

private:
    [[nodiscard]] bool RetainAndReplayActive() noexcept;
    [[nodiscard]] bool CreateActiveRecorder() noexcept;

    std::shared_ptr<CommandRecordingBudget> m_budget;
    std::shared_ptr<CommandRecorder> m_active;
    std::vector<std::shared_ptr<CommandRecorder>> m_retained;
    State m_state = State::Recording;
};

// Per-queue lifetime manager for command-recording captures. Prepare reserves
// storage before ExecuteCommandLists; its ticket must then be committed to a
// same-queue fence value or quarantined if completion becomes uncertain.
class CommandRecordingRetirement final
{
public:
    class Ticket final
    {
    public:
        Ticket(Ticket&& other) noexcept;
        Ticket& operator=(Ticket&& other) = delete;
        Ticket(const Ticket&) = delete;
        Ticket& operator=(const Ticket&) = delete;
        ~Ticket() noexcept;

        // Call immediately after ExecuteCommandLists may have reached the queue.
        void MarkSubmitted() noexcept;

        // Retain captures until this same-queue fence value has completed.
        [[nodiscard]] QueueCompletionToken Commit(uint64_t fenceValue) noexcept;

        // Retain forever when queue signaling or device state makes completion uncertain.
        void Quarantine() noexcept;

    private:
        friend class CommandRecordingRetirement;
        Ticket(CommandRecordingRetirement& owner, std::unique_lock<std::mutex>&& lock,
               std::vector<std::shared_ptr<CommandRecorder>>&& segments,
               std::vector<std::shared_ptr<void>>&& additionalCaptures,
               QueueCompletionCallback completionCallback, void* completionContext) noexcept;
        void Finish(bool quarantined, uint64_t fenceValue) noexcept;

        CommandRecordingRetirement* m_owner = nullptr;
        std::unique_lock<std::mutex> m_lock;
        std::vector<std::shared_ptr<CommandRecorder>> m_segments;
        // Type-erased lifetime owners (for example, a move-only descriptor lease wrapped in shared ownership).
        std::vector<std::shared_ptr<void>> m_additionalCaptures;
        QueueCompletionCallback m_completionCallback = nullptr;
        void* m_completionContext = nullptr;
        bool m_submitted = false;
    };

    static constexpr size_t kMaxInFlightBatches = 256;

    CommandRecordingRetirement(std::shared_ptr<CommandRecordingBudget> budget, uint64_t queueId);
    ~CommandRecordingRetirement() = default;
    CommandRecordingRetirement(const CommandRecordingRetirement&) = delete;
    CommandRecordingRetirement& operator=(const CommandRecordingRetirement&) = delete;
    CommandRecordingRetirement(CommandRecordingRetirement&&) = delete;
    CommandRecordingRetirement& operator=(CommandRecordingRetirement&&) = delete;

    // Reserves one retirement entry before native queue execution. On failure,
    // no ticket is returned and the caller must not submit the batch.
    [[nodiscard]] std::optional<Ticket> Prepare(std::vector<std::shared_ptr<CommandRecorder>> segments,
                                                std::vector<std::shared_ptr<void>> additionalCaptures = {},
                                                QueueCompletionCallback completionCallback = nullptr,
                                                void* completionContext = nullptr) noexcept;

    // Releases entries whose same-queue marker completed. Completion callbacks
    // run after the retirement lock is released and before their captures are dropped.
    [[nodiscard]] size_t RetireCompleted(uint64_t completedFenceValue) noexcept;
    [[nodiscard]] bool IsComplete(QueueCompletionToken token) const noexcept;

    void QuarantineAll() noexcept;
    [[nodiscard]] size_t InFlightCount() const noexcept;
    [[nodiscard]] size_t QuarantinedCount() const noexcept;
    [[nodiscard]] size_t BatchCount() const noexcept;

private:
    struct Entry
    {
        uint64_t FenceValue = 0;
        bool Quarantined = false;
        QueueCompletionToken CompletionToken;
        QueueCompletionCallback CompletionCallback = nullptr;
        void* CompletionContext = nullptr;
        std::vector<std::shared_ptr<CommandRecorder>> Segments;
        std::vector<std::shared_ptr<void>> AdditionalCaptures;
    };

    const uint64_t m_queueId;
    std::shared_ptr<CommandRecordingBudget> m_budget;
    CommandRecordingBudgetReservation m_entryStorageReservation;
    mutable std::mutex m_mutex;
    std::vector<Entry> m_entries;
    uint64_t m_completedFenceValue = 0;
    bool m_deviceRemoved = false;
};

} // namespace OpenEra::Graphics
