#include <algorithm>
#include <atomic>
#include <cstdint>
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
