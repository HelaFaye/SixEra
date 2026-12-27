#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <random>
#include <set>
#include <thread>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "Graphics/DescriptorDirtySet.h"

using OpenEra::Graphics::DescriptorDirtySet;

TEST_CASE("Descriptor dirty slots are marked, removed and drained", "[graphics][descriptors]")
{
    DescriptorDirtySet empty(0);
    CHECK(empty.Size() == 0);
    CHECK_FALSE(empty.Mark(0));
    CHECK(empty.Take().empty());

    DescriptorDirtySet slots(130);
    CHECK(slots.Size() == 130);
    CHECK_FALSE(slots.Mark(130));

    CHECK(slots.Mark(0));
    CHECK(slots.Mark(63));
    CHECK(slots.Mark(64));
    CHECK(slots.Mark(127));
    CHECK(slots.Mark(129));
    CHECK(slots.All() == std::vector<uint32_t>{0, 63, 64, 127, 129});

    CHECK(slots.Remove(64));
    CHECK_FALSE(slots.Remove(64));
    CHECK_FALSE(slots.Remove(130));
    CHECK(slots.Take() == std::vector<uint32_t>{0, 63, 127, 129});
    CHECK(slots.Take().empty());
    CHECK(slots.All().empty());
}

TEST_CASE("Descriptor dirty slots can be selected by a repeated per-word mask", "[graphics][descriptors]")
{
    DescriptorDirtySet slots(130);
    for (const uint32_t index : {2, 6, 62, 66, 126, 127})
    {
        REQUIRE(slots.Mark(index));
    }

    CHECK(slots.Part(4, 2) == std::vector<uint32_t>{2, 6, 62, 66, 126});
    CHECK(slots.Part(4, 3) == std::vector<uint32_t>{127});
    CHECK(slots.Part(4, 4).empty());
    CHECK(slots.Part(0, 0).empty());
    CHECK(slots.Part(3, 0).empty());
    CHECK(slots.All().size() == 6);
}

TEST_CASE("Descriptor dirty slot tracking retains marks made by concurrent writers", "[graphics][descriptors]")
{
    constexpr uint32_t kSlots = 4096;
    constexpr uint32_t kWorkers = 8;
    DescriptorDirtySet slots(kSlots);
    std::atomic<bool> invalidSlot{false};
    std::vector<std::thread> workers;
    workers.reserve(kWorkers);

    for (uint32_t worker = 0; worker < kWorkers; ++worker)
    {
        workers.emplace_back(
            [worker, &slots, &invalidSlot]
            {
                for (uint32_t slot = worker; slot < kSlots; slot += kWorkers)
                {
                    if (!slots.Mark(slot))
                    {
                        invalidSlot.store(true, std::memory_order_relaxed);
                    }
                }
            });
    }
    for (auto& worker : workers)
    {
        worker.join();
    }

    CHECK_FALSE(invalidSlot.load(std::memory_order_relaxed));
    const auto dirty = slots.Take();
    REQUIRE(dirty.size() == kSlots);
    for (uint32_t slot = 0; slot < kSlots; ++slot)
    {
        CHECK(dirty.at(slot) == slot);
    }
    CHECK(slots.Take().empty());
}

