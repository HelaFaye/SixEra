#include <atomic>
#include <chrono>
#include <future>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "Graphics/SubmissionScheduler.h"

using namespace OpenEra::Graphics;
using namespace std::chrono_literals;

namespace
{
SubmissionScheduler::PreparedSubmission EmptySubmission()
{
    SubmissionScheduler::PreparedSubmission submission;
    submission.Submit = [] {};
    return submission;
}

SubmissionScheduler::Options TestOptions(size_t workers, size_t batches, size_t bytes)
{
    return {.WorkerCount = workers, .MaxOutstandingBatches = batches, .MaxOutstandingBytes = bytes};
}
} // namespace

TEST_CASE("Submission scheduler prepares independently but submits in admission order", "[graphics][submission]")
{
    SubmissionScheduler scheduler(TestOptions(2, 4, 64));
    std::promise<void> releaseFirst;
    const auto releaseFirstFuture = releaseFirst.get_future().share();
    std::promise<void> secondPrepared;
    const auto secondPreparedFuture = secondPrepared.get_future();
    std::mutex eventsLock;
    std::vector<std::string> events;

    auto record = [&](std::string event)
    {
        const std::scoped_lock lock(eventsLock);
        events.push_back(std::move(event));
    };

    const auto first = scheduler.Enqueue(8,
                                         [&](const std::stop_token&)
                                         {
                                             releaseFirstFuture.wait();
                                             SubmissionScheduler::PreparedSubmission submission;
                                             submission.BeforeSubmit = [&] { record("before-0"); };
                                             submission.Submit = [&] { record("submit-0"); };
                                             return submission;
                                         });
    REQUIRE(first);

    const auto second = scheduler.Enqueue(8,
                                          [&](const std::stop_token&)
                                          {
                                              secondPrepared.set_value();
                                              SubmissionScheduler::PreparedSubmission submission;
                                              submission.BeforeSubmit = [&] { record("before-1"); };
                                              submission.Submit = [&] { record("submit-1"); };
                                              return submission;
                                          });
    REQUIRE(second);

    CHECK(secondPreparedFuture.wait_for(2s) == std::future_status::ready);
    {
        const std::scoped_lock lock(eventsLock);
        CHECK(events.empty()); // Sequence 1 may be prepared, but cannot overtake sequence 0.
    }

    releaseFirst.set_value();
    CHECK(scheduler.Wait(*second) == SubmissionScheduler::WaitResult::Submitted);
    CHECK(scheduler.Wait(*first) == SubmissionScheduler::WaitResult::Submitted);
    scheduler.Shutdown(SubmissionScheduler::ShutdownMode::Drain);

    const std::vector<std::string> expected = {"before-0", "submit-0", "before-1", "submit-1"};
    CHECK(events == expected);
}

TEST_CASE("Submission scheduler applies batch and byte backpressure", "[graphics][submission]")
{
    SubmissionScheduler scheduler(TestOptions(1, 1, 8));
    std::promise<void> submitStarted;
    const auto submitStartedFuture = submitStarted.get_future();
    std::promise<void> releaseSubmit;
    const auto releaseSubmitFuture = releaseSubmit.get_future().share();

    const auto first = scheduler.Enqueue(8,
                                         [&](const std::stop_token&)
                                         {
                                             auto submission = EmptySubmission();
                                             submission.Submit = [&]
                                             {
                                                 submitStarted.set_value();
                                                 releaseSubmitFuture.wait();
                                             };
                                             return submission;
                                         });
    REQUIRE(first);

    const bool submitEntered = submitStartedFuture.wait_for(2s) == std::future_status::ready;
    std::promise<std::optional<SubmissionScheduler::Sequence>> secondTicket;
    auto secondTicketFuture = secondTicket.get_future();
    std::thread producer(
        [&]
        {
            auto second = scheduler.Enqueue(1, [](const std::stop_token&) { return EmptySubmission(); });
            secondTicket.set_value(second);
        });

    const bool producerWasBlocked = secondTicketFuture.wait_for(50ms) == std::future_status::timeout;
    releaseSubmit.set_value();
    const bool secondArrived = secondTicketFuture.wait_for(2s) == std::future_status::ready;
    const auto second = secondArrived ? secondTicketFuture.get() : std::nullopt;
    producer.join();

    CHECK(submitEntered);
    CHECK(producerWasBlocked);
    REQUIRE(second);
    CHECK(scheduler.Wait(*first) == SubmissionScheduler::WaitResult::Submitted);
    CHECK(scheduler.Wait(*second) == SubmissionScheduler::WaitResult::Submitted);
    CHECK_FALSE(scheduler.Enqueue(9, [](const std::stop_token&) { return EmptySubmission(); }));
    scheduler.Shutdown(SubmissionScheduler::ShutdownMode::Drain);
}

