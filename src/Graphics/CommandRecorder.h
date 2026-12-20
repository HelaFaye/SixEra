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
        if (additionalOwnedBytes > maxSize - commandBytes)
        {
            m_state = State::Failed;
            return RecordResult::BudgetExceeded;
        }
        const size_t reservation = commandBytes + additionalOwnedBytes;
        if (reservation > maxSize - m_accountedBytes || m_commandCount == kMaxSize)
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

// Owns the record/flush boundary for one native command-list stand-in. Flush
// replays the current segment before a synchronous method may touch the native
// list, then opens a fresh segment. Finished segments stay alive until the
// caller confirms the allocator/fence reset boundary.
class CommandListRecording final
{
public:
    enum class State : std::uint8_t
    {
        Recording,
        Finished,
        Failed,
    };

    explicit CommandListRecording(std::shared_ptr<CommandRecordingBudget> budget);

    CommandListRecording(const CommandListRecording&) = delete;
    CommandListRecording& operator=(const CommandListRecording&) = delete;
    CommandListRecording(CommandListRecording&&) = delete;
    CommandListRecording& operator=(CommandListRecording&&) = delete;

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

    // The caller must have observed completion of all queues using this list
    // and successfully reset the native allocator/list before releasing captures.
    [[nodiscard]] bool ResetAfterFence() noexcept;

    [[nodiscard]] State CurrentState() const noexcept;
    [[nodiscard]] size_t RetainedSegmentCount() const noexcept;

private:
    [[nodiscard]] bool RetainAndReplayActive() noexcept;
    [[nodiscard]] bool CreateActiveRecorder() noexcept;

    std::shared_ptr<CommandRecordingBudget> m_budget;
    std::shared_ptr<CommandRecorder> m_active;
    std::vector<std::shared_ptr<CommandRecorder>> m_retained;
    State m_state = State::Recording;
};

} // namespace OpenEra::Graphics
