#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <thread>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "Graphics/DescriptorHeapTracker.h"

using OpenEra::Graphics::DescriptorCopySlot;
using OpenEra::Graphics::DescriptorHeapInfo;
using OpenEra::Graphics::DescriptorHeapTracker;
using OpenEra::Graphics::DescriptorResourceRef;

namespace
{
DescriptorHeapInfo HeapInfo(uint32_t logical = 8, uint32_t native = 8, uint32_t reserved = 0,
                            uint32_t type = 0) noexcept
{
    return DescriptorHeapInfo{.Id = 0,
                              .LifetimeGeneration = 1,
                              .Type = type,
                              .Flags = 0,
                              .Increment = 32,
                              .LogicalCapacity = logical,
                              .NativeCapacity = native,
                              .ReservedCapacity = reserved,
                              .CpuStart = 0x1000,
                              .GpuStart = 0x2000};
}
} // namespace

TEST_CASE("Descriptor heap tracker uses actual backing capacity and reserved slots", "[graphics][descriptors]")
{
    auto heap = std::make_shared<DescriptorHeapTracker>(HeapInfo(8, 6, 2));
    CHECK(heap->Size() == 4);
    CHECK_FALSE(heap->Write(4));
    CHECK_FALSE(heap->Invalidate(4));
    CHECK(heap->Write(0));
    CHECK(heap->Write(3));

    const auto dirty = heap->TakeDirty();
    REQUIRE(dirty.size() == 2);
    CHECK(dirty.at(0).Slot == 0);
    CHECK(dirty.at(1).Slot == 3);
    CHECK(dirty.at(0).Valid);
    CHECK(dirty.at(1).Valid);
}

TEST_CASE("Descriptor heap tracker requires a successful native callback before publishing writes",
          "[graphics][descriptors]")
{
    auto heap = std::make_shared<DescriptorHeapTracker>(HeapInfo());
    const auto noResources = std::span<const DescriptorResourceRef>{};
    bool callbackInvoked = false;
    const auto successfulWrite = [](void* context) -> bool
    {
        *static_cast<bool*>(context) = true;
        return true;
    };

    CHECK_FALSE(heap->WriteWithContext(1, noResources, nullptr, &callbackInvoked));
    CHECK_FALSE(heap->WriteWithContext(1, noResources, successfulWrite, nullptr));
    CHECK_FALSE(callbackInvoked);
    CHECK_FALSE(heap->IsPoisoned());

    const auto unpublished = heap->SnapshotRange(1, 1);
    REQUIRE(unpublished);
    CHECK_FALSE(unpublished->front().Valid);
    CHECK(unpublished->front().Generation == 0);

    CHECK(heap->WriteWithContext(1, noResources, successfulWrite, &callbackInvoked));
    CHECK(callbackInvoked);
    const auto published = heap->SnapshotRange(1, 1);
    REQUIRE(published);
    CHECK(published->front().Valid);
    CHECK(published->front().Generation == 1);

    auto rejectedHeap = std::make_shared<DescriptorHeapTracker>(HeapInfo());
    const auto rejectedWrite = [](void*) -> bool { return false; };
    CHECK_FALSE(rejectedHeap->WriteWithContext(1, noResources, rejectedWrite, &callbackInvoked));
    CHECK(rejectedHeap->IsPoisoned());
    CHECK_FALSE(rejectedHeap->AcquireRange(1, 1));
}

TEST_CASE("Descriptor heap tracker resolves GPU handles only within a shader-visible heap", "[graphics][descriptors]")
{
    constexpr uint32_t kViewHeap = 0;
    constexpr uint32_t kShaderVisible = 1;
    auto heapInfo = HeapInfo(8, 8, 2, kViewHeap);
    heapInfo.Flags = kShaderVisible;
    auto heap = std::make_shared<DescriptorHeapTracker>(heapInfo);

    CHECK(heap->ResolveGpuHandle(0x2000, kViewHeap, kShaderVisible) == 0);
    CHECK(heap->ResolveGpuHandle(0x2040, kViewHeap, kShaderVisible) == 2);
    CHECK_FALSE(heap->ResolveGpuHandle(0x2001, kViewHeap, kShaderVisible));
    CHECK_FALSE(heap->ResolveGpuHandle(0x1FE0, kViewHeap, kShaderVisible));
    CHECK_FALSE(heap->ResolveGpuHandle(0x20C0, kViewHeap, kShaderVisible));
    CHECK_FALSE(heap->ResolveGpuHandle(0x2000, 1, kShaderVisible));
    CHECK_FALSE(heap->ResolveGpuHandle(0x2000, kViewHeap, 2));

    auto zeroStart = HeapInfo(8, 8, 0, kViewHeap);
    zeroStart.Flags = kShaderVisible;
    zeroStart.GpuStart = 0;
    auto withoutGpuBase = std::make_shared<DescriptorHeapTracker>(zeroStart);
    CHECK_FALSE(withoutGpuBase->ResolveGpuHandle(0, kViewHeap, kShaderVisible));
}

