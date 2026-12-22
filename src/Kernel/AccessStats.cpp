#include "AccessStats.h"

#include <algorithm>
#include <bit>
#include <format>
#include <iterator>
#include <limits>
#include <memory>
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

std::string_view JsonPrecisionName(AccessPrecision precision) noexcept
{
    switch (precision)
    {
    case AccessPrecision::Exact:
        return "exact";
    case AccessPrecision::SourceSpan:
        return "source_span";
    case AccessPrecision::AddressOnly:
        return "address_only";
    }
    return "unknown";
}

char HexDigit(unsigned int value) noexcept
{
    switch (value)
    {
    case 0:
        return '0';
    case 1:
        return '1';
    case 2:
        return '2';
    case 3:
        return '3';
    case 4:
        return '4';
    case 5:
        return '5';
    case 6:
        return '6';
    case 7:
        return '7';
    case 8:
        return '8';
    case 9:
        return '9';
    case 10:
        return 'a';
    case 11:
        return 'b';
    case 12:
        return 'c';
    case 13:
        return 'd';
    case 14:
        return 'e';
    case 15:
        return 'f';
    default:
        return '0';
    }
}

std::string EscapeJsonString(std::string_view value)
{
    std::string escaped;
    escaped.reserve(value.size());
    for (const char raw : value)
    {
        const auto character = std::bit_cast<unsigned char>(raw);
        switch (character)
        {
        case '"':
            escaped += "\\\"";
            break;
        case '\\':
            escaped += "\\\\";
            break;
        case '\b':
            escaped += "\\b";
            break;
        case '\f':
            escaped += "\\f";
            break;
        case '\n':
            escaped += "\\n";
            break;
        case '\r':
            escaped += "\\r";
            break;
        case '\t':
            escaped += "\\t";
            break;
        default:
            if (character < 0x20)
            {
                escaped += "\\u00";
                escaped.push_back(HexDigit(character >> 4U));
                escaped.push_back(HexDigit(character & 0x0fU));
            }
            else
            {
                escaped.push_back(raw);
            }
            break;
        }
    }
    return escaped;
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
        m_droppedEvents.store(0, std::memory_order_relaxed);
    }
    catch (...)
    {
        m_enabled.store(false, std::memory_order_relaxed);
        m_droppedEvents.fetch_add(1, std::memory_order_relaxed);
    }
}

AccessStats::OperationScope::~OperationScope()
{
    if (m_owner != nullptr)
    {
        m_owner->EndOperation(m_thread);
    }
}

AccessStats::OperationScope AccessStats::BeginOperation() noexcept
{
    if (!m_enabled.load(std::memory_order_relaxed))
    {
        return OperationScope{};
    }
    try
    {
        const std::scoped_lock lock(m_mutex);
        if (!m_enabled.load(std::memory_order_relaxed))
        {
            return OperationScope{};
        }
        if (m_activeOperations == std::numeric_limits<uint64_t>::max())
        {
            m_droppedEvents.fetch_add(1, std::memory_order_relaxed);
            return OperationScope{};
        }
        const auto thread = std::this_thread::get_id();
        if (!m_activeByThread)
        {
            m_activeByThread = std::make_unique<std::map<std::thread::id, uint64_t>>();
        }
        auto& threadOperations = (*m_activeByThread)[thread];
        if (threadOperations == std::numeric_limits<uint64_t>::max())
        {
            m_droppedEvents.fetch_add(1, std::memory_order_relaxed);
            return OperationScope{};
        }
        ++threadOperations;
        ++m_activeOperations;
        return OperationScope(this, thread, m_generation.load(std::memory_order_relaxed));
    }
    catch (...)
    {
        m_droppedEvents.fetch_add(1, std::memory_order_relaxed);
        return OperationScope{};
    }
}

bool AccessStats::CanRecord(const OperationScope* operation) const noexcept
{
    if (operation == nullptr)
    {
        return m_enabled.load(std::memory_order_relaxed);
    }
    return operation->m_owner == this && operation->m_thread == std::this_thread::get_id() &&
           operation->m_generation == m_generation.load(std::memory_order_relaxed) &&
           !m_frozen.load(std::memory_order_relaxed);
}

