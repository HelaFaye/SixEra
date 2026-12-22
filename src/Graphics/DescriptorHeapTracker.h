#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <shared_mutex>
#include <span>
#include <utility>
#include <vector>

#include "Graphics/DescriptorDirtySet.h"
#include "Graphics/DescriptorRecordTable.h"

namespace OpenEra::Graphics
{
using DescriptorResourceRef = std::shared_ptr<const void>;
using DescriptorNativeWrite = bool (*)(void*);

struct DescriptorHeapInfo
{
    uint64_t Id = 0;
    uint64_t LifetimeGeneration = 1;
    uint32_t Type = 0;
    uint32_t Flags = 0;
    uint32_t Increment = 0;
    uint32_t LogicalCapacity = 0;
    uint32_t NativeCapacity = 0;
    uint32_t ReservedCapacity = 0;
    uint64_t CpuStart = 0;
    uint64_t GpuStart = 0;

    [[nodiscard]] uint32_t UsableCapacity() const noexcept;
};

struct DescriptorSlotSnapshot
{
    uint32_t Slot = 0;
    uint64_t Generation = 0;
    bool Valid = false;
    std::vector<DescriptorResourceRef> Resources;
};

class DescriptorHeapTracker;

// A move-only set of heap and resource references for one command submission.
// The submission scheduler must retain it until every relevant queue fence completes.
class DescriptorSubmissionLease
{
public:
    DescriptorSubmissionLease() = default;
    DescriptorSubmissionLease(const DescriptorSubmissionLease&) = delete;
    DescriptorSubmissionLease& operator=(const DescriptorSubmissionLease&) = delete;
    DescriptorSubmissionLease(DescriptorSubmissionLease&& other) noexcept;
    DescriptorSubmissionLease& operator=(DescriptorSubmissionLease&& other) noexcept;
    ~DescriptorSubmissionLease() noexcept;

    [[nodiscard]] bool Empty() const noexcept { return m_heaps.empty(); }
    [[nodiscard]] size_t HeapCount() const noexcept { return m_heaps.size(); }
    [[nodiscard]] size_t SlotCount() const noexcept { return m_slots.size(); }
    [[nodiscard]] std::span<const DescriptorSlotSnapshot> Slots() const noexcept { return m_slots; }
    [[nodiscard]] std::span<const std::shared_ptr<DescriptorHeapTracker>> Heaps() const noexcept { return m_heaps; }

    // Revalidates the exact admitted slot generations and live heap pins before native submission.
    [[nodiscard]] bool ValidateForSubmit() const noexcept;

    // CPU-side storage retained by this lease, including nested resource-reference
    // vectors. Referenced resource payloads and shared_ptr control blocks are not included.
    [[nodiscard]] std::optional<size_t> RetainedStorageBytes() const noexcept;

    // Combines leases for a batch. On allocation failure neither input is consumed.
    [[nodiscard]] bool Merge(DescriptorSubmissionLease&& other) noexcept;

private:
    friend class DescriptorHeapTracker;
    struct SlotPin
    {
        std::shared_ptr<DescriptorHeapTracker> Heap;
        uint32_t Slot = 0;
        uint64_t Generation = 0;
    };

    void Reset() noexcept;
    std::vector<std::shared_ptr<DescriptorHeapTracker>> m_heaps;
    std::vector<DescriptorSlotSnapshot> m_slots;
    std::vector<SlotPin> m_pins;
};

class DescriptorHeapTracker;
struct DescriptorCopySlot
{
    std::shared_ptr<DescriptorHeapTracker> Source;
    uint32_t SourceSlot = 0;
    std::shared_ptr<DescriptorHeapTracker> Destination;
    uint32_t DestinationSlot = 0;
};

struct DescriptorHeapRange
{
    std::shared_ptr<DescriptorHeapTracker> Heap;
    uint32_t Start = 0;
    uint32_t Count = 0;
};

class DescriptorHeapTracker : public std::enable_shared_from_this<DescriptorHeapTracker>
{
public:
    explicit DescriptorHeapTracker(DescriptorHeapInfo info, std::shared_ptr<const void> heapOwner = {});

    // The atomics and shared mutex below make the tracker non-copyable and non-movable.

    [[nodiscard]] const DescriptorHeapInfo& Info() const noexcept { return m_info; }
    [[nodiscard]] uint32_t Size() const noexcept { return m_info.UsableCapacity(); }
    [[nodiscard]] std::optional<uint32_t> ResolveGpuHandle(uint64_t handle, uint32_t expectedType,
                                                           uint32_t requiredFlags) const noexcept;
    [[nodiscard]] bool IsClosed() const noexcept { return m_closed; }
    [[nodiscard]] bool IsPoisoned() const noexcept { return m_poisoned; }

    // A successful write publishes a new slot generation and marks the slot dirty.
    // Resource references are opaque lifetime tokens; descriptor bytes are never inspected.
    [[nodiscard]] bool Write(uint32_t slot, std::span<const DescriptorResourceRef> resources = {}) noexcept;
    // Requires a non-null callback/context. The callback returns true only after the native write completes;
    // false or an exception poisons the heap because native/tracker state may no longer be coherent.
    [[nodiscard]] bool WriteWithContext(uint32_t slot, std::span<const DescriptorResourceRef> resources,
                                        DescriptorNativeWrite nativeWrite, void* context) noexcept;