TEST_CASE("Descriptor submission lease reports nested retained vector storage",
          "[graphics][descriptors][budget]")
{
    auto withResource = std::make_shared<DescriptorHeapTracker>(HeapInfo());
    auto withoutResource = std::make_shared<DescriptorHeapTracker>(HeapInfo());
    auto resource = std::make_shared<uint64_t>(0x1234);
    const std::array<DescriptorResourceRef, 1> references{resource};
    REQUIRE(withResource->Write(2, references));
    REQUIRE(withoutResource->Write(2));

    auto populatedLease = withResource->AcquireRange(2, 1);
    auto emptyLease = withoutResource->AcquireRange(2, 1);
    REQUIRE(populatedLease);
    REQUIRE(emptyLease);

    const auto populatedBytes = populatedLease->RetainedStorageBytes();
    const auto emptyBytes = emptyLease->RetainedStorageBytes();
    REQUIRE(populatedBytes);
    REQUIRE(emptyBytes);
    CHECK(*populatedBytes > *emptyBytes);
    CHECK(*emptyBytes >= sizeof(DescriptorSubmissionLease));
}

TEST_CASE("Descriptor submission lease reports nested retained vector storage",
          "[graphics][descriptors][budget]")
{
    auto withResource = std::make_shared<DescriptorHeapTracker>(HeapInfo());
    auto withoutResource = std::make_shared<DescriptorHeapTracker>(HeapInfo());
    auto resource = std::make_shared<uint64_t>(0x1234);
    const std::array<DescriptorResourceRef, 1> references{resource};
    REQUIRE(withResource->Write(2, references));
    REQUIRE(withoutResource->Write(2));

    auto populatedLease = withResource->AcquireRange(2, 1);
    auto emptyLease = withoutResource->AcquireRange(2, 1);
    REQUIRE(populatedLease);
    REQUIRE(emptyLease);

    const auto populatedBytes = populatedLease->RetainedStorageBytes();
    const auto emptyBytes = emptyLease->RetainedStorageBytes();
    REQUIRE(populatedBytes);
    REQUIRE(emptyBytes);
    CHECK(*populatedBytes > *emptyBytes);
    CHECK(*emptyBytes >= sizeof(DescriptorSubmissionLease));
}

TEST_CASE("Descriptor heap tracker pins descriptor generations until a submission lease retires",
          "[graphics][descriptors]")
{
    auto heap = std::make_shared<DescriptorHeapTracker>(HeapInfo());
    auto resource = std::make_shared<uint64_t>(0x1234);
    const std::weak_ptr<uint64_t> weak = resource;
    std::array<DescriptorResourceRef, 1> refs{resource};

    REQUIRE(heap->Write(2, refs));
    refs.front().reset();
    const std::array<uint32_t, 1> slots{2};
    auto lease = heap->Acquire(slots);
    REQUIRE(lease);
    REQUIRE(lease->SlotCount() == 1);
    const uint64_t oldGeneration = lease->Slots().front().Generation;

    CHECK_FALSE(heap->Write(2));
    {
        const auto pinned = heap->SnapshotRange(2, 1);
        REQUIRE(pinned);
        CHECK(pinned->front().Generation == oldGeneration);
        REQUIRE(pinned->front().Resources.size() == 1);
    }

    resource.reset();
    CHECK_FALSE(weak.expired());
    lease.reset();
    REQUIRE(heap->Write(2));

    const auto retired = heap->SnapshotRange(2, 1);
    REQUIRE(retired);
    CHECK(retired->front().Generation > oldGeneration);
    CHECK(retired->front().Resources.empty());
    CHECK(weak.expired());
}

