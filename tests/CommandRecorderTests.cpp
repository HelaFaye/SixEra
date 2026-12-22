#include <array>
#include <cstdint>
#include <limits>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "Graphics/CommandRecorder.h"
#include "Graphics/DescriptorHeapTracker.h"

using namespace OpenEra::Graphics;

TEST_CASE("Command recorder seals and replays owned commands in call order", "[graphics][recording]")
{
    auto budget = std::make_shared<CommandRecordingBudget>(4096);
    CommandRecorder recorder(budget);
    std::vector<uint32_t> replayed;

    CHECK(recorder.Record([&replayed] { replayed.push_back(1); }, 0) == CommandRecorder::RecordResult::Recorded);

    struct RecordCopied
    {
        RecordCopied(std::vector<uint32_t>* replayed, const std::array<uint32_t, 3>& values)
            : Replayed(replayed)
            , Values(values)
        {
        }

        void operator()() const { Replayed->push_back(Values.at(1)); }

        std::vector<uint32_t>* Replayed;
        std::array<uint32_t, 3> Values;
    };

    std::array<uint32_t, 3> source{7, 11, 13};
    CHECK(recorder.Record(RecordCopied(&replayed, source), 0) == CommandRecorder::RecordResult::Recorded);

    source.fill(99);
    CHECK(recorder.Record([&replayed] { replayed.push_back(3); }, 0) == CommandRecorder::RecordResult::Recorded);
    CHECK(recorder.CommandCount() == 3);
    CHECK(recorder.CurrentState() == CommandRecorder::State::Recording);
    CHECK(recorder.Seal());
    CHECK(recorder.CurrentState() == CommandRecorder::State::Sealed);
    CHECK(recorder.Record([&replayed] { replayed.push_back(4); }, 0) == CommandRecorder::RecordResult::NotRecording);

    recorder.Replay();
    const std::vector<uint32_t> expected{1, 11, 3};
    CHECK(replayed == expected);
    CHECK(recorder.CurrentState() == CommandRecorder::State::Replayed);
    CHECK_THROWS_AS(recorder.Replay(), std::logic_error);
    CHECK(budget->UsedBytes() == recorder.AccountedBytes());
}

TEST_CASE("Command recording budget is shared and released on destruction", "[graphics][recording]")
{
    const auto noOp = [] {};
    size_t singleCommandBytes = 0;
    {
        auto probeBudget = std::make_shared<CommandRecordingBudget>(1024);
        CommandRecorder probe(probeBudget);
        REQUIRE(probe.Record(noOp, 0) == CommandRecorder::RecordResult::Recorded);
        singleCommandBytes = probe.AccountedBytes();
    }

    REQUIRE(singleCommandBytes > 0);
    auto budget = std::make_shared<CommandRecordingBudget>(singleCommandBytes + 1);
    {
        CommandRecorder first(budget);
        CommandRecorder second(budget);
        REQUIRE(first.Record(noOp, 0) == CommandRecorder::RecordResult::Recorded);
        CHECK(budget->UsedBytes() == first.AccountedBytes());

        CHECK(second.Record(noOp, 0) == CommandRecorder::RecordResult::BudgetExceeded);
        CHECK(second.CurrentState() == CommandRecorder::State::Failed);
        CHECK(budget->UsedBytes() == first.AccountedBytes());

        CHECK(first.Seal());
    }
    CHECK(budget->UsedBytes() == 0);

    CommandRecorder retry(budget);
    CHECK(retry.Record(noOp, 0) == CommandRecorder::RecordResult::Recorded);
    CHECK(budget->UsedBytes() == retry.AccountedBytes());
}