TEST_CASE("Descriptor dirty set agrees with an independent ordered-set oracle", "[graphics][descriptors][oracle]")
{
    constexpr uint32_t kSlots = 257;
    constexpr uint32_t kOperations = 20000;
    constexpr uint32_t kSeed = 0x51A7E123;
    constexpr std::array<uint32_t, 7> kParts = {1, 2, 4, 8, 16, 32, 64};

    DescriptorDirtySet actual(kSlots);
    std::set<uint32_t> expected;
    // NOLINTNEXTLINE(bugprone-random-generator-seed): fixed-seed replay makes the oracle failure reproducible.
    std::mt19937 random(kSeed);

    const auto expectedAll = [&expected](uint64_t mask)
    {
        std::vector<uint32_t> result;
        for (const uint32_t slot : expected)
        {
            if ((mask & (uint64_t{1} << (slot % 64))) != 0)
            {
                result.push_back(slot);
            }
        }
        return result;
    };

    for (uint32_t operation = 0; operation < kOperations; ++operation)
    {
        const uint32_t slot = random() % (kSlots + 2);
        switch (random() % 6)
        {
        case 0:
        case 1:
        {
            const bool expectedResult = slot < kSlots;
            CHECK(actual.Mark(slot) == expectedResult);
            if (expectedResult)
            {
                expected.insert(slot);
            }
            break;
        }
        case 2:
        {
            const bool expectedResult = expected.erase(slot) != 0;
            CHECK(actual.Remove(slot) == expectedResult);
            break;
        }
        case 3:
        {
            const uint64_t mask = (static_cast<uint64_t>(random()) << 32) | random();
            CHECK(actual.All(mask) == expectedAll(mask));
            break;
        }
        case 4:
        {
            const uint32_t parts = kParts.at(random() % kParts.size());
            const uint32_t part = random() % parts;
            std::vector<uint32_t> reference;
            for (const uint32_t marked : expected)
            {
                if (((marked % 64) % parts) == part)
                {
                    reference.push_back(marked);
                }
            }
            CHECK(actual.Part(parts, part) == reference);
            break;
        }
        case 5:
        {
            std::vector<uint32_t> reference(expected.begin(), expected.end());
            CHECK(actual.Take() == reference);
            expected.clear();
            break;
        }
        default:
            FAIL("unreachable operation");
        }
    }

    CHECK(actual.All() == std::vector<uint32_t>(expected.begin(), expected.end()));
}

TEST_CASE("Concurrent dirty-set drains neither lose nor duplicate unique marks",
          "[graphics][descriptors][oracle][concurrency]")
{
    constexpr uint32_t kSlots = 8192;
    constexpr uint32_t kWorkers = 8;
    constexpr uint32_t kDrainers = 2;

    DescriptorDirtySet actual(kSlots);
    std::atomic<uint32_t> activeWorkers{kWorkers};
    std::atomic<bool> invalidSlot{false};
    std::atomic<bool> duplicateDrain{false};
    std::mutex drainedMutex;
    std::set<uint32_t> drained;
    std::vector<std::thread> workers;
    std::vector<std::thread> drainers;
    workers.reserve(kWorkers);
    drainers.reserve(kDrainers);

    for (uint32_t drainer = 0; drainer < kDrainers; ++drainer)
    {
        drainers.emplace_back(
            [&]
            {
                while (activeWorkers.load(std::memory_order_acquire) != 0)
                {
                    const auto batch = actual.Take();
                    {
                        const std::lock_guard lock(drainedMutex);
                        for (const uint32_t slot : batch)
                        {
                            if (!drained.insert(slot).second)
                            {
                                duplicateDrain.store(true, std::memory_order_relaxed);
                            }
                        }
                    }
                    std::this_thread::yield();
                }
            });
    }

    for (uint32_t worker = 0; worker < kWorkers; ++worker)
    {
        workers.emplace_back(
            [worker, &actual, &invalidSlot, &activeWorkers]
            {
                for (uint32_t slot = worker; slot < kSlots; slot += kWorkers)
                {
                    if (!actual.Mark(slot))
                    {
                        invalidSlot.store(true, std::memory_order_relaxed);
                    }
                }
                activeWorkers.fetch_sub(1, std::memory_order_acq_rel);
            });
    }

    for (auto& worker : workers)
    {
        worker.join();
    }
    for (auto& drainer : drainers)
    {
        drainer.join();
    }

    const auto finalBatch = actual.Take();
    {
        const std::lock_guard lock(drainedMutex);
        for (const uint32_t slot : finalBatch)
        {
            if (!drained.insert(slot).second)
            {
                duplicateDrain.store(true, std::memory_order_relaxed);
            }
        }
        REQUIRE_FALSE(invalidSlot.load(std::memory_order_relaxed));
        REQUIRE_FALSE(duplicateDrain.load(std::memory_order_relaxed));
        REQUIRE(drained.size() == kSlots);
        for (uint32_t slot = 0; slot < kSlots; ++slot)
        {
            CHECK(drained.contains(slot));
        }
    }
    CHECK(actual.Take().empty());
}
