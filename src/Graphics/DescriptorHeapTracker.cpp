#include "Graphics/DescriptorHeapTracker.h"

#include <algorithm>
#include <iterator>
#include <limits>
#include <mutex>
#include <type_traits>
#include <utility>

namespace OpenEra::Graphics
{
namespace
{
bool AddStorageBytes(size_t& total, size_t count, size_t elementBytes) noexcept
{
    if (elementBytes != 0 && count > (std::numeric_limits<size_t>::max() - total) / elementBytes)
    {
        return false;
    }
    total += count * elementBytes;
    return true;
}

uint64_t NextDescriptorHeapId() noexcept
{
    static std::atomic<uint64_t> next{1};
    uint64_t value = next.load(std::memory_order_relaxed);
    while (value != 0 && value != std::numeric_limits<uint64_t>::max())
    {
        if (next.compare_exchange_weak(value, value + 1, std::memory_order_relaxed))
        {
            return value;
        }
    }
    return 0; // Exhausted: callers fail closed rather than reusing an identity.
}
} // namespace

uint32_t DescriptorHeapInfo::UsableCapacity() const noexcept
{
    const uint32_t backed = NativeCapacity > ReservedCapacity ? NativeCapacity - ReservedCapacity : 0;
    return std::min(LogicalCapacity, backed);
}

DescriptorSubmissionLease::DescriptorSubmissionLease(DescriptorSubmissionLease&& other) noexcept
    : m_heaps(std::move(other.m_heaps))
    , m_slots(std::move(other.m_slots))
    , m_pins(std::move(other.m_pins))
{
}

DescriptorSubmissionLease& DescriptorSubmissionLease::operator=(DescriptorSubmissionLease&& other) noexcept
{
    if (this != &other)
    {
        Reset();
        m_heaps = std::move(other.m_heaps);
        m_slots = std::move(other.m_slots);
        m_pins = std::move(other.m_pins);
    }
    return *this;
}

DescriptorSubmissionLease::~DescriptorSubmissionLease() noexcept
{
    Reset();
}

std::optional<size_t> DescriptorSubmissionLease::RetainedStorageBytes() const noexcept
{
    size_t total = sizeof(*this);
    if (!AddStorageBytes(total, m_heaps.capacity(), sizeof(std::shared_ptr<DescriptorHeapTracker>)) ||
        !AddStorageBytes(total, m_slots.capacity(), sizeof(DescriptorSlotSnapshot)) ||
        !AddStorageBytes(total, m_pins.capacity(), sizeof(SlotPin)))
    {
        return std::nullopt;
    }

    for (const DescriptorSlotSnapshot& slot : m_slots)
    {
        if (!AddStorageBytes(total, slot.Resources.capacity(), sizeof(DescriptorResourceRef)))
        {
            return std::nullopt;
        }
    }
    return total;
}

void DescriptorSubmissionLease::Reset() noexcept
{
    auto pin = m_pins.begin();
    while (pin != m_pins.end())
    {
        const std::shared_ptr<DescriptorHeapTracker> heap = pin->Heap;
        if (heap == nullptr)
        {
            ++pin;
            continue;
        }

        try
        {
            const std::unique_lock access(heap->m_access);
            while (pin != m_pins.end() && pin->Heap.get() == heap.get())
            {
                const uint32_t slot = pin->Slot;
                if (slot >= heap->m_slots.size())
                {
                    heap->Poison();
                }
                else
                {
                    auto& record = heap->m_slots.at(slot);
                    if (record.ActiveLeases == 0)
                    {
                        heap->Poison();
                    }
                    else
                    {
                        --record.ActiveLeases;
                    }
                }
                ++pin;
            }
        }
        catch (...)
        {
            // A failed release lock must never make a possibly in-flight descriptor writable.
            heap->Poison();
            while (pin != m_pins.end() && pin->Heap.get() == heap.get())
            {
                ++pin;
            }
        }
    }

    m_pins.clear();
    m_slots.clear();
    m_heaps.clear();
}

bool DescriptorSubmissionLease::ValidateForSubmit() const noexcept
{
    if (m_heaps.empty())
    {
        return m_slots.empty() && m_pins.empty();
    }

    try
    {
        std::vector<std::shared_lock<std::shared_mutex>> locks;
        locks.reserve(m_heaps.size());
        for (const auto& heap : m_heaps)
        {
            if (heap == nullptr)
            {
                return false;
            }
            locks.emplace_back(heap->m_access, std::defer_lock);
        }
        for (auto& lock : locks)
        {
            lock.lock();
        }

        for (const auto& heap : m_heaps)
        {
            if (heap->IsClosed() || heap->IsPoisoned())
            {
                return false;
            }
        }

        auto pin = m_pins.begin();
        while (pin != m_pins.end())
        {
            const auto& heap = pin->Heap;
            if (heap == nullptr || pin->Generation == 0)
            {
                return false;
            }

            const uint32_t slot = pin->Slot;
            if (slot >= heap->m_slots.size())
            {
                return false;
            }
            const auto& record = heap->m_slots.at(slot);
            size_t requiredPins = 0;
            while (pin != m_pins.end() && pin->Heap.get() == heap.get() && pin->Slot == slot)
            {
                if (pin->Generation != record.Generation)
                {
                    return false;
                }
                ++requiredPins;
                ++pin;
            }
            if (!record.Valid || record.ActiveLeases < requiredPins)
            {
                return false;
            }
        }
        return true;
    }
    catch (...)
    {
        return false;
    }
}

bool DescriptorSubmissionLease::Merge(DescriptorSubmissionLease&& other) noexcept
{
    if (this == &other)
    {
        return false;
    }

    std::vector<std::shared_ptr<DescriptorHeapTracker>> combinedHeaps;
    std::vector<DescriptorSlotSnapshot> combinedSlots;
    std::vector<SlotPin> combinedPins;
    try
    {
        combinedHeaps = m_heaps;
        combinedSlots = m_slots;
        combinedPins = m_pins;
        if (other.m_heaps.size() > combinedHeaps.max_size() - combinedHeaps.size() ||
            other.m_slots.size() > combinedSlots.max_size() - combinedSlots.size() ||
            other.m_pins.size() > combinedPins.max_size() - combinedPins.size())
        {
            return false;
        }

        combinedHeaps.reserve(combinedHeaps.size() + other.m_heaps.size());
        combinedSlots.reserve(combinedSlots.size() + other.m_slots.size());
        combinedPins.reserve(combinedPins.size() + other.m_pins.size());
        combinedHeaps.insert(combinedHeaps.end(), other.m_heaps.begin(), other.m_heaps.end());
        combinedSlots.insert(combinedSlots.end(), other.m_slots.begin(), other.m_slots.end());
        combinedPins.insert(combinedPins.end(), other.m_pins.begin(), other.m_pins.end());

        const auto lessHeap = [](const auto& left, const auto& right) noexcept { return left.owner_before(right); };
        const auto sameHeap = [](const auto& left, const auto& right) noexcept { return left.get() == right.get(); };
        std::ranges::sort(combinedHeaps, lessHeap);
        const auto uniqueHeaps = std::ranges::unique(combinedHeaps, sameHeap);
        combinedHeaps.erase(uniqueHeaps.begin(), uniqueHeaps.end());

        const auto lessPin = [](const SlotPin& left, const SlotPin& right) noexcept
        {
            if (left.Heap.owner_before(right.Heap))
            {
                return true;
            }
            if (right.Heap.owner_before(left.Heap))
            {
                return false;
            }
            return left.Slot < right.Slot;
        };
        std::ranges::sort(combinedPins, lessPin);
    }
    catch (...)
    {
        return false;
    }

    DescriptorSubmissionLease source(std::move(other));
    m_heaps.swap(combinedHeaps);
    m_slots.swap(combinedSlots);
    m_pins.swap(combinedPins);
    source.m_pins.clear();
    source.m_slots.clear();
    source.m_heaps.clear();
    return true;
}

DescriptorHeapTracker::DescriptorHeapTracker(DescriptorHeapInfo info, std::shared_ptr<const void> heapOwner)
    : m_info(info)
    , m_heapOwner(std::move(heapOwner))
    , m_dirty(m_info.UsableCapacity())
    , m_records(m_info.UsableCapacity())
    , m_slots(m_info.UsableCapacity())
{
    if (m_info.Id == 0)
    {
        m_info.Id = NextDescriptorHeapId();
    }
    if (m_info.LifetimeGeneration == 0)
    {
        m_info.LifetimeGeneration = 1;
    }
    if (m_info.Id == 0 || m_info.Increment == 0 || m_info.UsableCapacity() > m_slots.max_size())
    {
        m_closed.store(true, std::memory_order_relaxed);
        m_poisoned.store(true, std::memory_order_relaxed);
    }
}

std::optional<uint32_t> DescriptorHeapTracker::ResolveGpuHandle(uint64_t handle, uint32_t expectedType,
                                                                uint32_t requiredFlags) const noexcept
{
    if (m_poisoned.load(std::memory_order_acquire) || m_info.Type != expectedType ||
        (m_info.Flags & requiredFlags) != requiredFlags || m_info.GpuStart == 0 || m_info.Increment == 0 ||
        handle < m_info.GpuStart)
    {
        return std::nullopt;
    }

    const uint64_t offset = handle - m_info.GpuStart;
    if (offset % m_info.Increment != 0)
    {
        return std::nullopt;
    }

    const uint64_t slot = offset / m_info.Increment;
    if (slot >= Size() || slot > UINT32_MAX)
    {
        return std::nullopt;
    }
    return static_cast<uint32_t>(slot);
}

bool DescriptorHeapTracker::Write(uint32_t slot, std::span<const DescriptorResourceRef> resources) noexcept
{
    return WriteWith(slot, resources, [] {});
}

bool DescriptorHeapTracker::WriteWithContext(uint32_t slot, std::span<const DescriptorResourceRef> resources,
                                             DescriptorNativeWrite nativeWrite, void* context) noexcept
{
    if (slot >= Size() || nativeWrite == nullptr || context == nullptr)
    {
        return false;
    }
    if (m_closed.load(std::memory_order_acquire) || m_poisoned.load(std::memory_order_acquire))
    {
        return false;
    }

    try
    {
        std::vector<DescriptorResourceRef> prepared(resources.begin(), resources.end());
        const std::unique_lock access(m_access);
        if (m_closed.load(std::memory_order_acquire) || m_poisoned.load(std::memory_order_acquire) ||
            m_slots.at(slot).ActiveLeases != 0)
        {
            return false;
        }
        if (!nativeWrite(context))
        {
            Poison();
            return false;
        }
        return Publish(slot, true, std::move(prepared));
    }
    catch (...)
    {
        Poison();
        return false;
    }
}

bool DescriptorHeapTracker::Invalidate(uint32_t slot) noexcept
{
    return InvalidateRange(slot, 1);
}

bool DescriptorHeapTracker::InvalidateRange(uint32_t start, uint32_t count) noexcept
{
    if (start > Size() || count > Size() - start || m_closed.load(std::memory_order_acquire) ||
        m_poisoned.load(std::memory_order_acquire))
    {
        return false;
    }
    if (count == 0)
    {
        return true;
    }

    try
    {
        const std::unique_lock access(m_access);
        if (m_closed.load(std::memory_order_acquire) || m_poisoned.load(std::memory_order_acquire))
        {
            return false;
        }

        for (uint32_t offset = 0; offset < count; ++offset)
        {
            if (m_slots.at(static_cast<size_t>(start) + offset).ActiveLeases != 0)
            {
                // A CPU write-watch notification means the title changed the backing memory
                // while a submitted batch still pins the old slot version. The heap can no
                // longer be trusted, so preserve the lease but reject all future submissions.
                Poison();
                return false;
            }
        }

        for (uint32_t offset = 0; offset < count; ++offset)
        {
            std::vector<DescriptorResourceRef> noResources;
            if (!Publish(start + offset, false, std::move(noResources)))
            {
                Poison();
                return false;
            }
        }
        return true;
    }
    catch (...)
    {
        Poison();
        return false;
    }
}

bool DescriptorHeapTracker::ApplyWrite(uint32_t slot, bool valid, std::span<const DescriptorResourceRef> resources,
                                       const std::function<void()>& nativeWrite) noexcept
{
    if (slot >= Size() || m_closed.load(std::memory_order_acquire) || m_poisoned.load(std::memory_order_acquire))
    {
        return false;
    }

    try
    {
        std::vector<DescriptorResourceRef> prepared(resources.begin(), resources.end());
        const std::unique_lock access(m_access);
        if (m_closed.load(std::memory_order_acquire) || m_poisoned.load(std::memory_order_acquire) ||
            m_slots.at(slot).ActiveLeases != 0)
        {
            return false;
        }

        nativeWrite();
        return Publish(slot, valid, std::move(prepared));
    }
    catch (...)
    {
        Poison();
        return false;
    }
}
bool DescriptorHeapTracker::Publish(uint32_t slot, bool valid, std::vector<DescriptorResourceRef>&& resources) noexcept
{
    try
    {
        auto guard = m_records.Lock(slot);
        if (!guard)
        {
            return false;
        }

        Slot& record = m_slots.at(slot);
        if (record.ActiveLeases != 0)
        {
            return false;
        }
        const uint64_t current = guard->Get();
        if (record.Generation != current || current == std::numeric_limits<uint64_t>::max())
        {
            Poison();
            return false;
        }

        const uint64_t next = current + 1;
        record.Resources = std::move(resources);
        record.Valid = valid;
        record.Generation = next;
        guard->Set(next);

        // The record is published under its slot guard before the dirty bit is set.
        // A drain racing this mark either sees the completed record now or the mark next time.
        if (!m_dirty.Mark(slot))
        {
            Poison();
            return false;
        }
        return true;
    }
    catch (...)
    {
        Poison();
        return false;
    }
}
std::optional<DescriptorSlotSnapshot> DescriptorHeapTracker::SnapshotOne(uint32_t slot,
                                                                         bool allowInvalid) const noexcept
{
    if (slot >= Size() || m_poisoned.load(std::memory_order_acquire))
    {
        return std::nullopt;
    }

    try
    {
        auto guard = m_records.Lock(slot);
        if (!guard)
        {
            return std::nullopt;
        }

        const Slot& record = m_slots.at(slot);
        const uint64_t generation = guard->Get();
        if (record.Generation != generation || (!allowInvalid && !record.Valid))
        {
            return std::nullopt;
        }

        return DescriptorSlotSnapshot{
            .Slot = slot, .Generation = generation, .Valid = record.Valid, .Resources = record.Resources};
    }
    catch (...)
    {
        return std::nullopt;
    }
}
std::optional<std::vector<DescriptorSlotSnapshot>> DescriptorHeapTracker::SnapshotRange(uint32_t start,
                                                                                        uint32_t count) const noexcept
{
    const std::shared_lock access(m_access);
    if (m_closed.load(std::memory_order_acquire) || m_poisoned.load(std::memory_order_acquire) || start > Size() ||
        count > Size() - start)
    {
        return std::nullopt;
    }

    std::vector<DescriptorSlotSnapshot> snapshots;
    try
    {
        snapshots.reserve(count);
        for (uint32_t offset = 0; offset < count; ++offset)
        {
            auto snapshot = SnapshotOne(start + offset, true);
            if (!snapshot)
            {
                return std::nullopt;
            }
            snapshots.push_back(std::move(*snapshot));
        }
    }
    catch (...)
    {
        return std::nullopt;
    }
    return snapshots;
}

bool DescriptorHeapTracker::CopyFrom(const DescriptorHeapTracker& source, uint32_t sourceStart,
                                     uint32_t destinationStart, uint32_t count) noexcept
{
    return CopyFromWith(source, sourceStart, destinationStart, count, [] {});
}

bool DescriptorHeapTracker::CopyFromOperation(const DescriptorHeapTracker& source, uint32_t sourceStart,
                                              uint32_t destinationStart, uint32_t count,
                                              const std::function<void()>& nativeCopy) noexcept
{
    try
    {
        std::unique_lock destinationAccess(m_access, std::defer_lock);
        std::shared_lock sourceAccess(source.m_access, std::defer_lock);
        if (this == &source)
        {
            destinationAccess.lock();
        }
        else
        {
            std::lock(destinationAccess, sourceAccess);
        }

        if (m_closed.load(std::memory_order_acquire) || m_poisoned.load(std::memory_order_acquire) ||
            source.m_closed.load(std::memory_order_acquire) || source.m_poisoned.load(std::memory_order_acquire) ||
            m_info.Type != source.m_info.Type || sourceStart > source.Size() || count > source.Size() - sourceStart ||
            destinationStart > Size() || count > Size() - destinationStart)
        {
            return false;
        }

        if (this == &source && count != 0)
        {
            const uint64_t sourceEnd = static_cast<uint64_t>(sourceStart) + count;
            const uint64_t destinationEnd = static_cast<uint64_t>(destinationStart) + count;
            if (sourceStart < destinationEnd && destinationStart < sourceEnd)
            {
                return false;
            }
        }

        for (uint32_t offset = 0; offset < count; ++offset)
        {
            if (m_slots.at(static_cast<size_t>(destinationStart) + offset).ActiveLeases != 0)
            {
                return false;
            }
        }

        std::vector<DescriptorSlotSnapshot> snapshots;
        std::vector<std::vector<DescriptorResourceRef>> prepared;
        snapshots.reserve(count);
        prepared.reserve(count);
        for (uint32_t offset = 0; offset < count; ++offset)
        {
            auto snapshot = source.SnapshotOne(sourceStart + offset, true);
            if (!snapshot)
            {
                return false;
            }
            prepared.push_back(snapshot->Resources);
            snapshots.push_back(std::move(*snapshot));
        }

        nativeCopy();

        for (uint32_t offset = 0; offset < count; ++offset)
        {
            if (!Publish(destinationStart + offset, snapshots.at(offset).Valid, std::move(prepared.at(offset))))
            {
                Poison();
                return false;
            }
        }
        return true;
    }
    catch (...)
    {
        Poison();
        return false;
    }
}

bool DescriptorHeapTracker::CopyBatchOperation(std::span<const DescriptorCopySlot> slots,
                                               const std::function<void()>& nativeCopy) noexcept
{
    struct HeapSlotKey
    {
        const DescriptorHeapTracker* Heap = nullptr;
        uint32_t Slot = 0;
    };
    const auto lessKey = [](const HeapSlotKey& left, const HeapSlotKey& right) noexcept
    {
        if (left.Heap != right.Heap)
        {
            return std::less<const DescriptorHeapTracker*>{}(left.Heap, right.Heap);
        }
        return left.Slot < right.Slot;
    };
    const auto equalKey = [](const HeapSlotKey& left, const HeapSlotKey& right) noexcept
    { return left.Heap == right.Heap && left.Slot == right.Slot; };

    std::vector<HeapSlotKey> sourceKeys;
    std::vector<HeapSlotKey> destinationKeys;
    std::vector<std::shared_ptr<DescriptorHeapTracker>> heaps;
    std::vector<DescriptorSlotSnapshot> snapshots;
    try
    {
        sourceKeys.reserve(slots.size());
        destinationKeys.reserve(slots.size());
        if (slots.size() > heaps.max_size() / 2)
        {
            return false;
        }
        heaps.reserve(slots.size() * 2);
        snapshots.reserve(slots.size());

        for (const DescriptorCopySlot& slot : slots)
        {
            if (slot.Source == nullptr || slot.Destination == nullptr || slot.SourceSlot >= slot.Source->Size() ||
                slot.DestinationSlot >= slot.Destination->Size() ||
                slot.Source->m_info.Type != slot.Destination->m_info.Type)
            {
                return false;
            }
            sourceKeys.push_back({.Heap = slot.Source.get(), .Slot = slot.SourceSlot});
            destinationKeys.push_back({.Heap = slot.Destination.get(), .Slot = slot.DestinationSlot});
            heaps.push_back(slot.Source);
            heaps.push_back(slot.Destination);
        }

        std::ranges::sort(sourceKeys, lessKey);
        std::ranges::sort(destinationKeys, lessKey);
        for (std::size_t index = 1; index < destinationKeys.size(); ++index)
        {
            if (equalKey(destinationKeys.at(index - 1), destinationKeys.at(index)))
            {
                return false;
            }
        }
        std::size_t sourceIndex = 0;
        std::size_t destinationIndex = 0;
        while (sourceIndex < sourceKeys.size() && destinationIndex < destinationKeys.size())
        {
            if (equalKey(sourceKeys.at(sourceIndex), destinationKeys.at(destinationIndex)))
            {
                return false;
            }
            if (lessKey(sourceKeys.at(sourceIndex), destinationKeys.at(destinationIndex)))
            {
                ++sourceIndex;
            }
            else
            {
                ++destinationIndex;
            }
        }

        const auto lessHeap = [](const auto& left, const auto& right) noexcept { return left.owner_before(right); };
        const auto sameHeap = [](const auto& left, const auto& right) noexcept { return left.get() == right.get(); };
        std::ranges::sort(heaps, lessHeap);
        const auto uniqueHeaps = std::ranges::unique(heaps, sameHeap);
        heaps.erase(uniqueHeaps.begin(), uniqueHeaps.end());

        std::vector<std::unique_lock<std::shared_mutex>> accessLocks;
        accessLocks.reserve(heaps.size());
        for (const auto& heap : heaps)
        {
            accessLocks.emplace_back(heap->m_access);
        }

        for (const DescriptorCopySlot& slot : slots)
        {
            if (slot.Source->m_closed.load(std::memory_order_acquire) ||
                slot.Source->m_poisoned.load(std::memory_order_acquire) ||
                slot.Destination->m_closed.load(std::memory_order_acquire) ||
                slot.Destination->m_poisoned.load(std::memory_order_acquire) ||
                slot.Destination->m_slots.at(slot.DestinationSlot).ActiveLeases != 0)
            {
                return false;
            }
            auto snapshot = slot.Source->SnapshotOne(slot.SourceSlot, true);
            if (!snapshot)
            {
                return false;
            }
            snapshots.push_back(std::move(*snapshot));
        }

        std::vector<std::vector<DescriptorResourceRef>> prepared;
        prepared.reserve(snapshots.size());
        for (const DescriptorSlotSnapshot& snapshot : snapshots)
        {
            prepared.push_back(snapshot.Resources);
        }

        nativeCopy();

        auto slotEntry = slots.begin();
        auto snapshotEntry = snapshots.begin();
        auto preparedEntry = prepared.begin();
        for (; slotEntry != slots.end(); ++slotEntry, ++snapshotEntry, ++preparedEntry)
        {
            const DescriptorCopySlot& slot = *slotEntry;
            const DescriptorSlotSnapshot& snapshot = *snapshotEntry;
            if (!slot.Destination->Publish(slot.DestinationSlot, snapshot.Valid, std::move(*preparedEntry)))
            {
                for (const DescriptorCopySlot& affected : slots)
                {
                    affected.Destination->Poison();
                }
                return false;
            }
        }
        return true;
    }
    catch (...)
    {
        for (const DescriptorCopySlot& slot : slots)
        {
            if (slot.Destination != nullptr)
            {
                slot.Destination->Poison();
            }
        }
        return false;
    }
}

std::optional<DescriptorSubmissionLease> DescriptorHeapTracker::Acquire(std::span<const uint32_t> slots) noexcept
{
    try
    {
        const auto self = shared_from_this();
        std::vector<DescriptorHeapRange> ranges;
        ranges.reserve(slots.size());
        for (const uint32_t slot : slots)
        {
            ranges.push_back(DescriptorHeapRange{.Heap = self, .Start = slot, .Count = 1});
        }
        return AcquireRanges(ranges);
    }
    catch (...)
    {
        return std::nullopt;
    }
}

std::optional<DescriptorSubmissionLease> DescriptorHeapTracker::AcquireRange(uint32_t start, uint32_t count) noexcept
{
    try
    {
        const DescriptorHeapRange range{.Heap = shared_from_this(), .Start = start, .Count = count};
        return AcquireRanges(std::span<const DescriptorHeapRange>(&range, 1));
    }
    catch (...)
    {
        return std::nullopt;
    }
}

std::optional<DescriptorSubmissionLease> DescriptorHeapTracker::AcquireRanges(
    std::span<const DescriptorHeapRange> ranges) noexcept
{
    try
    {
        std::vector<std::shared_ptr<DescriptorHeapTracker>> heaps;
        heaps.reserve(ranges.size());
        size_t totalSlots = 0;
        for (const DescriptorHeapRange& range : ranges)
        {
            if (range.Heap == nullptr || range.Count == 0 || range.Start > range.Heap->Size() ||
                range.Count > range.Heap->Size() - range.Start ||
                range.Count > std::numeric_limits<size_t>::max() - totalSlots)
            {
                return std::nullopt;
            }
            totalSlots += range.Count;
            heaps.push_back(range.Heap);
        }

        const auto lessHeap = [](const auto& left, const auto& right) noexcept { return left.owner_before(right); };
        const auto sameHeap = [](const auto& left, const auto& right) noexcept { return left.get() == right.get(); };
        std::ranges::sort(heaps, lessHeap);
        const auto uniqueHeaps = std::ranges::unique(heaps, sameHeap);
        heaps.erase(uniqueHeaps.begin(), uniqueHeaps.end());

        std::vector<std::unique_lock<std::shared_mutex>> locks;
        locks.reserve(heaps.size());
        for (const auto& heap : heaps)
        {
            if (heap->IsClosed() || heap->IsPoisoned())
            {
                return std::nullopt;
            }
            locks.emplace_back(heap->m_access, std::defer_lock);
        }
        for (auto& lock : locks)
        {
            lock.lock();
        }
        for (const auto& heap : heaps)
        {
            if (heap->IsClosed() || heap->IsPoisoned())
            {
                return std::nullopt;
            }
        }

        DescriptorSubmissionLease lease;
        std::vector<DescriptorSubmissionLease::SlotPin> pins;
        lease.m_heaps.reserve(heaps.size());
        lease.m_heaps.insert(lease.m_heaps.end(), heaps.begin(), heaps.end());
        lease.m_slots.reserve(totalSlots);
        pins.reserve(totalSlots);
        for (const DescriptorHeapRange& range : ranges)
        {
            for (uint32_t offset = 0; offset < range.Count; ++offset)
            {
                const uint32_t slot = range.Start + offset;
                auto snapshot = range.Heap->SnapshotOne(slot, false);
                if (!snapshot)
                {
                    return std::nullopt;
                }
                const uint64_t generation = snapshot->Generation;
                lease.m_slots.push_back(std::move(*snapshot));
                DescriptorSubmissionLease::SlotPin pin{};
                pin.Heap = range.Heap;
                pin.Slot = slot;
                pin.Generation = generation;
                pins.push_back(std::move(pin));
            }
        }

        const auto lessPin = [](const auto& left, const auto& right) noexcept
        {
            return left.Heap.owner_before(right.Heap) ||
                   (!right.Heap.owner_before(left.Heap) && left.Slot < right.Slot);
        };
        const auto samePin = [](const auto& a, const auto& b) noexcept { return a.Heap == b.Heap && a.Slot == b.Slot; };
        std::ranges::sort(pins, lessPin);
        const auto uniquePins = std::ranges::unique(pins, samePin);
        pins.erase(uniquePins.begin(), uniquePins.end());

        for (const DescriptorSubmissionLease::SlotPin& pin : pins)
        {
            if (pin.Heap->m_slots.at(pin.Slot).ActiveLeases == std::numeric_limits<size_t>::max())
            {
                return std::nullopt;
            }
        }
        for (const DescriptorSubmissionLease::SlotPin& pin : pins)
        {
            ++pin.Heap->m_slots.at(pin.Slot).ActiveLeases;
        }
        lease.m_pins = std::move(pins);
        return lease;
    }
    catch (...)
    {
        return std::nullopt;
    }
}

std::vector<DescriptorSlotSnapshot> DescriptorHeapTracker::TakeDirty() noexcept
{
    const std::shared_lock access(m_access);
    std::vector<DescriptorSlotSnapshot> snapshots;
    if (m_poisoned.load(std::memory_order_acquire))
    {
        return snapshots;
    }

    try
    {
        const auto dirty = m_dirty.Take();
        snapshots.reserve(dirty.size());
        for (const uint32_t slot : dirty)
        {
            auto snapshot = SnapshotOne(slot, true);
            if (!snapshot)
            {
                Poison();
                snapshots.clear();
                return snapshots;
            }
            snapshots.push_back(std::move(*snapshot));
        }
    }
    catch (...)
    {
        Poison();
        snapshots.clear();
    }
    return snapshots;
}

void DescriptorHeapTracker::Close() noexcept
{
    try
    {
        const std::unique_lock access(m_access);
        m_closed.store(true, std::memory_order_release);
    }
    catch (...)
    {
        m_closed.store(true, std::memory_order_release);
    }
}

void DescriptorHeapTracker::Poison() noexcept
{
    m_poisoned.store(true, std::memory_order_release);
}
} // namespace OpenEra::Graphics