TEST_CASE("Command recorder retains captured owners until stream release", "[graphics][recording]")
{
    struct Lifetime
    {
        explicit Lifetime(int* destroyed)
            : Destroyed(destroyed)
        {
        }

        Lifetime(const Lifetime&) = delete;
        Lifetime& operator=(const Lifetime&) = delete;
        Lifetime(Lifetime&&) = delete;
        Lifetime& operator=(Lifetime&&) = delete;

        ~Lifetime() { ++(*Destroyed); }

        int* Destroyed;
    };

    struct RetainOwner
    {
        RetainOwner(std::shared_ptr<Lifetime> owner, bool* replayed)
            : Owner(std::move(owner))
            , Replayed(replayed)
        {
        }

        void operator()() const { *Replayed = Owner != nullptr; }

        std::shared_ptr<Lifetime> Owner;
        bool* Replayed;
    };

    int destroyed = 0;
    std::weak_ptr<Lifetime> weak;
    {
        auto owner = std::make_shared<Lifetime>(&destroyed);
        weak = owner;
        auto budget = std::make_shared<CommandRecordingBudget>(1024);
        CommandRecorder recorder(budget);
        bool replayRetainedOwner = false;
        REQUIRE(recorder.Record(RetainOwner(std::move(owner), &replayRetainedOwner), 0) ==
                CommandRecorder::RecordResult::Recorded);
        REQUIRE(recorder.Seal());
        CHECK(weak.lock() != nullptr);
        recorder.Replay();
        CHECK(replayRetainedOwner);
        CHECK(destroyed == 0);
    }
    CHECK(weak.expired());
    CHECK(destroyed == 1);
}

TEST_CASE("Command recorder fails closed when its shared budget is exhausted", "[graphics][recording]")
{
    auto budget = std::make_shared<CommandRecordingBudget>(1);
    CommandRecorder recorder(budget);

    CHECK(recorder.Record([] {}, 0) == CommandRecorder::RecordResult::BudgetExceeded);
    CHECK(recorder.CurrentState() == CommandRecorder::State::Failed);
    CHECK_FALSE(recorder.Seal());
    CHECK_THROWS_AS(recorder.Replay(), std::logic_error);
    CHECK(budget->UsedBytes() == 0);
}

TEST_CASE("Command recorder supports an empty sealed stream", "[graphics][recording]")
{
    auto budget = std::make_shared<CommandRecordingBudget>(64);
    CommandRecorder recorder(budget);

    CHECK(recorder.Seal());
    CHECK_NOTHROW(recorder.Replay());
    CHECK(recorder.CommandCount() == 0);
    CHECK(budget->UsedBytes() == 0);
}

TEST_CASE("Command recorder fails closed after partial replay", "[graphics][recording]")
{
    auto budget = std::make_shared<CommandRecordingBudget>(1024);
    CommandRecorder recorder(budget);
    std::vector<int> replayed;

    REQUIRE(recorder.Record([&replayed] { replayed.push_back(1); }, 0) == CommandRecorder::RecordResult::Recorded);
    REQUIRE(recorder.Record([] { throw std::runtime_error("synthetic replay failure"); }, 0) ==
            CommandRecorder::RecordResult::Recorded);
    REQUIRE(recorder.Record([&replayed] { replayed.push_back(3); }, 0) == CommandRecorder::RecordResult::Recorded);
    REQUIRE(recorder.Seal());

    CHECK_THROWS_AS(recorder.Replay(), std::runtime_error);
    const std::vector<int> expected{1};
    CHECK(replayed == expected);
    CHECK(recorder.CurrentState() == CommandRecorder::State::Failed);
    CHECK_THROWS_AS(recorder.Replay(), std::logic_error);
}

TEST_CASE("List recording flush preserves order around synchronous native operations", "[graphics][recording]")
{
    auto budget = std::make_shared<CommandRecordingBudget>(size_t{1} << 20);
    CommandListRecording recording(budget);
    std::vector<int> order;

    REQUIRE(recording.Record([&order] { order.push_back(1); }) == CommandRecorder::RecordResult::Recorded);
    CHECK(recording.Flush());
    order.push_back(2); // Represents a native method executed synchronously after the flush.
    REQUIRE(recording.Record([&order] { order.push_back(3); }) == CommandRecorder::RecordResult::Recorded);
    CHECK(recording.Finish());

    const std::vector<int> expected{1, 2, 3};
    CHECK(order == expected);
    CHECK(recording.CurrentState() == CommandListRecording::State::Finished);
    CHECK(recording.RetainedSegmentCount() == 2);
    CHECK_FALSE(recording.Flush());
}

