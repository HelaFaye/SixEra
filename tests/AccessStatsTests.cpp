#include <bit>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <future>
#include <string>
#include <thread>

#include <catch2/catch_test_macros.hpp>

#include "Kernel/AccessStats.h"

using namespace OpenEra::Kernel;

TEST_CASE("JSON access profiles escape paths and redact process addresses", "[kernel][access-stats]")
{
    AccessStats stats;
    constexpr uintptr_t kAddress = 0x7ABCDEF012;
    stats.RecordFileRead("synthetic/quote\"line\nbreak.rpf", 0x2000, 512, 25);
    stats.RecordMemoryRead(std::bit_cast<const void*>(kAddress), 0x100, 5);

    const std::string json = stats.FormatJsonReport();
    CHECK(json.find("\"format\": \"repack.upload/access-profile\"") != std::string::npos);
    CHECK(json.find("\"format_version\": 1") != std::string::npos);
    CHECK(json.find("\"ranges_complete\": true") != std::string::npos);
    CHECK(json.find("\"range_count\": 2") != std::string::npos);
    CHECK(json.find(R"(synthetic/quote\"line\nbreak.rpf)") != std::string::npos);
    CHECK(json.find("\"precision\": \"address_only\", \"offset_bytes\": null") != std::string::npos);
    CHECK(json.find(std::to_string(kAddress)) == std::string::npos);
}

TEST_CASE("Versioned access JSON includes every range beyond the human report limit", "[kernel][access-stats]")
{
    AccessStats stats;
    constexpr std::size_t kRangeCount = 130;
    for (std::size_t index = 0; index < kRangeCount; ++index)
    {
        stats.RecordFileRead("synthetic/fixture.rpf", static_cast<uint64_t>(index) * 0x10000, 1, 1);
    }

    const std::string json = stats.FormatJsonReport();
    CHECK(json.find("\"range_count\": 130") != std::string::npos);
    std::size_t exactRangeCount = 0;
    std::size_t position = 0;
    constexpr std::string_view kExactRange = R"("precision": "exact")";
    while ((position = json.find(kExactRange, position)) != std::string::npos)
    {
        ++exactRangeCount;
        position += kExactRange.size();
    }
    CHECK(exactRangeCount == kRangeCount);
}

TEST_CASE("Access statistics are opt-in and can be enabled for an individual run", "[kernel][access-stats]")
{
    AccessStats stats(false);
    stats.RecordFileRead("synthetic/fixture.rpf", 0x1000, 512, 10);
    CHECK(stats.Snapshot().FileRequests == 0);

    stats.SetEnabled(true);
    stats.RecordFileRead("synthetic/fixture.rpf", 0x1000, 512, 10);
    CHECK(stats.Snapshot().FileRequests == 1);

    stats.SetEnabled(false);
    stats.RecordFileRead("synthetic/fixture.rpf", 0x1000, 512, 10);
    CHECK(stats.Snapshot().FileRequests == 1);
    CHECK(stats.Snapshot().Ranges.size() == 1);
    CHECK_FALSE(stats.IsEnabled());
    CHECK(stats.FormatReport().find("synthetic/fixture.rpf") != std::string::npos);
    CHECK(stats.FormatJsonReport().find("synthetic/fixture.rpf") != std::string::npos);
}

TEST_CASE("File reads aggregate repeated 64 KiB source ranges", "[kernel][access-stats]")
{
    AccessStats stats;
    stats.RecordFileRead("data/common.rpf", 0x1000, 0x2000, 10);
    stats.RecordFileRead("data/common.rpf", 0x1800, 0x1000, 20);
    stats.RecordFileRead("data/common.rpf", 0x11000, 0x1000, 30);

    const auto snapshot = stats.Snapshot();
    CHECK(snapshot.FileRequests == 3);
    CHECK(snapshot.FileBytes == 0x4000);
    REQUIRE(snapshot.Ranges.size() == 2);
    CHECK(snapshot.Ranges.at(0).Source == "data/common.rpf");
    CHECK(snapshot.Ranges.at(0).Offset == 0);
    CHECK(snapshot.Ranges.at(0).FileRequests == 2);
    CHECK(snapshot.Ranges.at(0).FileBytes == 0x3000);
}