TEST_CASE("Submission scheduler cancels pending work and joins an active preparation", "[graphics][submission]")
{
    SubmissionScheduler scheduler(TestOptions(1, 2, 64));
    std::promise<void> preparationStarted;
    const auto preparationStartedFuture = preparationStarted.get_future();
    std::promise<void> stopRequested;
    const auto stopRequestedFuture = stopRequested.get_future();
    std::promise<void> releasePreparation;
    const auto releasePreparationFuture = releasePreparation.get_future().share();
    std::atomic<uint32_t> cancelled = 0;
    std::atomic<uint32_t> submitted = 0;
    std::atomic<uint32_t> secondPreparations = 0;

    const auto first = scheduler.Enqueue(8,
                                         [&](const std::stop_token& stopToken)
                                         {
                                             [[maybe_unused]] const std::stop_callback onStop(
                                                 stopToken, [&] { stopRequested.set_value(); });
                                             preparationStarted.set_value();
                                             releasePreparationFuture.wait();
                                             SubmissionScheduler::PreparedSubmission submission;
                                             submission.Submit = [&] { ++submitted; };
                                             submission.Cancel = [&] { ++cancelled; };
                                             return submission;
                                         });
    REQUIRE(first);
    REQUIRE(preparationStartedFuture.wait_for(2s) == std::future_status::ready);

    const auto second = scheduler.Enqueue(8,
                                          [&](const std::stop_token&)
                                          {
                                              ++secondPreparations;
                                              return EmptySubmission();
                                          });
    REQUIRE(second);

    std::thread shutdown([&] { scheduler.Shutdown(SubmissionScheduler::ShutdownMode::CancelPending); });
    const bool cancellationRequested = stopRequestedFuture.wait_for(2s) == std::future_status::ready;
    releasePreparation.set_value();
    shutdown.join();

    CHECK(cancellationRequested);
    CHECK(scheduler.Wait(*first) == SubmissionScheduler::WaitResult::Cancelled);
    CHECK(scheduler.Wait(*second) == SubmissionScheduler::WaitResult::Cancelled);
    CHECK(cancelled.load() == 1);
    CHECK(submitted.load() == 0);
    CHECK(secondPreparations.load() == 0);
}

TEST_CASE("Submission scheduler propagates preparation failures and cancels later work", "[graphics][submission]")
{
    SubmissionScheduler scheduler(TestOptions(1, 4, 64));
    std::atomic<uint32_t> submitted = 0;
    std::atomic<uint32_t> cancelled = 0;
    std::promise<void> releaseFailure;
    const auto releaseFailureFuture = releaseFailure.get_future().share();

    const auto failed = scheduler.Enqueue(8,
                                          [&](const std::stop_token&) -> SubmissionScheduler::PreparedSubmission
                                          {
                                              releaseFailureFuture.wait();
                                              throw std::runtime_error("synthetic prepare failure");
                                          });
    REQUIRE(failed);

    const auto later = scheduler.Enqueue(8,
                                         [&](const std::stop_token&)
                                         {
                                             SubmissionScheduler::PreparedSubmission submission;
                                             submission.Submit = [&] { ++submitted; };
                                             submission.Cancel = [&] { ++cancelled; };
                                             return submission;
                                         });
    REQUIRE(later);
    releaseFailure.set_value();

    CHECK(scheduler.Wait(*failed) == SubmissionScheduler::WaitResult::Failed);
    CHECK(scheduler.Wait(*later) == SubmissionScheduler::WaitResult::Cancelled);
    CHECK(scheduler.Failure() != nullptr);
    CHECK(submitted.load() == 0);
    CHECK(cancelled.load() <= 1);
    scheduler.Shutdown(SubmissionScheduler::ShutdownMode::Drain);
}