TEST_CASE("List recording exposes captures for queue-owned fence retirement", "[graphics][recording]")
{
    struct Lifetime
    {
        explicit Lifetime(int* destroyed)
            : Destroyed(destroyed)
        {
        }
        Lifetime(const Lifetime&) = delete;
        Lifetime& operator=(const Lifetime&) = delete;
        Lifetime(Lifetime&&) = delete;
        Lifetime& operator=(Lifetime&&) = delete;
        ~Lifetime() { ++(*Destroyed); }

        int* Destroyed;
    };

    int destroyed = 0;
    std::weak_ptr<Lifetime> weak;
    auto budget = std::make_shared<CommandRecordingBudget>(size_t{1} << 20);
    CommandListRecording recording(budget);
    {
        auto owner = std::make_shared<Lifetime>(&destroyed);
        weak = owner;
        REQUIRE(recording.Record([owner = std::move(owner)] {}) == CommandRecorder::RecordResult::Recorded);
    }

    REQUIRE(recording.Finish());
    CHECK_FALSE(weak.expired());
    CHECK(destroyed == 0);
    CHECK(recording.RetainedSegmentCount() == 1);

    REQUIRE(recording.ResetAfterNativeReset());
    CHECK(weak.expired());
    CHECK(destroyed == 1);
    CHECK(recording.CurrentState() == CommandListRecording::State::Recording);
    CHECK(recording.RetainedSegmentCount() == 0);
}

TEST_CASE("List recording fails closed after a partial replay and can restart after reset", "[graphics][recording]")
{
    auto budget = std::make_shared<CommandRecordingBudget>(size_t{1} << 20);
    CommandListRecording recording(budget);
    std::vector<int> order;

    REQUIRE(recording.Record([&order] { order.push_back(1); }) == CommandRecorder::RecordResult::Recorded);
    REQUIRE(recording.Record([] { throw std::runtime_error("synthetic list replay failure"); }) ==
            CommandRecorder::RecordResult::Recorded);
    CHECK_FALSE(recording.Flush());
    CHECK(recording.CurrentState() == CommandListRecording::State::Failed);
    const std::vector<int> expected{1};
    CHECK(order == expected);
    CHECK(recording.Record([&order] { order.push_back(3); }) == CommandRecorder::RecordResult::Failed);

    REQUIRE(recording.ResetAfterNativeReset());
    CHECK(recording.Record([&order] { order.push_back(4); }) == CommandRecorder::RecordResult::Recorded);
    CHECK(recording.Finish());
    const std::vector<int> finalExpected{1, 4};
    CHECK(order == finalExpected);
}

TEST_CASE("List recording cannot reset away unflushed commands", "[graphics][recording]")
{
    auto budget = std::make_shared<CommandRecordingBudget>(1024);
    CommandListRecording recording(budget);
    std::vector<int> order;

    REQUIRE(recording.Record([&order] { order.push_back(1); }) == CommandRecorder::RecordResult::Recorded);
    CHECK_FALSE(recording.ResetAfterNativeReset());
    CHECK(recording.CurrentState() == CommandListRecording::State::Recording);
    CHECK(recording.Finish());
    CHECK(recording.ResetAfterNativeReset());
    CHECK(order == std::vector<int>{1});
}

TEST_CASE("Queue retirement preserves recorded captures across list reset until its fence completes",
          "[graphics][recording][retirement]")
{
    struct Lifetime
    {
        explicit Lifetime(int* destroyed)
            : Destroyed(destroyed)
        {
        }
        ~Lifetime() { ++(*Destroyed); }

        Lifetime(const Lifetime&) = delete;
        Lifetime& operator=(const Lifetime&) = delete;
        Lifetime(Lifetime&&) = delete;
        Lifetime& operator=(Lifetime&&) = delete;

        int* Destroyed;
    };

    int destroyed = 0;
    std::weak_ptr<Lifetime> weak;
    auto budget = std::make_shared<CommandRecordingBudget>(size_t{1} << 20);
    CommandListRecording recording(budget);
    {
        auto owner = std::make_shared<Lifetime>(&destroyed);
        weak = owner;
        REQUIRE(recording.Record([owner = std::move(owner)] {}, 0) == CommandRecorder::RecordResult::Recorded);
    }

    REQUIRE(recording.Finish());
    std::vector<std::shared_ptr<CommandRecorder>> segments;
    REQUIRE(recording.AppendRetainedSegments(segments));
    REQUIRE(segments.size() == 1);

    CommandRecordingRetirement retirement(budget, 11);
    auto ticket = retirement.Prepare(std::move(segments));
    REQUIRE(ticket);
    ticket->MarkSubmitted();

    // This is the title's legal Reset after ExecuteCommandLists returned. The
    // queue-side ticket, not the list, now owns the in-flight capture.
    REQUIRE(recording.ResetAfterNativeReset());
    CHECK_FALSE(weak.expired());
    CHECK(destroyed == 0);

    ticket->Commit(17);
    ticket.reset();
    CHECK(retirement.InFlightCount() == 1);
    CHECK(retirement.RetireCompleted(16) == 0);
    CHECK_FALSE(weak.expired());
    CHECK(retirement.RetireCompleted(17) == 1);
    CHECK(weak.expired());
    CHECK(destroyed == 1);
    CHECK(retirement.BatchCount() == 0);
}