void AccessStats::EndOperation(std::thread::id thread) noexcept
{
    try
    {
        {
            const std::scoped_lock lock(m_mutex);
            if (m_activeOperations != 0)
            {
                --m_activeOperations;
            }
            if (m_activeByThread)
            {
                const auto found = m_activeByThread->find(thread);
                if (found != m_activeByThread->end())
                {
                    if (found->second > 1)
                    {
                        --found->second;
                    }
                    else
                    {
                        m_activeByThread->erase(found);
                    }
                }
            }
        }
        m_idle.notify_all();
    }
    catch (...)
    {
        m_droppedEvents.fetch_add(1, std::memory_order_relaxed);
    }
}

void AccessStats::SetEnabled(bool enabled) noexcept
{
    try
    {
        std::unique_lock lock(m_mutex);
        if (enabled)
        {
            if (!m_storage)
            {
                m_storage = std::make_unique<Storage>();
            }
            m_generation.fetch_add(1, std::memory_order_relaxed);
            m_frozen.store(false, std::memory_order_relaxed);
            m_enabled.store(true, std::memory_order_relaxed);
            return;
        }
        if (m_frozen.load(std::memory_order_relaxed))
        {
            return;
        }
        // Reject new operations. A crash report can be finalized by the same worker
        // thread that owns an operation scope; wait for other threads, but revoke that
        // thread's unfinished scopes and mark the snapshot incomplete instead of self-waiting.
        m_enabled.store(false, std::memory_order_relaxed);
        const auto caller = std::this_thread::get_id();
        uint64_t callerOperations = 0;
        if (m_activeByThread)
        {
            const auto own = m_activeByThread->find(caller);
            if (own != m_activeByThread->end())
            {
                callerOperations = own->second;
            }
        }
        m_idle.wait(lock, [this, callerOperations] { return m_activeOperations == callerOperations; });
        if (callerOperations != 0)
        {
            m_droppedEvents.fetch_add(callerOperations, std::memory_order_relaxed);
        }
        m_generation.fetch_add(1, std::memory_order_relaxed);
        m_frozen.store(true, std::memory_order_relaxed);
        if (m_storage)
        {
            m_storage->Origins.clear();
        }
    }
    catch (...)
    {
        m_enabled.store(false, std::memory_order_relaxed);
        m_frozen.store(true, std::memory_order_relaxed);
        m_droppedEvents.fetch_add(1, std::memory_order_relaxed);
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

void AccessStats::RecordFileRead(std::string_view source, uint64_t offset, uint64_t bytes, uint64_t durationNs,
                                 const OperationScope* operation) noexcept
{
    if (bytes == 0 || !CanRecord(operation))
    {
        return;
    }
    try
    {
        const std::scoped_lock lock(m_mutex);
        if (!CanRecord(operation))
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
        m_droppedEvents.fetch_add(1, std::memory_order_relaxed);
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
    Origin origin{
        .Base = base,
        .Size = size,
        .Source = std::string(source),
        .SourceOffset = sourceOffset,
        .SourceBytes = sourceBytes,
        .Exact = exact && size == sourceBytes,
    };
    m_storage->Origins.insert_or_assign(base, std::move(origin));
}

void AccessStats::RegisterFileBackedMemory(const void* base, uint64_t size, std::string_view source,
                                           uint64_t sourceOffset, uint64_t sourceBytes, bool exact,
                                           const OperationScope* operation) noexcept
{
    if (!CanRecord(operation))
    {
        return;
    }
    try
    {
        const std::scoped_lock lock(m_mutex);
        if (!CanRecord(operation))
        {
            return;
        }
        RegisterMemoryLocked(std::bit_cast<uintptr_t>(base), size, source, sourceOffset, sourceBytes, exact);
    }
    catch (...) // NOLINT(bugprone-empty-catch): mapping failure only loses attribution.
    {
        m_droppedEvents.fetch_add(1, std::memory_order_relaxed);
    }
}

void AccessStats::RecordMemoryRead(const void* address, uint64_t bytes, uint64_t durationNs,
                                   const OperationScope* operation) noexcept
{
    if (address == nullptr || bytes == 0 || !CanRecord(operation))
    {
        return;
    }
    try
    {
        const auto at = std::bit_cast<uintptr_t>(address);
        const uint64_t end = EndOf(at, bytes);
        const std::scoped_lock lock(m_mutex);
        if (!CanRecord(operation))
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
        m_droppedEvents.fetch_add(1, std::memory_order_relaxed);
    }
}

void AccessStats::CopyMemoryOrigin(const void* source, const void* destination, uint64_t sourceBytes,
                                   uint64_t destinationBytes, bool exact, const OperationScope* operation) noexcept
{
    if (source == nullptr || destination == nullptr || sourceBytes == 0 || destinationBytes == 0 ||
        !CanRecord(operation))
    {
        return;
    }
    try
    {
        const auto sourceAt = std::bit_cast<uintptr_t>(source);
        const auto destinationAt = std::bit_cast<uintptr_t>(destination);
        const uint64_t sourceEnd = EndOf(sourceAt, sourceBytes);
        const std::scoped_lock lock(m_mutex);
        if (!CanRecord(operation))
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
        m_droppedEvents.fetch_add(1, std::memory_order_relaxed);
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
        m_droppedEvents.fetch_add(1, std::memory_order_relaxed);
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
                                 .DroppedEvents = m_droppedEvents.load(std::memory_order_relaxed),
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
    report += "Dropped collector events: ";
    report += std::to_string(snapshot.DroppedEvents);
    report += " (nonzero means the profile is incomplete)\r\n";
    report += "Ranges: source | offset | precision | extent bytes | file requests/bytes | "
              "memory requests/bytes | duration ns\r\n";

    constexpr size_t kMaximumRanges = 128;
    const size_t rangeCount = std::min(snapshot.Ranges.size(), kMaximumRanges);
    report += "Range rows shown: ";
    report += std::to_string(rangeCount);
    report += " of ";
    report += std::to_string(snapshot.Ranges.size());
    report += " (highest request counts first)\r\n";
    if (rangeCount < snapshot.Ranges.size())
    {
        report += "Omitted range rows: ";
        report += std::to_string(snapshot.Ranges.size() - rangeCount);
        report += "; this report is incomplete.\r\n";
    }
    report += "Duration is source-operation time and may repeat across touched buckets; "
              "it is not device latency.\r\n";
    report += "Address-only offsets are process virtual addresses, not file offsets; "
              "keep reports local.\r\n";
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

std::string AccessStats::FormatJsonReport() const
{
    const auto snapshot = Snapshot();
    std::map<std::string, size_t> sourceIndexes;
    for (const auto& range : snapshot.Ranges)
    {
        if (range.Precision != AccessPrecision::AddressOnly && range.Source != kMemorySource)
        {
            sourceIndexes.try_emplace(range.Source, 0);
        }
    }
    size_t nextSourceIndex = 0;
    for (auto& [source, index] : sourceIndexes)
    {
        static_cast<void>(source);
        index = nextSourceIndex++;
    }

    std::string report;
    report.reserve(1024 + (snapshot.Ranges.size() * 192));
    report += "{\n";
    report += "  \"format\": \"repack.upload/access-profile\",\n";
    report += "  \"format_version\": 1,\n";
    report += R"(  "producer": {"name": ")";
    report += OPENERA_ACCESS_PROFILE_PRODUCER_NAME;
    report += R"(", "revision": null, "instrumentation": )";
    report += "\"directstorage-source-v1\"},\n";
    report += "  \"run\": {\n";
    report += "    \"started_at\": null,\n";
    report += "    \"ended_at\": null,\n";
    report += "    \"game_build\": null,\n";
    report += "    \"workload_id\": null,\n";
    report += "    \"cache_state\": \"unknown\",\n";
    report += "    \"storage\": {\"medium\": \"unknown\", \"device\": null, \"filesystem\": null},\n";
    report += "    \"host\": {\"os\": \"Windows\", \"architecture\": \"x86_64\"}\n";
    report += "  },\n";
    report += "  \"coverage\": {\n";
    report += R"(    "event_sources": ["directstorage_file_source", )";
    report += "\"directstorage_explicit_memory_source\"],\n";
    report += "    \"cpu_loads\": \"not_observed\",\n";
    report += "    \"gpu_shader_loads\": \"not_observed\",\n";
    report += "    \"ordinary_file_io\": \"not_observed\",\n";
    report += "    \"sampling\": \"unsampled\",\n";
    report += "    \"ranges_complete\": ";
    report += snapshot.DroppedEvents == 0 ? "true" : "false";
    report += ",\n";
    report += "    \"range_count\": ";
    report += std::to_string(snapshot.Ranges.size());
    report += ",\n";
    report += "    \"omitted_range_count\": 0,\n";
    report += "    \"dropped_event_count\": ";
    report += std::to_string(snapshot.DroppedEvents);
    report += ",\n";
    report += "    \"duration_semantics\": ";
    report += "\"source_operation_time_inclusive_per_touched_bucket\"\n";
    report += "  },\n";
    report += "  \"sources\": [";
    size_t sourceIndex = 0;
    for (const auto& [source, index] : sourceIndexes)
    {
        if (sourceIndex++ != 0)
        {
            report += ",";
        }
        report += "\n    {\"source_id\": \"s";
        report += std::to_string(index);
        report += R"(", "path": )";
        if (source == kUnknownSource || source == "<outside-title>" || source.empty())
        {
            report += "null";
        }
        else
        {
            report += "\"";
            report += EscapeJsonString(source);
            report += "\"";
        }
        report += R"(, "path_scope": ")";
        if (source == "<outside-title>")
        {
            report += "outside_title";
        }
        else if (source == kUnknownSource || source.empty())
        {
            report += "unknown";
        }
        else
        {
            report += "title_relative";
        }
        report += R"(", "size_bytes": null, "sha256": null})";
    }
    if (!sourceIndexes.empty())
    {
        report += "\n  ";
    }
    report += "],\n";
    report += "  \"ranges\": [";
    for (size_t index = 0; index < snapshot.Ranges.size(); ++index)
    {
        const auto& range = snapshot.Ranges.at(index);
        if (index != 0)
        {
            report += ",";
        }
        report += "\n    {\"source_id\": ";
        if (range.Precision == AccessPrecision::AddressOnly || range.Source == kMemorySource)
        {
            report += "null";
        }
        else
        {
            const auto found = sourceIndexes.find(range.Source);
            if (found == sourceIndexes.end())
            {
                report += "null";
            }
            else
            {
                report += "\"s";
                report += std::to_string(found->second);
                report += "\"";
            }
        }
        report += R"(, "precision": ")";
        report += JsonPrecisionName(range.Precision);
        report += R"(", "offset_bytes": )";
        if (range.Precision == AccessPrecision::AddressOnly || range.Source == kMemorySource)
        {
            report += "null";
        }
        else
        {
            report += std::to_string(range.Offset);
        }
        if (range.Precision == AccessPrecision::Exact)
        {
            report += ", \"bin_size_bytes\": 65536";
        }
        else
        {
            report += ", \"extent_bytes\": ";
            report += std::to_string(range.ExtentBytes);
        }
        report += ", \"file_requests\": ";
        report += std::to_string(range.FileRequests);
        report += ", \"file_bytes\": ";
        report += std::to_string(range.FileBytes);
        report += ", \"memory_requests\": ";
        report += std::to_string(range.MemoryRequests);
        report += ", \"memory_bytes\": ";
        report += std::to_string(range.MemoryBytes);
        report += ", \"duration_ns\": ";
        report += std::to_string(range.DurationNs);
        report += "}";
    }
    if (!snapshot.Ranges.empty())
    {
        report += "\n  ";
    }
    report += "],\n";
    report += "  \"totals\": {\n";
    report += "    \"file_requests\": ";
    report += std::to_string(snapshot.FileRequests);
    report += ",\n";
    report += "    \"file_bytes\": ";
    report += std::to_string(snapshot.FileBytes);
    report += ",\n";
    report += "    \"memory_requests\": ";
    report += std::to_string(snapshot.MemoryRequests);
    report += ",\n";
    report += "    \"memory_bytes\": ";
    report += std::to_string(snapshot.MemoryBytes);
    report += ",\n";
    report += "    \"unattributed_memory_requests\": ";
    report += std::to_string(snapshot.UnattributedMemoryRequests);
    report += ",\n";
    report += "    \"dropped_event_count\": ";
    report += std::to_string(snapshot.DroppedEvents);
    report += "\n";
    report += "  }\n";
    report += "}\n";
    return report;
}

} // namespace OpenEra::Kernel