TEST_CASE("Memory-source reads map back to exact file offsets when the copy is one-to-one", "[kernel][access-stats]")
{
    AccessStats stats;
    constexpr uintptr_t kBase = 0x100000;
    const void* const base = std::bit_cast<const void*>(kBase);
    stats.RegisterFileBackedMemory(base, 0x20000, "data/common.rpf", 0x40000, 0x20000, true);
    stats.RecordMemoryRead(std::bit_cast<const void*>(kBase + 0x1000), 0x1000, 25);

    const auto snapshot = stats.Snapshot();
    CHECK(snapshot.MemoryRequests == 1);
    CHECK(snapshot.UnattributedMemoryRequests == 0);
    REQUIRE(snapshot.Ranges.size() == 1);
    CHECK(snapshot.Ranges.at(0).Source == "data/common.rpf");
    CHECK(snapshot.Ranges.at(0).Offset == 0x40000);
    CHECK(snapshot.Ranges.at(0).Precision == AccessPrecision::Exact);
    CHECK(snapshot.Ranges.at(0).MemoryRequests == 1);
    CHECK(snapshot.Ranges.at(0).MemoryBytes == 0x1000);
}

TEST_CASE("Transformed memory origins are reported as a source span, not exact offsets", "[kernel][access-stats]")
{
    AccessStats stats;
    constexpr uintptr_t kBase = 0x200000;
    const void* const base = std::bit_cast<const void*>(kBase);
    stats.RegisterFileBackedMemory(base, 0x8000, "data/stream.rpf", 0x30000, 0x2000, false);
    stats.RecordMemoryRead(std::bit_cast<const void*>(kBase + 0x1000), 0x1000, 5);

    const auto snapshot = stats.Snapshot();
    REQUIRE(snapshot.Ranges.size() == 1);
    CHECK(snapshot.Ranges.at(0).Offset == 0x30000);
    CHECK(snapshot.Ranges.at(0).ExtentBytes == 0x2000);
    CHECK(snapshot.Ranges.at(0).Precision == AccessPrecision::SourceSpan);
}

TEST_CASE("Transformed provenance preserves the complete source extent across multiple buckets",
          "[kernel][access-stats]")
{
    AccessStats stats;
    const void* const base = std::bit_cast<const void*>(uintptr_t{0x280000});
    stats.RegisterFileBackedMemory(base, 0x30000, "data/large.rpf", 0x3F000, 0x18000, false);
    stats.RecordMemoryRead(std::bit_cast<const void*>(uintptr_t{0x281000}), 0x1000, 5);

    const auto snapshot = stats.Snapshot();
    REQUIRE(snapshot.Ranges.size() == 1);
    CHECK(snapshot.Ranges.front().Offset == 0x3F000);
    CHECK(snapshot.Ranges.front().ExtentBytes == 0x18000);
    CHECK(snapshot.Ranges.front().MemoryRequests == 1);
    CHECK(snapshot.Ranges.front().MemoryBytes == 0x1000);
    CHECK(snapshot.Ranges.front().Precision == AccessPrecision::SourceSpan);
}