TEST_CASE("Queue retirement cancels pre-submit tickets but quarantines possibly submitted tickets",
          "[graphics][recording][retirement]")
{
    struct Lifetime
    {
        explicit Lifetime(int* destroyed)
            : Destroyed(destroyed)
        {
        }
        ~Lifetime() { ++(*Destroyed); }

        Lifetime(const Lifetime&) = delete;
        Lifetime& operator=(const Lifetime&) = delete;
        Lifetime(Lifetime&&) = delete;
        Lifetime& operator=(Lifetime&&) = delete;

        int* Destroyed;
    };

    auto budget = std::make_shared<CommandRecordingBudget>(size_t{1} << 20);
    auto makeSegments = [&](std::weak_ptr<Lifetime>& weak, int& destroyed)
    {
        auto recorder = std::make_shared<CommandRecorder>(budget);
        auto owner = std::make_shared<Lifetime>(&destroyed);
        weak = owner;
        REQUIRE(recorder->Record([owner = std::move(owner)] {}, 0) == CommandRecorder::RecordResult::Recorded);
        REQUIRE(recorder->Seal());
        recorder->Replay();
        std::vector<std::shared_ptr<CommandRecorder>> segments;
        segments.push_back(std::move(recorder));
        return segments;
    };

    CommandRecordingRetirement retirement(budget, 12);
    {
        int destroyed = 0;
        std::weak_ptr<Lifetime> weak;
        auto segments = makeSegments(weak, destroyed);
        auto ticket = retirement.Prepare(std::move(segments));
        REQUIRE(ticket);
        ticket.reset(); // No ExecuteCommandLists call occurred: cancellation may release captures.
        CHECK(weak.expired());
        CHECK(destroyed == 1);
        CHECK(retirement.BatchCount() == 0);
    }

    {
        int destroyed = 0;
        std::weak_ptr<Lifetime> weak;
        auto segments = makeSegments(weak, destroyed);
        auto ticket = retirement.Prepare(std::move(segments));
        REQUIRE(ticket);
        ticket->MarkSubmitted();
        ticket.reset(); // Lost/failed signal: destructor must fail closed and quarantine.
        CHECK_FALSE(weak.expired());
        CHECK(destroyed == 0);
        CHECK(retirement.InFlightCount() == 0);
        CHECK(retirement.QuarantinedCount() == 1);
        CHECK(retirement.RetireCompleted(1000) == 0);
        CHECK_FALSE(weak.expired());
    }
}

TEST_CASE("Queue retirement quarantines all entries when the D3D12 device is removed",
          "[graphics][recording][retirement]")
{
    auto budget = std::make_shared<CommandRecordingBudget>(size_t{1} << 20);
    auto recorder = std::make_shared<CommandRecorder>(budget);
    REQUIRE(recorder->Record([] {}, 0) == CommandRecorder::RecordResult::Recorded);
    REQUIRE(recorder->Seal());
    recorder->Replay();

    std::vector<std::shared_ptr<CommandRecorder>> segments{recorder};
    CommandRecordingRetirement retirement(budget, 13);
    auto ticket = retirement.Prepare(std::move(segments));
    REQUIRE(ticket);
    ticket->MarkSubmitted();
    ticket->Commit(9);
    recorder.reset();

    CHECK(retirement.RetireCompleted(std::numeric_limits<uint64_t>::max()) == 0);
    CHECK(retirement.InFlightCount() == 0);
    CHECK(retirement.QuarantinedCount() == 1);
    CHECK(retirement.BatchCount() == 1);
    CHECK_FALSE(retirement.IsComplete({.QueueId = 13, .FenceValue = 9}));
    CHECK(retirement.RetireCompleted(9) == 0);
    CHECK(retirement.QuarantinedCount() == 1);
    CHECK_FALSE(retirement.IsComplete({.QueueId = 13, .FenceValue = 9}));
}