TEST_CASE("Descriptor heap tracker copies metadata only for valid non-overlapping ranges", "[graphics][descriptors]")
{
    auto source = std::make_shared<DescriptorHeapTracker>(HeapInfo(8, 8, 0, 0));
    auto destination = std::make_shared<DescriptorHeapTracker>(HeapInfo(8, 8, 0, 0));
    CHECK(source->Info().Id != destination->Info().Id);
    auto resource = std::make_shared<uint64_t>(0x5678);
    const std::array<DescriptorResourceRef, 1> refs{resource};
    REQUIRE(source->Write(1, refs));
    REQUIRE(source->Write(2));

    CHECK(destination->CopyFrom(*source, 1, 3, 2));
    auto copied = destination->SnapshotRange(3, 2);
    REQUIRE(copied);
    CHECK(copied->at(0).Valid);
    CHECK(copied->at(0).Resources.size() == 1);
    CHECK(copied->at(1).Valid);
    CHECK(copied->at(1).Resources.empty());

    CHECK_FALSE(source->CopyFrom(*source, 1, 2, 2));
    CHECK_FALSE(destination->CopyFrom(*source, 7, 0, 2));
    CHECK_FALSE(destination->CopyFrom(*source, 0, 7, 2));
}

TEST_CASE("Descriptor heap tracker retains dirty marks across concurrent writers and drains", "[graphics][descriptors]")
{
    constexpr uint32_t kSlots = 512;
    constexpr uint32_t kWriters = 8;
    constexpr uint32_t kWritesPerSlot = 64;
    auto heap = std::make_shared<DescriptorHeapTracker>(HeapInfo(kSlots, kSlots));
    std::atomic<bool> failed{false};
    std::vector<std::atomic<bool>> observed(kSlots);
    for (auto& slot : observed)
    {
        slot.store(false, std::memory_order_relaxed);
    }
    std::vector<std::thread> writers;
    writers.reserve(kWriters);

    for (uint32_t worker = 0; worker < kWriters; ++worker)
    {
        writers.emplace_back(
            [heap, worker, &failed, &observed]
            {
                for (uint32_t slot = worker; slot < kSlots; slot += kWriters)
                {
                    for (uint32_t write = 0; write < kWritesPerSlot; ++write)
                    {
                        if (!heap->Write(slot))
                        {
                            failed.store(true, std::memory_order_relaxed);
                        }
                        if ((write % 8) == 0)
                        {
                            const auto dirty = heap->TakeDirty();
                            for (const auto& entry : dirty)
                            {
                                observed.at(entry.Slot).store(true, std::memory_order_relaxed);
                            }
                        }
                    }
                }
            });
    }
    for (auto& writer : writers)
    {
        writer.join();
    }

    const auto final = heap->TakeDirty();
    for (const auto& entry : final)
    {
        observed.at(entry.Slot).store(true, std::memory_order_relaxed);
    }
    CHECK_FALSE(failed.load(std::memory_order_relaxed));
    for (const auto& slot : observed)
    {
        CHECK(slot.load(std::memory_order_relaxed));
    }
    const auto all = heap->SnapshotRange(0, kSlots);
    REQUIRE(all);
    for (const auto& slot : *all)
    {
        CHECK(slot.Valid);
        CHECK(slot.Generation == kWritesPerSlot);
    }
}

TEST_CASE("Descriptor heap tracker invalidates write-watched ranges and rejects pinned mutations",
          "[graphics][descriptors]")
{
    auto heap = std::make_shared<DescriptorHeapTracker>(HeapInfo());
    REQUIRE(heap->Write(2));
    REQUIRE(heap->Write(3));
    const auto before = heap->SnapshotRange(2, 2);
    REQUIRE(before);
    REQUIRE(before->size() == 2);

    REQUIRE(heap->InvalidateRange(2, 2));
    const auto after = heap->SnapshotRange(2, 2);
    REQUIRE(after);
    REQUIRE(after->size() == 2);
    CHECK_FALSE(after->at(0).Valid);
    CHECK_FALSE(after->at(1).Valid);
    CHECK(after->at(0).Generation > before->at(0).Generation);
    CHECK(after->at(1).Generation > before->at(1).Generation);
    CHECK_FALSE(heap->AcquireRange(2, 2));

    CHECK(heap->InvalidateRange(heap->Size(), 0));
    CHECK_FALSE(heap->InvalidateRange(heap->Size(), 1));
}

TEST_CASE("Descriptor heap tracker poisons pinned write-watch slots", "[graphics][descriptors]")
{
    auto heap = std::make_shared<DescriptorHeapTracker>(HeapInfo());
    REQUIRE(heap->Write(2));
    const std::array<uint32_t, 1> slots{2};
    auto lease = heap->Acquire(slots);
    REQUIRE(lease);

    CHECK_FALSE(heap->InvalidateRange(2, 1));
    CHECK(heap->IsPoisoned());
    CHECK_FALSE(heap->Acquire(slots));
    lease.reset();
}

