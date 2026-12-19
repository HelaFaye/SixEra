#include <atomic>
#include <cstdint>
#include <thread>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "Graphics/DescriptorRecordTable.h"

using OpenEra::Graphics::DescriptorRecordTable;

TEST_CASE("Descriptor records distinguish empty keys from invalid slots", "[graphics][descriptors]")
{
    DescriptorRecordTable records(3);
    CHECK(records.Size() == 3);
    CHECK(records.Get(0) == 0);
    CHECK(records.Get(2) == 0);
    CHECK_FALSE(records.Get(3));
    CHECK_FALSE(records.Lock(3));

    auto guard = records.Lock(1);
    REQUIRE(guard);
    CHECK(guard->Get() == 0);
    guard->Set(0x0000'0001'0000'002A);
    CHECK(guard->Get() == 0x0000'0001'0000'002A);
    guard.reset();

    CHECK(records.Get(1) == 0x0000'0001'0000'002A);
}

TEST_CASE("Descriptor record guards serialize updates to one slot", "[graphics][descriptors]")
{
    constexpr uint32_t kWorkers = 8;
    constexpr uint32_t kUpdatesPerWorker = 2000;
    constexpr uint64_t kExpected = static_cast<uint64_t>(kWorkers) * kUpdatesPerWorker;

    DescriptorRecordTable records(1);
    std::atomic<bool> invalidGuard{false};
    std::vector<std::thread> workers;
    workers.reserve(kWorkers);

    for (uint32_t worker = 0; worker < kWorkers; ++worker)
    {
        workers.emplace_back(
            [&records, &invalidGuard]
            {
                for (uint32_t update = 0; update < kUpdatesPerWorker; ++update)
                {
                    auto guard = records.Lock(0);
                    if (!guard)
                    {
                        invalidGuard.store(true, std::memory_order_relaxed);
                        continue;
                    }
                    const uint64_t current = guard->Get();
                    guard->Set(current + 1);
                }
            });
    }

    for (auto& worker : workers)
    {
        worker.join();
    }

    CHECK_FALSE(invalidGuard.load(std::memory_order_relaxed));
    CHECK(records.Get(0) == kExpected);
}

TEST_CASE("Descriptor records use independent slots", "[graphics][descriptors]")
{
    DescriptorRecordTable records(128);
    for (uint32_t slot = 0; slot < records.Size(); ++slot)
    {
        auto guard = records.Lock(slot);
        REQUIRE(guard);
        guard->Set(((static_cast<uint64_t>(slot) + 1) << 32) | slot);
    }

    for (uint32_t slot = 0; slot < records.Size(); ++slot)
    {
        CHECK(records.Get(slot) == (((static_cast<uint64_t>(slot) + 1) << 32) | slot));
    }
}