TEST_CASE("Pre-submit descriptor invalidation cancels the whole queue batch",
          "[graphics][recording][retirement][descriptors]")
{
    auto heap = std::make_shared<DescriptorHeapTracker>(DescriptorHeapInfo{
        .Id = 0,
        .LifetimeGeneration = 1,
        .Type = 0,
        .Flags = 0,
        .Increment = 32,
        .LogicalCapacity = 8,
        .NativeCapacity = 8,
        .ReservedCapacity = 0,
        .CpuStart = 0x7000,
        .GpuStart = 0x8000,
    });
    REQUIRE(heap->Write(4));
    auto lease = heap->AcquireRange(4, 1);
    REQUIRE(lease);

    auto admittedLease = std::make_shared<DescriptorSubmissionLease>(std::move(*lease));
    std::vector<std::shared_ptr<void>> captures{admittedLease};
    auto budget = std::make_shared<CommandRecordingBudget>(size_t{1} << 20);
    CommandRecordingRetirement retirement(budget, 14);
    auto ticket = retirement.Prepare({}, std::move(captures));
    REQUIRE(ticket);
    REQUIRE(admittedLease->ValidateForSubmit());

    // Simulate a descriptor change observed after admission but before Execute.
    CHECK_FALSE(heap->InvalidateRange(4, 1));
    CHECK_FALSE(admittedLease->ValidateForSubmit());

    bool nativeExecuteCalled = false;
    if (admittedLease->ValidateForSubmit())
    {
        nativeExecuteCalled = true;
        ticket->MarkSubmitted();
    }
    ticket.reset(); // A rejected pre-submit ticket releases the admitted lease.
    admittedLease.reset();

    CHECK_FALSE(nativeExecuteCalled);
    CHECK(retirement.BatchCount() == 0);
}

TEST_CASE("Failed second-list descriptor admission releases the first list lease",
          "[graphics][recording][retirement][descriptors]")
{
    auto firstHeap = std::make_shared<DescriptorHeapTracker>(DescriptorHeapInfo{
        .Id = 0,
        .LifetimeGeneration = 1,
        .Type = 0,
        .Flags = 0,
        .Increment = 32,
        .LogicalCapacity = 8,
        .NativeCapacity = 8,
        .ReservedCapacity = 0,
        .CpuStart = 0x9000,
        .GpuStart = 0xA000,
    });
    auto secondHeap = std::make_shared<DescriptorHeapTracker>(DescriptorHeapInfo{
        .Id = 0,
        .LifetimeGeneration = 1,
        .Type = 0,
        .Flags = 0,
        .Increment = 32,
        .LogicalCapacity = 8,
        .NativeCapacity = 8,
        .ReservedCapacity = 0,
        .CpuStart = 0xB000,
        .GpuStart = 0xC000,
    });
    REQUIRE(firstHeap->Write(1));

    auto firstLease = firstHeap->AcquireRange(1, 1);
    REQUIRE(firstLease);
    const auto secondLease = secondHeap->AcquireRange(2, 1);
    REQUIRE_FALSE(secondLease); // The second list references an uninitialized descriptor slot.

    // Whole-batch admission fails; destruction of the first temporary lease
    // releases its pins and no native queue submission can occur.
    firstLease.reset();
    CHECK(firstHeap->Write(1));
}

