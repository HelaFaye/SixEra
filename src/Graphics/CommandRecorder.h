// Bounded per-list command recording concepts adapted from HelaFaye/Belobug-HUD-Audit-Handoff
// (VIctory), commit 8f27949d74de1da2caf8aa597fdcd328b85ea906, path:
// crates/victory-gpu/src/list/thin.rs. The source workspace is GPL-3.0-or-later.
// This is a native C++ adaptation, not a verbatim copy.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <atomic>
#include <cstddef>
#include <memory>
#include <type_traits>
#include <utility>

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
    enum class State
    {
        Recording,
        Sealed,
        Failed,
    };

    enum class RecordResult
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

        constexpr size_t commandBytes = sizeof(CommandModel<StoredCallable>);
        if (additionalOwnedBytes > static_cast<size_t>(-1) - commandBytes)
        {
            m_state = State::Failed;
            return RecordResult::BudgetExceeded;
        }
        const size_t reservation = commandBytes + additionalOwnedBytes;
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

    // Invokes commands in original call order. The caller owns synchronization
    // and must not replay until the producer has sealed the stream.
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
        template <typename Function>
        explicit CommandModel(Function&& callable) : Operation(std::forward<Function>(callable))
        {
        }

        void Invoke() override
        {
            Operation();
        }

        Callable Operation;
    };

    std::shared_ptr<CommandRecordingBudget> m_budget;
    std::unique_ptr<Command> m_head;
    Command* m_tail = nullptr;
    size_t m_commandCount = 0;
    size_t m_accountedBytes = 0;
    State m_state = State::Recording;
};
} // namespace OpenEra::Graphics
