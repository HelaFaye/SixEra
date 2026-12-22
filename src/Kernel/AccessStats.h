#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace OpenEra::Kernel
{
enum class AccessPrecision : uint8_t
{
    Exact,
    SourceSpan,
    AddressOnly,
};

struct AccessRangeSummary
{
    std::string Source;
    uint64_t Offset = 0;
    uint64_t ExtentBytes = 0;
    AccessPrecision Precision = AccessPrecision::Exact;
    uint64_t FileRequests = 0;
    uint64_t MemoryRequests = 0;
    uint64_t FileBytes = 0;
    uint64_t MemoryBytes = 0;
    uint64_t DurationNs = 0;
};

struct AccessStatsSnapshot
{
    uint64_t FileRequests = 0;
    uint64_t FileBytes = 0;
    uint64_t MemoryRequests = 0;
    uint64_t MemoryBytes = 0;
    uint64_t UnattributedMemoryRequests = 0;
    uint64_t DroppedEvents = 0;
    std::vector<AccessRangeSummary> Ranges;
};

// Run-scoped statistics for DirectStorage file reads and explicit memory-source reads.
// 64 KiB bins are a prioritization granularity, not a claim that every CPU/GPU load is observed.
class AccessStats
{
public:
    // A scope is thread-affine and must be destroyed on the thread that acquired it.
    class OperationScope
    {
    public:
        OperationScope() noexcept = default;
        ~OperationScope();

        OperationScope(const OperationScope&) = delete;
        OperationScope& operator=(const OperationScope&) = delete;
        OperationScope(OperationScope&&) = delete;
        OperationScope& operator=(OperationScope&&) = delete;

        [[nodiscard]] explicit operator bool() const noexcept { return m_owner != nullptr; }

    private:
        friend class AccessStats;
        explicit OperationScope(AccessStats* owner, std::thread::id thread, uint64_t generation) noexcept
            : m_owner(owner)
            , m_thread(thread)
            , m_generation(generation)
        {
        }

        AccessStats* m_owner = nullptr;
        std::thread::id m_thread{};
        uint64_t m_generation = 0;
    };

    explicit AccessStats(bool enabled = true) noexcept
        : m_enabled(false)
    {
        if (enabled)
        {
            SetEnabled(true);
        }
    }

    [[nodiscard]] static AccessStats& Instance() noexcept;
    void Reset() noexcept;
    void SetEnabled(bool enabled) noexcept;
    [[nodiscard]] bool IsEnabled() const noexcept;
    [[nodiscard]] OperationScope BeginOperation() noexcept;

    void RecordFileRead(std::string_view source, uint64_t offset, uint64_t bytes, uint64_t durationNs,
                        const OperationScope* operation = nullptr) noexcept;
    void RegisterFileBackedMemory(const void* base, uint64_t size, std::string_view source, uint64_t sourceOffset,
                                  uint64_t sourceBytes, bool exact, const OperationScope* operation = nullptr) noexcept;
    void RecordMemoryRead(const void* address, uint64_t bytes, uint64_t durationNs,
                          const OperationScope* operation = nullptr) noexcept;
    void CopyMemoryOrigin(const void* source, const void* destination, uint64_t sourceBytes, uint64_t destinationBytes,
                          bool exact, const OperationScope* operation = nullptr) noexcept;
    // size == 0 removes the region whose base is exactly address.
    void InvalidateMemory(const void* address, uint64_t size) noexcept;

    [[nodiscard]] AccessStatsSnapshot Snapshot() const;
    [[nodiscard]] std::string FormatReport() const;
    [[nodiscard]] std::string FormatJsonReport() const;

private:
    struct Key
    {
        std::string Source;
        uint64_t Offset = 0;
        AccessPrecision Precision = AccessPrecision::Exact;

        [[nodiscard]] bool operator<(const Key& other) const noexcept;
    };

    struct Bucket
    {
        uint64_t ExtentBytes = 0;
        uint64_t FileRequests = 0;
        uint64_t MemoryRequests = 0;
        uint64_t FileBytes = 0;
        uint64_t MemoryBytes = 0;
        uint64_t DurationNs = 0;
    };

    struct Origin
    {
        uintptr_t Base = 0;
        uint64_t Size = 0;
        std::string Source;
        uint64_t SourceOffset = 0;
        uint64_t SourceBytes = 0;
        bool Exact = false;
    };

    struct Storage
    {
        std::map<Key, Bucket> Ranges;
        std::map<uintptr_t, Origin> Origins;
    };

    void AddRangeLocked(std::string_view source, uint64_t offset, uint64_t spanBytes, uint64_t observedBytes,
                        uint64_t durationNs, bool memory, AccessPrecision precision);

    void RegisterMemoryLocked(uintptr_t base, uint64_t size, std::string_view source, uint64_t sourceOffset,
                              uint64_t sourceBytes, bool exact);
    void InvalidateMemoryLocked(uintptr_t base, uint64_t size) noexcept;
    [[nodiscard]] bool CanRecord(const OperationScope* operation) const noexcept;
    void EndOperation(std::thread::id thread) noexcept;

    std::atomic<bool> m_enabled;
    std::atomic<bool> m_frozen{true};
    mutable std::mutex m_mutex;
    std::condition_variable m_idle;
    uint64_t m_activeOperations = 0;
    std::unique_ptr<std::map<std::thread::id, uint64_t>> m_activeByThread;
    std::atomic<uint64_t> m_generation{0};
    std::unique_ptr<Storage> m_storage;
    uint64_t m_fileRequests = 0;
    uint64_t m_fileBytes = 0;
    uint64_t m_memoryRequests = 0;
    uint64_t m_memoryBytes = 0;
    uint64_t m_unattributedMemoryRequests = 0;
    std::atomic<uint64_t> m_droppedEvents{0};
};
} // namespace OpenEra::Kernel