TEST_CASE("Descriptor heap tracker acquires table ranges as a fail-closed submission lease", "[graphics][descriptors]")
{
    auto heap = std::make_shared<DescriptorHeapTracker>(HeapInfo());
    auto secondHeap = std::make_shared<DescriptorHeapTracker>(HeapInfo());
    REQUIRE(heap->Write(2));
    REQUIRE(heap->Write(3));
    REQUIRE(secondHeap->Write(5));

    auto lease = heap->AcquireRange(2, 2);
    REQUIRE(lease);
    CHECK(lease->HeapCount() == 1);
    CHECK(lease->SlotCount() == 2);
    const auto leaseSlots = lease->Slots();
    auto leaseSlot = leaseSlots.begin();
    REQUIRE(leaseSlot != leaseSlots.end());
    CHECK(leaseSlot->Slot == 2);
    ++leaseSlot;
    REQUIRE(leaseSlot != leaseSlots.end());
    CHECK(leaseSlot->Slot == 3);
    ++leaseSlot;
    CHECK(leaseSlot == leaseSlots.end());

    const std::array<OpenEra::Graphics::DescriptorHeapRange, 3> ranges{{
        {.Heap = heap, .Start = 2, .Count = 1},
        {.Heap = secondHeap, .Start = 5, .Count = 1},
        {.Heap = heap, .Start = 3, .Count = 1},
    }};
    auto combined = DescriptorHeapTracker::AcquireRanges(ranges);
    REQUIRE(combined);
    CHECK(combined->HeapCount() == 2);
    CHECK(combined->SlotCount() == 3);
    CHECK(combined->ValidateForSubmit());
    const auto combinedSlots = combined->Slots();
    auto combinedSlot = combinedSlots.begin();
    REQUIRE(combinedSlot != combinedSlots.end());
    CHECK(combinedSlot->Slot == 2);
    ++combinedSlot;
    REQUIRE(combinedSlot != combinedSlots.end());
    CHECK(combinedSlot->Slot == 5);
    ++combinedSlot;
    REQUIRE(combinedSlot != combinedSlots.end());
    CHECK(combinedSlot->Slot == 3);
    ++combinedSlot;
    CHECK(combinedSlot == combinedSlots.end());

    const std::array<OpenEra::Graphics::DescriptorHeapRange, 2> invalidRanges{{
        {.Heap = heap, .Start = 2, .Count = 1},
        {.Heap = secondHeap, .Start = 6, .Count = 1},
    }};
    CHECK_FALSE(DescriptorHeapTracker::AcquireRanges(invalidRanges));
    CHECK_FALSE(heap->AcquireRange(2, 3));
    CHECK_FALSE(heap->AcquireRange(8, 1));
    CHECK_FALSE(heap->AcquireRange(4, 1));
}

TEST_CASE("Descriptor submission lease revalidates its admitted slot generations", "[graphics][descriptors]")
{
    auto heap = std::make_shared<DescriptorHeapTracker>(HeapInfo());
    REQUIRE(heap->Write(2));
    REQUIRE(heap->Write(3));

    auto lease = heap->AcquireRange(2, 2);
    REQUIRE(lease);
    CHECK(lease->ValidateForSubmit());

    // A write-watch mutation of a pinned slot poisons the heap. Validation
    // rejects this same lease rather than reacquiring a newer generation.
    CHECK_FALSE(heap->InvalidateRange(3, 1));
    CHECK(heap->IsPoisoned());
    CHECK_FALSE(lease->ValidateForSubmit());
}

TEST_CASE("Descriptor submission lease validation observes heap closure", "[graphics][descriptors]")
{
    auto heap = std::make_shared<DescriptorHeapTracker>(HeapInfo());
    REQUIRE(heap->Write(1));
    auto lease = heap->AcquireRange(1, 1);
    REQUIRE(lease);
    CHECK(lease->ValidateForSubmit());

    heap->Close();
    CHECK_FALSE(lease->ValidateForSubmit());
}

TEST_CASE("Descriptor submission lease prevents heap close from destroying captured state", "[graphics][descriptors]")
{
    auto owner = std::make_shared<uint64_t>(0xfeed);
    const std::weak_ptr<uint64_t> weak = owner;
    auto heap = std::make_shared<DescriptorHeapTracker>(HeapInfo(), owner);
    REQUIRE(heap->Write(0));
    const std::array<uint32_t, 1> slots{0};
    auto lease = heap->Acquire(slots);
    REQUIRE(lease);

    heap->Close();
    CHECK(heap->IsClosed());
    CHECK_FALSE(heap->Write(0));
    heap.reset();
    owner.reset();
    CHECK_FALSE(weak.expired());
    lease.reset();
    CHECK(weak.expired());
}