TEST_CASE("Submission scheduler enforces the retained-byte limit independently", "[graphics][submission]")
{
    SubmissionScheduler scheduler(TestOptions(1, 4, 8));
    std::promise<void> submitStarted;
    const auto submitStartedFuture = submitStarted.get_future();
    std::promise<void> releaseSubmit;
    const auto releaseSubmitFuture = releaseSubmit.get_future().share();

    const auto first = scheduler.Enqueue(8,
                                         [&](const std::stop_token&)
                                         {
                                             auto submission = EmptySubmission();
                                             submission.Submit = [&]
                                             {
                                                 submitStarted.set_value();
                                                 releaseSubmitFuture.wait();
                                             };
                                             return submission;
                                         });
    REQUIRE(first);

    const bool submitEntered = submitStartedFuture.wait_for(2s) == std::future_status::ready;
    std::promise<std::optional<SubmissionScheduler::Sequence>> secondTicket;
    auto secondTicketFuture = secondTicket.get_future();
    std::thread producer(
        [&] {
            secondTicket.set_value(
                scheduler.Enqueue(1, [](const std::stop_token&) { return EmptySubmission(); }));
        });

    const bool producerWasBlocked = secondTicketFuture.wait_for(50ms) == std::future_status::timeout;
    releaseSubmit.set_value();
    const bool secondArrived = secondTicketFuture.wait_for(2s) == std::future_status::ready;
    const auto second = secondArrived ? secondTicketFuture.get() : std::nullopt;
    producer.join();

    CHECK(submitEntered);
    CHECK(producerWasBlocked);
    REQUIRE(second);
    CHECK(scheduler.Wait(*first) == SubmissionScheduler::WaitResult::Submitted);
    CHECK(scheduler.Wait(*second) == SubmissionScheduler::WaitResult::Submitted);
    scheduler.Shutdown(SubmissionScheduler::ShutdownMode::Drain);
}

TEST_CASE("Submission scheduler pre-submit failure prevents queue submission", "[graphics][submission]")
{
    SubmissionScheduler scheduler(TestOptions(1, 2, 32));
    std::atomic<uint32_t> submitted = 0;
    std::atomic<uint32_t> cancelled = 0;

    const auto ticket = scheduler.Enqueue(
        8,
        [&](const std::stop_token&)
        {
            SubmissionScheduler::PreparedSubmission submission;
            submission.BeforeSubmit = [] { throw std::runtime_error("synthetic descriptor synchronization failure"); };
            submission.Submit = [&] { ++submitted; };
            submission.Cancel = [&] { ++cancelled; };
            return submission;
        });
    REQUIRE(ticket);

    CHECK(scheduler.Wait(*ticket) == SubmissionScheduler::WaitResult::Failed);
    CHECK(scheduler.Failure() != nullptr);
    CHECK(submitted.load() == 0);
    CHECK(cancelled.load() == 1);
    scheduler.Shutdown(SubmissionScheduler::ShutdownMode::Drain);
}