    // Executes the native descriptor operation while holding the heap's exclusive
    // access lock, then publishes the new slot version before readers can snapshot it.
    template <typename NativeWrite>
    [[nodiscard]] bool WriteWith(uint32_t slot, std::span<const DescriptorResourceRef> resources,
                                 NativeWrite&& nativeWrite) noexcept
    {
        try
        {
            const std::function<void()> operation(std::forward<NativeWrite>(nativeWrite));
            return ApplyWrite(slot, true, resources, operation);
        }
        catch (...)
        {
            Poison();
            return false;
        }
    }

    [[nodiscard]] bool Invalidate(uint32_t slot) noexcept;
    [[nodiscard]] bool InvalidateRange(uint32_t start, uint32_t count) noexcept;

    // Copies tracker metadata for one valid, non-overlapping CPU descriptor range.
    // The native D3D12 copy is performed inside the same ordered transaction.
    [[nodiscard]] bool CopyFrom(const DescriptorHeapTracker& source, uint32_t sourceStart, uint32_t destinationStart,
                                uint32_t count) noexcept;

    template <typename NativeCopy>
    [[nodiscard]] bool CopyFromWith(const DescriptorHeapTracker& source, uint32_t sourceStart,
                                    uint32_t destinationStart, uint32_t count, NativeCopy&& nativeCopy) noexcept
    {
        try
        {
            const std::function<void()> operation(std::forward<NativeCopy>(nativeCopy));
            return CopyFromOperation(source, sourceStart, destinationStart, count, operation);
        }
        catch (...)
        {
            Poison();
            return false;
        }
    }

    // Atomically copies an arbitrarily segmented descriptor mapping. All involved
    // heaps are exclusively locked in stable order while the native copy and slot
    // metadata publication run; source/destination overlap is rejected.
    template <typename NativeCopy>
    [[nodiscard]] static bool CopyBatchWith(std::span<const DescriptorCopySlot> slots, NativeCopy&& nativeCopy) noexcept
    {
        try
        {
            const std::function<void()> operation(std::forward<NativeCopy>(nativeCopy));
            return CopyBatchOperation(slots, operation);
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

    // Captures the state of a range. Invalid/unallocated slots are included as invalid
    // snapshots for copy propagation; out-of-range requests fail.
    [[nodiscard]] std::optional<std::vector<DescriptorSlotSnapshot>> SnapshotRange(uint32_t start,
                                                                                   uint32_t count) const noexcept;

    // Prepares a submission lease for explicit slots. Any invalid/unallocated slot
    // fails closed; the lease retains the heap owner and each slot's resource version.
    [[nodiscard]] std::optional<DescriptorSubmissionLease> Acquire(std::span<const uint32_t> slots) noexcept;
    [[nodiscard]] std::optional<DescriptorSubmissionLease> AcquireRange(uint32_t start, uint32_t count) noexcept;
    [[nodiscard]] static std::optional<DescriptorSubmissionLease> AcquireRanges(
        std::span<const DescriptorHeapRange> ranges) noexcept;

    // Drains dirty marks and returns the corresponding current slot versions.
    // Concurrent writes racing the drain remain dirty for this call or the next one.
    [[nodiscard]] std::vector<DescriptorSlotSnapshot> TakeDirty() noexcept;

    // Prevents new writes/snapshots. Existing leases keep the heap owner and old
    // resource versions alive until the scheduler releases them after fence completion.
    void Close() noexcept;

    // Used when metadata cannot be kept coherent with a native descriptor operation.
    // A poisoned heap cannot produce new submission leases.
    void Poison() noexcept;

private:
    friend class DescriptorSubmissionLease;

    struct Slot
    {
        uint64_t Generation = 0;
        size_t ActiveLeases = 0;
        bool Valid = false;
        std::vector<DescriptorResourceRef> Resources;
    };

    [[nodiscard]] std::optional<DescriptorSlotSnapshot> SnapshotOne(uint32_t slot, bool allowInvalid) const noexcept;
    [[nodiscard]] bool ApplyWrite(uint32_t slot, bool valid, std::span<const DescriptorResourceRef> resources,
                                  const std::function<void()>& nativeWrite) noexcept;
    [[nodiscard]] bool CopyFromOperation(const DescriptorHeapTracker& source, uint32_t sourceStart,
                                         uint32_t destinationStart, uint32_t count,
                                         const std::function<void()>& nativeCopy) noexcept;
    [[nodiscard]] static bool CopyBatchOperation(std::span<const DescriptorCopySlot> slots,
                                                 const std::function<void()>& nativeCopy) noexcept;
    [[nodiscard]] bool Publish(uint32_t slot, bool valid, std::vector<DescriptorResourceRef>&& resources) noexcept;

    DescriptorHeapInfo m_info;
    std::shared_ptr<const void> m_heapOwner;
    mutable std::shared_mutex m_access;
    DescriptorDirtySet m_dirty;
    mutable DescriptorRecordTable m_records;
    std::vector<Slot> m_slots;
    std::atomic<bool> m_closed{false};
    std::atomic<bool> m_poisoned{false};
};
} // namespace OpenEra::Graphics