TEST_CASE("Descriptor submission leases pin slots against writes and copy destinations", "[graphics][descriptors]")
{
    auto source = std::make_shared<DescriptorHeapTracker>(HeapInfo());
    auto destination = std::make_shared<DescriptorHeapTracker>(HeapInfo());
    REQUIRE(source->Write(1));
    REQUIRE(destination->Write(2));

    auto first = destination->AcquireRange(2, 1);
    REQUIRE(first);
    CHECK_FALSE(destination->Write(2));
    CHECK_FALSE(destination->CopyFrom(*source, 1, 2, 1));
    CHECK_FALSE(destination->IsPoisoned());

    const std::array<DescriptorCopySlot, 1> copy{{
        {.Source = source, .SourceSlot = 1, .Destination = destination, .DestinationSlot = 2},
    }};
    bool nativeCopyCalled = false;
    CHECK_FALSE(DescriptorHeapTracker::CopyBatchWith(copy, [&] { nativeCopyCalled = true; }));
    CHECK_FALSE(nativeCopyCalled);
    CHECK_FALSE(destination->IsPoisoned());

    auto second = destination->AcquireRange(2, 1);
    REQUIRE(second);
    REQUIRE(first->Merge(std::move(*second)));
    CHECK(first->ValidateForSubmit());
    second.reset();
    first.reset();

    CHECK(destination->Write(2));
    REQUIRE(destination->AcquireRange(2, 1));
}

TEST_CASE("Descriptor batch copies publish all mapped destination slots in one transaction", "[graphics][descriptors]")
{
    auto sourceA = std::make_shared<DescriptorHeapTracker>(HeapInfo());
    auto sourceB = std::make_shared<DescriptorHeapTracker>(HeapInfo());
    auto destination = std::make_shared<DescriptorHeapTracker>(HeapInfo());
    auto resource = std::make_shared<uint64_t>(0x9ABC);
    const std::array<DescriptorResourceRef, 1> refs{resource};
    REQUIRE(sourceA->Write(1, refs));
    REQUIRE(sourceB->Write(2));

    const std::array<OpenEra::Graphics::DescriptorCopySlot, 2> copies{{
        {.Source = sourceA, .SourceSlot = 1, .Destination = destination, .DestinationSlot = 4},
        {.Source = sourceB, .SourceSlot = 2, .Destination = destination, .DestinationSlot = 5},
    }};
    bool nativeCopyCalled = false;
    REQUIRE(DescriptorHeapTracker::CopyBatchWith(copies, [&] { nativeCopyCalled = true; }));
    CHECK(nativeCopyCalled);

    const auto copied = destination->SnapshotRange(4, 2);
    REQUIRE(copied);
    CHECK(copied->at(0).Valid);
    CHECK(copied->at(0).Generation == 1);
    CHECK(copied->at(0).Resources.size() == 1);
    CHECK(copied->at(1).Valid);
    CHECK(copied->at(1).Generation == 1);
}

TEST_CASE("Descriptor batch copies reject overlap and repeated destinations before native copy",
          "[graphics][descriptors]")
{
    auto heap = std::make_shared<DescriptorHeapTracker>(HeapInfo());
    REQUIRE(heap->Write(1));
    REQUIRE(heap->Write(2));

    const std::array<OpenEra::Graphics::DescriptorCopySlot, 2> overlapping{{
        {.Source = heap, .SourceSlot = 1, .Destination = heap, .DestinationSlot = 2},
        {.Source = heap, .SourceSlot = 2, .Destination = heap, .DestinationSlot = 3},
    }};
    bool nativeCopyCalled = false;
    CHECK_FALSE(DescriptorHeapTracker::CopyBatchWith(overlapping, [&] { nativeCopyCalled = true; }));
    CHECK_FALSE(nativeCopyCalled);

    const std::array<OpenEra::Graphics::DescriptorCopySlot, 2> repeatedDestination{{
        {.Source = heap, .SourceSlot = 1, .Destination = heap, .DestinationSlot = 4},
        {.Source = heap, .SourceSlot = 2, .Destination = heap, .DestinationSlot = 4},
    }};
    CHECK_FALSE(DescriptorHeapTracker::CopyBatchWith(repeatedDestination, [&] { nativeCopyCalled = true; }));
    CHECK_FALSE(nativeCopyCalled);
}