TEST_CASE("Submission scheduler drain submits every accepted operation", "[graphics][submission]")
{
    SubmissionScheduler scheduler(TestOptions(3, 8, 128));
    std::mutex orderLock;
    std::vector<uint64_t> order;
    std::vector<SubmissionScheduler::Sequence> tickets;

    for (uint64_t i = 0; i < 8; ++i)
    {
        const auto ticket = scheduler.Enqueue(8,
                                              [&, i](const std::stop_token&)
                                              {
                                                  SubmissionScheduler::PreparedSubmission submission;
                                                  submission.Submit = [&, i]
                                                  {
                                                      const std::scoped_lock lock(orderLock);
                                                      order.push_back(i);
                                                  };
                                                  return submission;
                                              });
        REQUIRE(ticket);
        tickets.push_back(*ticket);
    }

    scheduler.Shutdown(SubmissionScheduler::ShutdownMode::Drain);
    for (const auto ticket : tickets)
    {
        CHECK(scheduler.Wait(ticket) == SubmissionScheduler::WaitResult::Submitted);
    }
    CHECK(order == std::vector<uint64_t>{0, 1, 2, 3, 4, 5, 6, 7});
    CHECK(scheduler.Wait(1000) == SubmissionScheduler::WaitResult::UnknownTicket);
}

TEST_CASE("Submission scheduler drains an empty queue and shutdown is idempotent", "[graphics][submission]")
{
    SubmissionScheduler scheduler(TestOptions(2, 4, 64));

    scheduler.Shutdown(SubmissionScheduler::ShutdownMode::Drain);
    scheduler.Shutdown(SubmissionScheduler::ShutdownMode::Drain);

    CHECK(scheduler.Wait(0) == SubmissionScheduler::WaitResult::UnknownTicket);
    CHECK_FALSE(scheduler.Enqueue(1, [](const std::stop_token&) { return EmptySubmission(); }));
    CHECK(scheduler.Failure() == nullptr);
}

TEST_CASE("Submission scheduler cancels prepared work that is waiting behind an earlier sequence",
          "[graphics][submission]")
{
    SubmissionScheduler scheduler(TestOptions(2, 2, 64));
    std::promise<void> firstStarted;
    const auto firstStartedFuture = firstStarted.get_future();
    std::promise<void> releaseFirst;
    const auto releaseFirstFuture = releaseFirst.get_future().share();
    std::promise<void> secondPrepared;
    const auto secondPreparedFuture = secondPrepared.get_future();
    std::atomic<uint32_t> cancelled = 0;
    std::atomic<uint32_t> submitted = 0;

    const auto first = scheduler.Enqueue(8,
                                         [&](const std::stop_token&)
                                         {
                                             firstStarted.set_value();
                                             releaseFirstFuture.wait();
                                             SubmissionScheduler::PreparedSubmission submission;
                                             submission.Submit = [&] { ++submitted; };
                                             submission.Cancel = [&] { ++cancelled; };
                                             return submission;
                                         });
    REQUIRE(first);
    REQUIRE(firstStartedFuture.wait_for(2s) == std::future_status::ready);

    const auto second = scheduler.Enqueue(8,
                                          [&](const std::stop_token&)
                                          {
                                              secondPrepared.set_value();
                                              SubmissionScheduler::PreparedSubmission submission;
                                              submission.Submit = [&] { ++submitted; };
                                              submission.Cancel = [&] { ++cancelled; };
                                              return submission;
                                          });
    REQUIRE(second);
    REQUIRE(secondPreparedFuture.wait_for(2s) == std::future_status::ready);

    std::thread shutdown([&] { scheduler.Shutdown(SubmissionScheduler::ShutdownMode::CancelPending); });
    // Both admitted batches occupy the count limit. This enqueue blocks until
    // shutdown publishes Cancelling, then is rejected before preparation 0 is released.
    CHECK_FALSE(scheduler.Enqueue(8, [](const std::stop_token&) { return EmptySubmission(); }));
    releaseFirst.set_value();
    shutdown.join();

    CHECK(scheduler.Wait(*first) == SubmissionScheduler::WaitResult::Cancelled);
    CHECK(scheduler.Wait(*second) == SubmissionScheduler::WaitResult::Cancelled);
    CHECK(cancelled.load() == 2);
    CHECK(submitted.load() == 0);
}
