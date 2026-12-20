#include <array>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "Graphics/CommandRecorder.h"

using namespace OpenEra::Graphics;

TEST_CASE("Command recorder seals and replays owned commands in call order", "[graphics][recording]")
{
    auto budget = std::make_shared<CommandRecordingBudget>(4096);
    CommandRecorder recorder(budget);
    std::vector<uint32_t> replayed;

    CHECK(recorder.Record([&replayed] { replayed.push_back(1); }, 0) == CommandRecorder::RecordResult::Recorded);

    struct RecordCopied
    {
        RecordCopied(std::vector<uint32_t>* replayed, std::vector<uint32_t> values)
            : Replayed(replayed)
            , Values(std::move(values))
        {
        }

        void operator()() const { Replayed->push_back(Values.at(1)); }

        std::vector<uint32_t>* Replayed;
        std::vector<uint32_t> Values;
    };

    std::array<uint32_t, 3> source{7, 11, 13};
    std::vector<uint32_t> copied(source.begin(), source.end());
    const size_t copiedBytes = copied.capacity() * sizeof(uint32_t);
    CHECK(recorder.Record(RecordCopied(&replayed, std::move(copied)), copiedBytes) ==
          CommandRecorder::RecordResult::Recorded);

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
