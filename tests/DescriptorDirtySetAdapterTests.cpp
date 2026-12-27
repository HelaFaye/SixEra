#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <set>
#include <string_view>
#include <thread>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "DescriptorDirtySetAdapters.h"

using OpenEra::Graphics::Testing::CreateDirtySetAdapter;

namespace
{
uint32_t NextDeterministic(uint32_t& state) noexcept
{
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

std::vector<uint32_t> SelectExpected(const std::set<uint32_t>& expected, uint64_t mask)
{
    std::vector<uint32_t> result;
    for (const uint32_t slot : expected)
    {
        if ((mask & (uint64_t{1} << (slot % 64U))) != 0)
        {
            result.push_back(slot);
        }
    }
    return result;
}

std::vector<uint32_t> SelectExpectedPart(const std::set<uint32_t>& expected, uint32_t parts, uint32_t part)
{
    std::vector<uint32_t> result;
    if (parts == 0 || part >= parts || 64 % parts != 0)
    {
        return result;
    }

    for (const uint32_t slot : expected)
    {
        if (((slot % 64U) % parts) == part)
        {
            result.push_back(slot);
        }
    }
    return result;
}
} // namespace

TEST_CASE("Atomic and mutex dirty-set candidates agree with the independent ordered-set oracle",
          "[graphics][descriptors][comparison][oracle]")
{
    constexpr uint32_t kSlots = 257;
    constexpr uint32_t kOperations = 12000;
    constexpr std::array<uint32_t, 7> kParts = {1, 2, 4, 8, 16, 32, 64};

    for (const std::string_view candidate : {"atomic", "mutex"})
    {
        auto actual = CreateDirtySetAdapter(candidate, kSlots);
        std::set<uint32_t> expected;
        uint32_t randomState = 0x51A7E123;

        for (uint32_t operation = 0; operation < kOperations; ++operation)
        {
            const uint32_t slot = NextDeterministic(randomState) % (kSlots + 2U);
            switch (NextDeterministic(randomState) % 6U)
            {
            case 0:
            case 1:
            {
                const bool expectedResult = slot < kSlots;
                CHECK(actual->Mark(slot) == expectedResult);
                if (expectedResult)
                {
                    expected.insert(slot);
                }
                break;
            }
            case 2:
            {
                const bool expectedResult = expected.erase(slot) != 0;
                CHECK(actual->Remove(slot) == expectedResult);
                break;
            }
            case 3:
            {
                const uint64_t high = static_cast<uint64_t>(NextDeterministic(randomState)) << 32;
                const uint64_t low = NextDeterministic(randomState);
                const uint64_t mask = high | low;
                CHECK(actual->All(mask) == SelectExpected(expected, mask));
                break;
            }
            case 4:
            {
                const uint32_t parts = kParts.at(NextDeterministic(randomState) % kParts.size());
                const uint32_t part = NextDeterministic(randomState) % parts;
                CHECK(actual->Part(parts, part) == SelectExpectedPart(expected, parts, part));
                break;
            }
            case 5:
            {
                const std::vector<uint32_t> reference(expected.begin(), expected.end());
                CHECK(actual->Take() == reference);
                expected.clear();
                break;
            }
            default:
                FAIL("unreachable operation");
            }
        }

        CHECK(actual->All() == std::vector<uint32_t>(expected.begin(), expected.end()));
    }
}

TEST_CASE("Atomic and mutex candidates retain unique marks under concurrent drains",
          "[graphics][descriptors][comparison][concurrency]")
{
    constexpr uint32_t kSlots = 4096;
    constexpr uint32_t kWorkers = 4;
    constexpr uint32_t kDrainers = 2;

    for (const std::string_view candidate : {"atomic", "mutex"})
    {
        auto actual = CreateDirtySetAdapter(candidate, kSlots);
        auto seen = std::make_unique<std::atomic_bool[]>(kSlots);
        for (uint32_t slot = 0; slot < kSlots; ++slot)
        {
            seen[slot].store(false, std::memory_order_relaxed);
        }

        std::atomic<uint32_t> activeWorkers{kWorkers};
        std::atomic<uint32_t> drainedCount{0};
        std::atomic<bool> invalidSlot{false};
        std::atomic<bool> invalidMark{false};
        std::atomic<bool> duplicateDrain{false};
        std::vector<std::thread> workers;
        std::vector<std::thread> drainers;
        workers.reserve(kWorkers);
        drainers.reserve(kDrainers);

        const auto recordBatch = [&actual, &seen, &drainedCount, &invalidSlot, &duplicateDrain, kSlots]
        {
            const auto batch = actual->Take();
            for (const uint32_t slot : batch)
            {
                if (slot >= kSlots)
                {
                    invalidSlot.store(true, std::memory_order_relaxed);
                }
                else if (seen[slot].exchange(true, std::memory_order_acq_rel))
                {
                    duplicateDrain.store(true, std::memory_order_relaxed);
                }
                else
                {
                    drainedCount.fetch_add(1, std::memory_order_relaxed);
                }
            }
        };

        for (uint32_t drainer = 0; drainer < kDrainers; ++drainer)
        {
            drainers.emplace_back(
                [&activeWorkers, &recordBatch]
                {
                    while (activeWorkers.load(std::memory_order_acquire) != 0)
                    {
                        recordBatch();
                        std::this_thread::yield();
                    }
                    recordBatch();
                });
        }

        for (uint32_t worker = 0; worker < kWorkers; ++worker)
        {
            workers.emplace_back(
                [worker, &actual, &activeWorkers, &invalidMark]
                {
                    for (uint32_t slot = worker; slot < kSlots; slot += kWorkers)
                    {
                        if (!actual->Mark(slot))
                        {
                            invalidMark.store(true, std::memory_order_relaxed);
                            break;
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
        recordBatch();

        CHECK_FALSE(invalidSlot.load(std::memory_order_relaxed));
        CHECK_FALSE(invalidMark.load(std::memory_order_relaxed));
        CHECK_FALSE(duplicateDrain.load(std::memory_order_relaxed));
        CHECK(drainedCount.load(std::memory_order_relaxed) == kSlots);
        for (uint32_t slot = 0; slot < kSlots; ++slot)
        {
            CHECK(seen[slot].load(std::memory_order_relaxed));
        }
        CHECK(actual->Take().empty());
    }
}