TEST_CASE("Memory-origin copies preserve exactness only for equal-sized untransformed copies", "[kernel][access-stats]")
{
    AccessStats stats;
    constexpr uintptr_t kSource = 0x300000;
    constexpr uintptr_t kDestination = 0x400000;
    const void* const source = std::bit_cast<const void*>(kSource);
    const void* const destination = std::bit_cast<const void*>(kDestination);
    stats.RegisterFileBackedMemory(source, 0x10000, "data/a.rpf", 0x8000, 0x10000, true);
    const void* const copiedSource = std::bit_cast<const void*>(kSource + 0x2000);
    stats.CopyMemoryOrigin(copiedSource, destination, 0x2000, 0x2000, true);
    stats.RecordMemoryRead(std::bit_cast<const void*>(kDestination + 0x100), 0x100, 1);

    const auto snapshot = stats.Snapshot();
    REQUIRE(snapshot.Ranges.size() == 1);
    CHECK(snapshot.Ranges.at(0).Offset == 0); // 64 KiB bucket containing source offset 0xA000.
    CHECK(snapshot.Ranges.at(0).Precision == AccessPrecision::Exact);
    CHECK(snapshot.Ranges.at(0).MemoryBytes == 0x100);
}

TEST_CASE("Releasing or replacing a memory range prevents stale file attribution", "[kernel][access-stats]")
{
    AccessStats stats;
    constexpr uintptr_t kBase = 0x500000;
    stats.RegisterFileBackedMemory(std::bit_cast<const void*>(kBase), 0x10000, "data/old.rpf", 0, 0x10000, true);
    stats.InvalidateMemory(std::bit_cast<const void*>(kBase), 0);
    stats.RecordMemoryRead(std::bit_cast<const void*>(kBase), 0x1000, 1);

    const auto snapshot = stats.Snapshot();
    CHECK(snapshot.UnattributedMemoryRequests == 1);
    REQUIRE(snapshot.Ranges.size() == 1);
    CHECK(snapshot.Ranges.at(0).Precision == AccessPrecision::AddressOnly);
}

TEST_CASE("Invalidating an allocation removes provenance for interior DirectStorage destinations",
          "[kernel][access-stats]")
{
    AccessStats stats;
    constexpr uintptr_t kAllocation = 0x600000;
    const void* const destination = std::bit_cast<const void*>(kAllocation + 0x4000);
    stats.RegisterFileBackedMemory(destination, 0x2000, "data/asset.rpf", 0x20000, 0x2000, true);
    stats.InvalidateMemory(std::bit_cast<const void*>(kAllocation), 0x10000);
    stats.RecordMemoryRead(destination, 0x1000, 10);

    const auto snapshot = stats.Snapshot();
    CHECK(snapshot.UnattributedMemoryRequests == 1);
    REQUIRE(snapshot.Ranges.size() == 1);
    CHECK(snapshot.Ranges.front().Precision == AccessPrecision::AddressOnly);
}

TEST_CASE("Access reports state their coverage and distinguish precise from approximate attribution",
          "[kernel][access-stats]")
{
    AccessStats stats;
    stats.RecordFileRead("data/a.rpf", 0, 4096, 12);
    const std::string report = stats.FormatReport();
    CHECK(report.find("not arbitrary CPU/GPU load counts") != std::string::npos);
    CHECK(report.find("data/a.rpf") != std::string::npos);
}