TEST_CASE("Queue retirement retains real descriptor leases through independent queue fences",
          "[graphics][recording][retirement][descriptors][multi-queue]")
{
    auto heap = std::make_shared<DescriptorHeapTracker>(DescriptorHeapInfo{
        .Id = 0,
        .LifetimeGeneration = 1,
        .Type = 0,
        .Flags = 0,
        .Increment = 32,
        .LogicalCapacity = 8,
        .NativeCapacity = 8,
        .ReservedCapacity = 0,
        .CpuStart = 0x1000,
        .GpuStart = 0x2000,
    });
    REQUIRE(heap->Write(1));

    auto leaseA = heap->AcquireRange(1, 1);
    auto leaseB = heap->AcquireRange(1, 1);
    REQUIRE(leaseA);
    REQUIRE(leaseB);

    auto leaseOwnerA = std::make_shared<DescriptorSubmissionLease>(std::move(*leaseA));
    auto leaseOwnerB = std::make_shared<DescriptorSubmissionLease>(std::move(*leaseB));
    const std::weak_ptr<DescriptorSubmissionLease> weakA = leaseOwnerA;
    const std::weak_ptr<DescriptorSubmissionLease> weakB = leaseOwnerB;

    std::vector<std::shared_ptr<void>> capturesA;
    std::vector<std::shared_ptr<void>> capturesB;
    capturesA.emplace_back(leaseOwnerA);
    capturesB.emplace_back(leaseOwnerB);

    auto budgetA = std::make_shared<CommandRecordingBudget>(size_t{1} << 20);
    auto budgetB = std::make_shared<CommandRecordingBudget>(size_t{1} << 20);
    CommandRecordingRetirement queueA(budgetA, 15);
    CommandRecordingRetirement queueB(budgetB, 16);
    auto ticketA = queueA.Prepare({}, std::move(capturesA));
    auto ticketB = queueB.Prepare({}, std::move(capturesB));
    REQUIRE(ticketA);
    REQUIRE(ticketB);

    ticketA->MarkSubmitted();
    ticketA->Commit(8);
    ticketB->MarkSubmitted();
    ticketB->Commit(2);
    ticketA.reset();
    ticketB.reset();
    leaseOwnerA.reset();
    leaseOwnerB.reset();

    CHECK_FALSE(weakA.expired());
    CHECK_FALSE(weakB.expired());
    CHECK_FALSE(heap->Write(1));

    // Queue A's completion can release only A's admitted lease. Queue B's
    // independent pin remains active until B's own fence value is complete.
    CHECK(queueA.RetireCompleted(8) == 1);
    CHECK(weakA.expired());
    CHECK_FALSE(weakB.expired());
    CHECK_FALSE(heap->Write(1));

    CHECK(queueB.RetireCompleted(1) == 0);
    CHECK_FALSE(weakB.expired());
    CHECK(queueB.RetireCompleted(2) == 1);
    CHECK(weakB.expired());
    CHECK(heap->Write(1));
}

TEST_CASE("Queue retirement releases an admitted descriptor lease on pre-submit cancellation",
          "[graphics][recording][retirement][descriptors]")
{
    auto heap = std::make_shared<DescriptorHeapTracker>(DescriptorHeapInfo{
        .Id = 0,
        .LifetimeGeneration = 1,
        .Type = 0,
        .Flags = 0,
        .Increment = 32,
        .LogicalCapacity = 8,
        .NativeCapacity = 8,
        .ReservedCapacity = 0,
        .CpuStart = 0x3000,
        .GpuStart = 0x4000,
    });
    REQUIRE(heap->Write(2));
    auto lease = heap->AcquireRange(2, 1);
    REQUIRE(lease);
    auto owner = std::make_shared<DescriptorSubmissionLease>(std::move(*lease));
    const std::weak_ptr<DescriptorSubmissionLease> weak = owner;
    std::vector<std::shared_ptr<void>> captures;
    captures.emplace_back(owner);

    auto budget = std::make_shared<CommandRecordingBudget>(size_t{1} << 20);
    CommandRecordingRetirement retirement(budget, 17);
    auto ticket = retirement.Prepare({}, std::move(captures));
    REQUIRE(ticket);
    ticket.reset(); // Native Execute was never reached; abandoning the ticket cancels admission.
    owner.reset();

    CHECK(weak.expired());
    CHECK(heap->Write(2));
    CHECK(retirement.BatchCount() == 0);
}

TEST_CASE("Queue retirement quarantines a real descriptor lease after uncertain submission",
          "[graphics][recording][retirement][descriptors]")
{
    auto heap = std::make_shared<DescriptorHeapTracker>(DescriptorHeapInfo{
        .Id = 0,
        .LifetimeGeneration = 1,
        .Type = 0,
        .Flags = 0,
        .Increment = 32,
        .LogicalCapacity = 8,
        .NativeCapacity = 8,
        .ReservedCapacity = 0,
        .CpuStart = 0x5000,
        .GpuStart = 0x6000,
    });
    REQUIRE(heap->Write(3));
    auto lease = heap->AcquireRange(3, 1);
    REQUIRE(lease);
    auto owner = std::make_shared<DescriptorSubmissionLease>(std::move(*lease));
    const std::weak_ptr<DescriptorSubmissionLease> weak = owner;
    std::vector<std::shared_ptr<void>> captures;
    captures.emplace_back(owner);

    auto budget = std::make_shared<CommandRecordingBudget>(size_t{1} << 20);
    CommandRecordingRetirement retirement(budget, 18);
    auto ticket = retirement.Prepare({}, std::move(captures));
    REQUIRE(ticket);
    ticket->MarkSubmitted();
    ticket.reset(); // A missing completion marker must quarantine the descriptor lease.
    owner.reset();

    CHECK_FALSE(weak.expired());
    CHECK(retirement.QuarantinedCount() == 1);
    CHECK_FALSE(heap->Write(3));
}

