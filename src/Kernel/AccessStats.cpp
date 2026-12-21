#include "AccessStats.h"

#include <algorithm>
#include <bit>
#include <format>
#include <iterator>
#include <limits>
#include <span>
#include <tuple>
#include <utility>

namespace OpenEra::Kernel
{
namespace
{
constexpr uint64_t kRangeBytes = 0x1'0000;
constexpr std::string_view kUnknownSource = "<unknown-file>";
constexpr std::string_view kMemorySource = "<memory-address>";

bool RangeLess(const AccessRangeSummary& left, const AccessRangeSummary& right) noexcept
{
    const uint64_t leftCount = left.FileRequests + left.MemoryRequests;
    const uint64_t rightCount = right.FileRequests + right.MemoryRequests;
    return leftCount > rightCount;
}

std::string_view PrecisionName(AccessPrecision precision) noexcept
{
    switch (precision)
    {
    case AccessPrecision::Exact:
        return "exact";
    case AccessPrecision::SourceSpan:
        return "source-span";
    case AccessPrecision::AddressOnly:
        return "address-only";
    }
    return "unknown";
}

uint64_t EndOf(uint64_t start, uint64_t size) noexcept
{
    if (size > std::numeric_limits<uint64_t>::max() - start)
    {
        return std::numeric_limits<uint64_t>::max();
    }
    return start + size;
}
} // namespace

bool AccessStats::Key::operator<(const Key& other) const noexcept
{
    return std::tie(Source, Offset, Precision) < std::tie(other.Source, other.Offset, other.Precision);
}

AccessStats& AccessStats::Instance() noexcept
{
    static AccessStats stats(false);
    return stats;
}

void AccessStats::Reset() noexcept
{
    try
    {
        const std::scoped_lock lock(m_mutex);
        if (m_storage)
        {
            m_storage->Ranges.clear();
            m_storage->Origins.clear();
        }
        m_fileRequests = 0;
        m_fileBytes = 0;
        m_memoryRequests = 0;
        m_memoryBytes = 0;
        m_unattributedMemoryRequests = 0;
    }
    catch (...)
    {
    }
}

void AccessStats::SetEnabled(bool enabled) noexcept
{
    try
    {
        const std::scoped_lock lock(m_mutex);
        if (enabled)
        {
            if (!m_storage)
            {
                m_storage.emplace();
            }
            m_enabled.store(true, std::memory_order_relaxed);
            return;
        }
        m_enabled.store(false, std::memory_order_relaxed);
        m_storage.reset();
    }
    catch (...)
    {
        m_enabled.store(false, std::memory_order_relaxed);
    }
}

bool AccessStats::IsEnabled() const noexcept
{
    return m_enabled.load(std::memory_order_relaxed);
}

void AccessStats::AddRangeLocked(std::string_view source, uint64_t offset, uint64_t spanBytes, uint64_t observedBytes,
                                 uint64_t durationNs, bool memory, AccessPrecision precision)
{
    if (!m_storage || spanBytes == 0)
    {
        return;
    }

    auto& ranges = m_storage->Ranges;
    const uint64_t end = EndOf(offset, spanBytes);
    const uint64_t first = offset & ~(kRangeBytes - 1);
    const uint64_t last = (end - 1) & ~(kRangeBytes - 1);
    for (uint64_t bin = first;; bin += kRangeBytes)
    {
        const uint64_t overlapStart = std::max(offset, bin);
        const uint64_t binEnd = bin > std::numeric_limits<uint64_t>::max() - kRangeBytes
                                    ? std::numeric_limits<uint64_t>::max()
                                    : bin + kRangeBytes;
        const uint64_t overlapEnd = std::min(end, binEnd);
        const uint64_t overlap = overlapEnd > overlapStart ? overlapEnd - overlapStart : 0;
        const uint64_t rangeOffset = precision == AccessPrecision::Exact ? bin : offset;
        const Key key{.Source = std::string(source), .Offset = rangeOffset, .Precision = precision};
        auto& bucket = ranges[key];
        if (precision != AccessPrecision::Exact)
        {
            bucket.ExtentBytes = std::max(bucket.ExtentBytes, spanBytes);
        }
        if (memory)
        {
            ++bucket.MemoryRequests;
            bucket.MemoryBytes += precision == AccessPrecision::Exact ? overlap : observedBytes;
        }
        else
        {
            ++bucket.FileRequests;
            bucket.FileBytes += overlap;
        }
        bucket.DurationNs += durationNs;
        if (precision != AccessPrecision::Exact || bin == last ||
            bin > std::numeric_limits<uint64_t>::max() - kRangeBytes)
        {
            break;
        }
    }
}

void AccessStats::RecordFileRead(std::string_view source, uint64_t offset, uint64_t bytes, uint64_t durationNs) noexcept
{
    if (bytes == 0 || !m_enabled.load(std::memory_order_relaxed))
    {
        return;
    }
    try
    {
        const std::scoped_lock lock(m_mutex);
        if (!m_enabled.load(std::memory_order_relaxed))
        {
            return;
        }
        ++m_fileRequests;
        m_fileBytes += bytes;
        AddRangeLocked(source.empty() ? kUnknownSource : source, offset, bytes, bytes, durationNs, false,
                       AccessPrecision::Exact);
    }
    catch (...) // NOLINT(bugprone-empty-catch): telemetry must not affect the read.
    {
    }
}

void AccessStats::InvalidateMemoryLocked(uintptr_t base, uint64_t size) noexcept
{
    if (!m_storage)
    {
        return;
    }
    auto& origins = m_storage->Origins;
    if (size == 0)
    {
        origins.erase(base);
        return;
    }
    const uint64_t end = EndOf(base, size);
    for (auto at = origins.begin(); at != origins.end();)
    {
        const uint64_t originEnd = EndOf(at->second.Base, at->second.Size);
        if (base < originEnd && at->second.Base < end)
        {
            at = origins.erase(at);
        }
        else
        {
            ++at;
        }
    }
}

void AccessStats::RegisterMemoryLocked(uintptr_t base, uint64_t size, std::string_view source, uint64_t sourceOffset,
                                       uint64_t sourceBytes, bool exact)
{
    if (!m_storage || base == 0 || size == 0 || sourceBytes == 0 || source.empty())
    {
        return;
    }
    InvalidateMemoryLocked(base, size);
    m_storage->Origins.insert_or_assign(base, Origin{.Base = base,
                                            .Size = size,
                                            .Source = std::string(source),
                                            .SourceOffset = sourceOffset,
                                            .SourceBytes = sourceBytes,
                                            .Exact = exact && size == sourceBytes});
}

void AccessStats::RegisterFileBackedMemory(const void* base, uint64_t size, std::string_view source,
                                           uint64_t sourceOffset, uint64_t sourceBytes, bool exact) noexcept
{
    if (!m_enabled.load(std::memory_order_relaxed))
    {
        return;
    }
    try
    {
        const std::scoped_lock lock(m_mutex);
        if (!m_enabled.load(std::memory_order_relaxed))
        {
            return;
        }
        RegisterMemoryLocked(std::bit_cast<uintptr_t>(base), size, source, sourceOffset, sourceBytes, exact);
    }
    catch (...) // NOLINT(bugprone-empty-catch): mapping failure only loses attribution.
    {
    }
}

void AccessStats::RecordMemoryRead(const void* address, uint64_t bytes, uint64_t durationNs) noexcept
{
    if (address == nullptr || bytes == 0 || !m_enabled.load(std::memory_order_relaxed))
    {
        return;
    }
    try
    {
        const auto at = std::bit_cast<uintptr_t>(address);
        const uint64_t end = EndOf(at, bytes);
        const std::scoped_lock lock(m_mutex);
        if (!m_enabled.load(std::memory_order_relaxed))
        {
            return;
        }
        ++m_memoryRequests;
        m_memoryBytes += bytes;

        if (!m_storage)
        {
            return;
        }
        const auto& origins = m_storage->Origins;
        const auto next = origins.upper_bound(at);
        if (next != origins.begin())
        {
            const auto found = std::prev(next);
            const Origin& origin = found->second;
            const uint64_t originEnd = EndOf(origin.Base, origin.Size);
            if (at >= origin.Base && end <= originEnd)
            {
                if (origin.Exact)
                {
                    AddRangeLocked(origin.Source, origin.SourceOffset + (at - origin.Base), bytes, bytes, durationNs,
                                   true, AccessPrecision::Exact);
                }
                else
                {
                    AddRangeLocked(origin.Source, origin.SourceOffset, origin.SourceBytes, bytes, durationNs, true,
                                   AccessPrecision::SourceSpan);
                }
                return;
            }
        }

        ++m_unattributedMemoryRequests;
        AddRangeLocked(kMemorySource, at, bytes, bytes, durationNs, true, AccessPrecision::AddressOnly);
    }
    catch (...) // NOLINT(bugprone-empty-catch): telemetry must not affect the read.
    {
    }
}

void AccessStats::CopyMemoryOrigin(const void* source, const void* destination, uint64_t sourceBytes,
                                   uint64_t destinationBytes, bool exact) noexcept
{
    if (source == nullptr || destination == nullptr || sourceBytes == 0 || destinationBytes == 0 ||
        !m_enabled.load(std::memory_order_relaxed))
    {
        return;
    }
    try
    {
        const auto sourceAt = std::bit_cast<uintptr_t>(source);
        const auto destinationAt = std::bit_cast<uintptr_t>(destination);
        const uint64_t sourceEnd = EndOf(sourceAt, sourceBytes);
        const std::scoped_lock lock(m_mutex);
        if (!m_enabled.load(std::memory_order_relaxed))
        {
            return;
        }
        if (!m_storage)
        {
            return;
        }
        const auto& origins = m_storage->Origins;
        const auto next = origins.upper_bound(sourceAt);
        if (next == origins.begin())
        {
            return;
        }
        const Origin origin = std::prev(next)->second;
        if (sourceAt < origin.Base || sourceEnd > EndOf(origin.Base, origin.Size))
        {
            return;
        }

        uint64_t sourceOffset = origin.SourceOffset;
        uint64_t sourceSpan = origin.SourceBytes;
        bool exactResult = false;
        if (origin.Exact)
        {
            sourceOffset += sourceAt - origin.Base;
            sourceSpan = sourceBytes;
            exactResult = exact && sourceBytes == destinationBytes;
        }
        RegisterMemoryLocked(destinationAt, destinationBytes, origin.Source, sourceOffset, sourceSpan, exactResult);
    }
    catch (...) // NOLINT(bugprone-empty-catch): mapping failure only loses attribution.
    {
    }
}

void AccessStats::InvalidateMemory(const void* address, uint64_t size) noexcept
{
    if (address == nullptr || !m_enabled.load(std::memory_order_relaxed))
    {
        return;
    }
    try
    {
        const std::scoped_lock lock(m_mutex);
        if (!m_enabled.load(std::memory_order_relaxed))
        {
            return;
        }
        InvalidateMemoryLocked(std::bit_cast<uintptr_t>(address), size);
    }
    catch (...) // NOLINT(bugprone-empty-catch): stale attribution is preferable to a runtime failure.
    {
    }
}

AccessStatsSnapshot AccessStats::Snapshot() const
{
    const std::scoped_lock lock(m_mutex);
    AccessStatsSnapshot snapshot{.FileRequests = m_fileRequests,
                                 .FileBytes = m_fileBytes,
                                 .MemoryRequests = m_memoryRequests,
                                 .MemoryBytes = m_memoryBytes,
                                 .UnattributedMemoryRequests = m_unattributedMemoryRequests,
                                 .Ranges = {}};
    if (!m_storage)
    {
        return snapshot;
    }
    snapshot.Ranges.reserve(m_storage->Ranges.size());
    for (const auto& [key, bucket] : m_storage->Ranges)
    {
        snapshot.Ranges.push_back(AccessRangeSummary{.Source = key.Source,
                                                     .Offset = key.Offset,
                                                     .ExtentBytes = bucket.ExtentBytes,
                                                     .Precision = key.Precision,
                                                     .FileRequests = bucket.FileRequests,
                                                     .MemoryRequests = bucket.MemoryRequests,
                                                     .FileBytes = bucket.FileBytes,
                                                     .MemoryBytes = bucket.MemoryBytes,
                                                     .DurationNs = bucket.DurationNs});
    }
    std::ranges::stable_sort(snapshot.Ranges, RangeLess);
    return snapshot;
}

std::string AccessStats::FormatReport() const
{
    const auto snapshot = Snapshot();
    std::string report = "Access telemetry (64 KiB bins; DirectStorage reads and explicit memory-source reads only; "
                         "not arbitrary CPU/GPU load counts)\r\n";
    report += "File reads: ";
    report += std::to_string(snapshot.FileRequests);
    report += " requests, ";
    report += std::to_string(snapshot.FileBytes);
    report += " bytes\r\n";
    report += "Memory-source reads: ";
    report += std::to_string(snapshot.MemoryRequests);
    report += " requests, ";
    report += std::to_string(snapshot.MemoryBytes);
    report += " bytes (";
    report += std::to_string(snapshot.UnattributedMemoryRequests);
    report += " unattributed)\r\n";
    report += "Ranges: source | offset | precision | extent bytes | file requests/bytes | "
              "memory requests/bytes | duration ns\r\n";

    constexpr size_t kMaximumRanges = 128;
    const size_t rangeCount = std::min(snapshot.Ranges.size(), kMaximumRanges);
    report += "Range rows shown: ";
    report += std::to_string(rangeCount);
    report += " of ";
    report += std::to_string(snapshot.Ranges.size());
    report += " (highest request counts first)\\r\\n";
    if (rangeCount < snapshot.Ranges.size())
    {
        report += "Omitted range rows: ";
        report += std::to_string(snapshot.Ranges.size() - rangeCount);
        report += "; this report is incomplete.\\r\\n";
    }
    report += "Duration is source-operation time and may repeat across touched buckets; it is not device latency.\\r\\n";
    report += "Address-only offsets are process virtual addresses, not file offsets; keep reports local.\\r\\n";
    for (size_t index = 0; index < rangeCount; ++index)
    {
        const auto& range = snapshot.Ranges.at(index);
        report += range.Source;
        report += " | ";
        report += std::format("{:#x}", range.Offset);
        report += " | ";
        report += PrecisionName(range.Precision);
        report += " | ";
        report += std::to_string(range.ExtentBytes);
        report += " | ";
        report += std::to_string(range.FileRequests);
        report += "/";
        report += std::to_string(range.FileBytes);
        report += " | ";
        report += std::to_string(range.MemoryRequests);
        report += "/";
        report += std::to_string(range.MemoryBytes);
        report += " | ";
        report += std::to_string(range.DurationNs);
        report += "\r\n";
    }
    if (snapshot.Ranges.empty())
    {
        report += "no access events recorded\r\n";
    }
    return report;
}
} // namespace OpenEra::Kernel