TEST_CASE("Disabling access statistics drains in-flight reads and their provenance updates",
          "[kernel][access-stats][concurrency]")
{
    AccessStats stats;
    std::promise<void> started;
    std::promise<void> release;
    const auto releaseFuture = release.get_future().share();
    std::atomic<bool> operationActive{false};
    constexpr uintptr_t kDestination = 0x700000;

    std::thread worker(
        [&]
        {
            auto operation = stats.BeginOperation();
            operationActive.store(static_cast<bool>(operation), std::memory_order_relaxed);
            started.set_value();
            releaseFuture.wait();
            stats.RecordFileRead("synthetic/in-flight.rpf", 0x20000, 0x1000, 10, &operation);
            stats.RegisterFileBackedMemory(std::bit_cast<const void*>(kDestination), 0x1000, "synthetic/in-flight.rpf",
                                           0x20000, 0x1000, true, &operation);
            stats.RecordMemoryRead(std::bit_cast<const void*>(kDestination + 0x100), 0x200, 5, &operation);
        });

    started.get_future().wait();
    CHECK(operationActive.load(std::memory_order_relaxed));

    std::promise<void> freezeStarted;
    auto freeze = std::async(std::launch::async,
                             [&]
                             {
                                 freezeStarted.set_value();
                                 stats.SetEnabled(false);
                             });
    freezeStarted.get_future().wait();
    const auto freezeDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (stats.IsEnabled() && std::chrono::steady_clock::now() < freezeDeadline)
    {
        std::this_thread::yield();
    }
    const bool freezeDisabledNewOperations = !stats.IsEnabled();
    const bool returnedBeforeOperationFinished =
        freeze.wait_for(std::chrono::milliseconds(25)) == std::future_status::ready;

    release.set_value();
    worker.join();
    freeze.get();

    CHECK(freezeDisabledNewOperations);
    CHECK_FALSE(returnedBeforeOperationFinished);
    CHECK_FALSE(stats.IsEnabled());
    const auto snapshot = stats.Snapshot();
    CHECK(snapshot.FileRequests == 1);
    CHECK(snapshot.FileBytes == 0x1000);
    CHECK(snapshot.MemoryRequests == 1);
    CHECK(snapshot.MemoryBytes == 0x200);
    CHECK(snapshot.UnattributedMemoryRequests == 0);
    REQUIRE(snapshot.Ranges.size() == 1);
    CHECK(snapshot.Ranges.front().FileRequests == 1);
    CHECK(snapshot.Ranges.front().MemoryRequests == 1);

    auto lateOperation = stats.BeginOperation();
    CHECK_FALSE(static_cast<bool>(lateOperation));
    stats.RecordFileRead("synthetic/late.rpf", 0x30000, 0x1000, 10, &lateOperation);
    CHECK(stats.Snapshot().FileRequests == 1);
}

TEST_CASE("Finalizing on an active DirectStorage worker revokes its own scope without self-deadlock",
          "[kernel][access-stats][concurrency]")
{
    AccessStats stats;
    auto operation = stats.BeginOperation();
    REQUIRE(static_cast<bool>(operation));

    stats.RecordFileRead("synthetic/crash-worker.rpf", 0x10000, 0x1000, 10, &operation);
    stats.SetEnabled(false);

    CHECK_FALSE(stats.IsEnabled());
    const auto snapshot = stats.Snapshot();
    CHECK(snapshot.FileRequests == 1);
    CHECK(snapshot.DroppedEvents == 1);
    stats.RecordFileRead("synthetic/late-after-crash.rpf", 0x20000, 0x1000, 10, &operation);
    CHECK(stats.Snapshot().FileRequests == 1);

    stats.SetEnabled(true);
    stats.RecordFileRead("synthetic/stale-after-reenable.rpf", 0x30000, 0x1000, 10, &operation);
    CHECK(stats.Snapshot().FileRequests == 1);

    auto freshOperation = stats.BeginOperation();
    REQUIRE(static_cast<bool>(freshOperation));
    stats.RecordFileRead("synthetic/fresh-after-reenable.rpf", 0x40000, 0x1000, 10, &freshOperation);
    CHECK(stats.Snapshot().FileRequests == 2);
}

TEST_CASE("Access reports disclose omitted rows when the display limit is reached", "[kernel][access-stats]")
{
    AccessStats stats;
    constexpr size_t kRangeCount = 130;
    for (size_t index = 0; index < kRangeCount; ++index)
    {
        stats.RecordFileRead("synthetic/fixture.rpf", static_cast<uint64_t>(index) * 0x10000, 1, 1);
    }

    const std::string report = stats.FormatReport();
    CHECK(report.find("Range rows shown: 128 of 130") != std::string::npos);
    CHECK(report.find("Omitted range rows: 2") != std::string::npos);
}