TEST_CASE("Queue retirement budget reservations release only when their owner is destroyed",
          "[graphics][recording][retirement][budget]")
{
    auto budget = std::make_shared<CommandRecordingBudget>(100);
    {
        auto reservation = std::make_shared<CommandRecordingBudgetReservation>(budget, 60);
        REQUIRE(reservation->IsReserved());
        CHECK(reservation->Bytes() == 60);
        CHECK(budget->UsedBytes() == 60);

        auto rejected = std::make_shared<CommandRecordingBudgetReservation>(budget, 50);
        CHECK_FALSE(rejected->IsReserved());
        CHECK(budget->UsedBytes() == 60);
    }
    CHECK(budget->UsedBytes() == 0);
}

TEST_CASE("Queue-retained budget charges survive until fence completion and quarantine",
          "[graphics][recording][retirement][budget]")
{
    auto budget = std::make_shared<CommandRecordingBudget>(size_t{1} << 20);
    CommandRecordingRetirement retirement(budget, 102);
    const size_t baseline = budget->UsedBytes();

    {
        auto reservation = std::make_shared<CommandRecordingBudgetReservation>(budget, 128);
        REQUIRE(reservation->IsReserved());
        std::vector<std::shared_ptr<void>> captures{reservation};
        auto ticket = retirement.Prepare({}, std::move(captures));
        REQUIRE(ticket);
        ticket->MarkSubmitted();
        CHECK(ticket->Commit(3).IsValid());
        reservation.reset();

        CHECK(budget->UsedBytes() == baseline + 128);
        CHECK(retirement.RetireCompleted(2) == 0);
        CHECK(budget->UsedBytes() == baseline + 128);
        CHECK(retirement.RetireCompleted(3) == 1);
        CHECK(budget->UsedBytes() == baseline);
    }

    {
        auto reservation = std::make_shared<CommandRecordingBudgetReservation>(budget, 64);
        REQUIRE(reservation->IsReserved());
        std::vector<std::shared_ptr<void>> captures{reservation};
        auto ticket = retirement.Prepare({}, std::move(captures));
        REQUIRE(ticket);
        ticket->MarkSubmitted();
        ticket->Quarantine();
        ticket.reset();
        reservation.reset();

        CHECK(retirement.QuarantinedCount() == 1);
        CHECK(budget->UsedBytes() == baseline + 64);
        CHECK(retirement.RetireCompleted(std::numeric_limits<uint64_t>::max()) == 0);
        CHECK(budget->UsedBytes() == baseline + 64);
    }
}

TEST_CASE("Queue completion tokens notify outside the retirement lock and reject wrong queues",
          "[graphics][recording][retirement][completion]")
{
    auto budget = std::make_shared<CommandRecordingBudget>(size_t{1} << 20);
    CommandRecordingRetirement retirement(budget, 101);

    struct CompletionState
    {
        CommandRecordingRetirement* Retirement = nullptr;
        QueueCompletionToken Token;
        bool Invoked = false;
        bool CompleteInsideCallback = false;
    } state{.Retirement = &retirement, .Token = {}, .Invoked = false, .CompleteInsideCallback = false};

    const auto onCompleted = [](void* context, QueueCompletionToken token) noexcept
    {
        auto& completed = *static_cast<CompletionState*>(context);
        completed.Token = token;
        completed.Invoked = true;
        completed.CompleteInsideCallback = completed.Retirement->IsComplete(token);
    };

    auto ticket = retirement.Prepare({}, {}, onCompleted, &state);
    REQUIRE(ticket);
    ticket->MarkSubmitted();
    const QueueCompletionToken token = ticket->Commit(7);
    ticket.reset();

    REQUIRE(token.IsValid());
    CHECK(token.QueueId == 101);
    CHECK(token.FenceValue == 7);
    CHECK_FALSE(retirement.IsComplete(token));
    CHECK_FALSE(retirement.IsComplete({.QueueId = 102, .FenceValue = 7}));
    CHECK(retirement.RetireCompleted(6) == 0);
    CHECK_FALSE(state.Invoked);
    CHECK(retirement.RetireCompleted(7) == 1);
    CHECK(state.Invoked);
    CHECK(state.Token.QueueId == 101);
    CHECK(state.Token.FenceValue == 7);
    CHECK(state.CompleteInsideCallback);
    CHECK(retirement.IsComplete(token));
}

TEST_CASE("Queue retirement rejects batches beyond its fixed in-flight entry limit",
          "[graphics][recording][retirement][budget]")
{
    auto budget = std::make_shared<CommandRecordingBudget>(size_t{1} << 20);
    CommandRecordingRetirement retirement(budget, 103);

    for (size_t index = 0; index < CommandRecordingRetirement::kMaxInFlightBatches; ++index)
    {
        auto ticket = retirement.Prepare({});
        REQUIRE(ticket);
        ticket->MarkSubmitted();
        CHECK(ticket->Commit(index + 1).IsValid());
    }
    CHECK(retirement.BatchCount() == CommandRecordingRetirement::kMaxInFlightBatches);
    CHECK_FALSE(retirement.Prepare({}));
    CHECK(retirement.RetireCompleted(CommandRecordingRetirement::kMaxInFlightBatches) ==
          CommandRecordingRetirement::kMaxInFlightBatches);
    CHECK(retirement.BatchCount() == 0);
}

TEST_CASE("Independent queue fences retain a shared descriptor snapshot until every queue completes",
          "[graphics][recording][retirement][multi-queue]")
{
    struct DescriptorSnapshot
    {
        explicit DescriptorSnapshot(int* destroyed)
            : Destroyed(destroyed)
        {
        }
        ~DescriptorSnapshot() { ++(*Destroyed); }

        DescriptorSnapshot(const DescriptorSnapshot&) = delete;
        DescriptorSnapshot& operator=(const DescriptorSnapshot&) = delete;
        DescriptorSnapshot(DescriptorSnapshot&&) = delete;
        DescriptorSnapshot& operator=(DescriptorSnapshot&&) = delete;

        int* Destroyed;
    };

    int destroyed = 0;
    std::weak_ptr<DescriptorSnapshot> weak;
    auto snapshot = std::make_shared<DescriptorSnapshot>(&destroyed);
    weak = snapshot;

    auto budgetA = std::make_shared<CommandRecordingBudget>(size_t{1} << 20);
    auto budgetB = std::make_shared<CommandRecordingBudget>(size_t{1} << 20);
    auto makeQueueCapture = [&](const std::shared_ptr<DescriptorSnapshot>& leaseOwner,
                                const std::shared_ptr<CommandRecordingBudget>& budget)
    {
        auto recorder = std::make_shared<CommandRecorder>(budget);
        REQUIRE(recorder->Record([leaseOwner] { CHECK(leaseOwner != nullptr); }, 0) ==
                CommandRecorder::RecordResult::Recorded);
        REQUIRE(recorder->Seal());
        recorder->Replay();
        return recorder;
    };

    auto queueARecorder = makeQueueCapture(snapshot, budgetA);
    auto queueBRecorder = makeQueueCapture(snapshot, budgetB);

    std::vector<std::shared_ptr<CommandRecorder>> queueASegments{queueARecorder};
    std::vector<std::shared_ptr<CommandRecorder>> queueBSegments{queueBRecorder};
    CommandRecordingRetirement queueA(budgetA, 19);
    CommandRecordingRetirement queueB(budgetB, 20);

    auto queueATicket = queueA.Prepare(std::move(queueASegments));
    auto queueBTicket = queueB.Prepare(std::move(queueBSegments));
    REQUIRE(queueATicket);
    REQUIRE(queueBTicket);

    queueATicket->MarkSubmitted();
    queueATicket->Commit(8);
    queueBTicket->MarkSubmitted();
    queueBTicket->Commit(2);

    queueATicket.reset();
    queueBTicket.reset();
    queueARecorder.reset();
    queueBRecorder.reset();
    snapshot.reset();

    REQUIRE_FALSE(weak.expired());
    CHECK(queueA.InFlightCount() == 1);
    CHECK(queueB.InFlightCount() == 1);

    // Queue A's fence value belongs only to queue A. Retiring it cannot release
    // the descriptor snapshot still retained by queue B's independent batch.
    CHECK(queueA.RetireCompleted(8) == 1);
    CHECK(queueA.BatchCount() == 0);
    CHECK(queueB.BatchCount() == 1);
    CHECK_FALSE(weak.expired());
    CHECK(destroyed == 0);

    CHECK(queueB.RetireCompleted(1) == 0);
    CHECK_FALSE(weak.expired());
    CHECK(queueB.RetireCompleted(2) == 1);
    CHECK(queueB.BatchCount() == 0);
    CHECK(weak.expired());
    CHECK(destroyed == 1);
}
