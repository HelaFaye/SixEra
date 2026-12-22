# Access telemetry

Each opted-in SixEra run writes two local files in its report folder: human-readable `access.txt` and versioned machine-readable `access.json`. The existing per-run `summary.txt` remains unchanged. The JSON sidecar uses `repack.upload/access-profile`, format version 1, and includes every stored range rather than the text report's top-128 view.

## Enable collection

Collection is opt-in. Set `diagnostics.access_stats = true` in the user's `openera.toml` or the title-specific `openera.toml`. It defaults to `false`. The existing `openera config` command shows the effective value and which configuration layer supplied it. When disabled, the DirectStorage read path performs only an enable-state check: it does not sample the clock, take the telemetry mutex, update counters, or touch provenance maps. When enabled, statistics are reset at run start. At finish, the collector is disabled under its recording mutex before either access report is written; this waits for in-flight event recording and prevents later worker events from changing the final snapshot. The report retains the per-run opt-in flag, so access.txt and access.json are still written after collection has stopped.

## Current coverage

- File-backed DirectStorage source reads, including UTF-8 title-relative file path, source offset, bytes successfully read, request count and time spent in the source-read operation.
- Explicit DirectStorage memory-source reads, including request count, byte count and source-copy duration.
- Repeated source-offset counts grouped into 64 KiB buckets.
- Memory destination ranges registered with their source origin. One-to-one uncompressed copies retain exact source offsets. Decompressed or size-changing transformations retain approximate `source_span` provenance.
- Later explicit memory-source DirectStorage requests can be correlated back to tracked file-backed ranges. Unmapped memory sources are reported as `address_only`.

The 64 KiB bucket is a reporting and prioritization unit. It does not mean that every byte in the bucket was accessed. Exact file-backed ranges report touched buckets. Approximate `source_span` and `address_only` ranges retain their source or observed memory extent and are not split into invented byte-accurate subranges.

### Bucket-counter interpretation

`file_requests` is counted once in each exact 64 KiB file bucket intersected by a read; summed bucket request counts can exceed the run-level request count, while complete `file_bytes` buckets partition the successful file-source bytes.

For memory-source reads, exact provenance distributes observed bytes across exact source buckets. A `source_span` record represents its full approximate source extent, and `address_only` represents the observed memory extent. The collector folds each 64 KiB bucket contribution for that represented extent into the one full-extent row. Consequently, non-exact `memory_requests`, `memory_bytes`, and `duration_ns` can exceed run-level memory totals for multi-bucket spans. These values are per-bucket aggregates, not unique operation/byte/time totals; use `totals.unattributed_memory_requests` for the run-level unattributed request count.

## File formats and completeness

`access.txt` is intended for local human inspection. It shows at most 128 ranges, ordered by request count, and states the number shown, total recorded, and omitted. It remains incomplete when more than 128 ranges were recorded.

`access.json` is schema version 1 and contains every stored range, with `range_count` and `omitted_range_count: 0`. It carries explicit coverage metadata and `dropped_event_count`; `ranges_complete` is false when the collector caught an event-recording or provenance-tracking failure. Run metadata, file sizes, source hashes and producer revision are `null` until genuinely measured.

The JSON export redacts process addresses. For an `address_only` range, `source_id` and `offset_bytes` are `null`; `extent_bytes` retains the observed memory-range size. The raw address is never serialized. The human-readable `access.txt` retains the address for local diagnosis and must not be uploaded or published.

JSON source paths are UTF-8 and title-relative. Sources outside the title root use a generic `outside_title` scope and null path; unresolved sources use an `unknown` scope and null path.

## Allocation lifetime invalidation

Memory provenance is invalidated after successful VirtualFree operations. The shim obtains the full allocation range before MEM_RELEASE, and also for MEM_DECOMMIT with a zero byte count, which decommits the complete reservation. It removes all overlapping origins, including those registered at interior destinations, not only an origin keyed at the base pointer. Partial decommits invalidate only their requested region. Synthetic shim tests cover full release and zero-size full decommit with an interior tracked destination.
## Measurement boundaries

This is **not** a general CPU/GPU memory profiler. It does not count arbitrary CPU loads/stores, GPU shader memory operations, cache hits/misses, or all ordinary Win32/C runtime file reads. It records the source operations routed through the current DirectStorage shim implementation and memory-origin relationships that those operations establish.

Durations are measured around the source read/copy inside the DirectStorage worker. They are not physical storage service times, storage queue latency or total request latency. An operation spanning multiple buckets contributes its full duration to each one, so per-range durations are not additive device-I/O times. Use an OS tracing tool such as Windows ETW/WPA for device-level I/O and broader process file activity.

A `source_span` is intentionally approximate. Decompression and other size-changing transformations do not preserve a one-to-one relationship between destination addresses and source offsets. Do not use this as exact range attribution.

## Repack and runtime use

The versioned JSON sidecar is an interchange source, not an optimizer. A future `repack.upload` importer can consume repeated file-offset buckets to rank hot ranges and identify workload co-access patterns. A later vicerpf integration must first verify source file identity and map ranges to entry extents/chunks. No automatic repacking, prefetching, runtime warm-up, or storage-specific layout change is enabled by this telemetry implementation.

Keep separate profiles per title build, workload/scene, storage medium, and cold/warm-cache state. The current collector leaves unmeasured run metadata as null/unknown; do not combine incomparable runs into one priority ranking.

## Data handling

No file contents are captured. Paths, offsets, names, access frequencies and timings can still reveal proprietary asset structure. JSON redacts process addresses but is not automatically safe to share.

Keep real title reports, traces and profile files outside the repository and local to the user's title-data directory. Do not commit them, attach them to issues/PRs, upload them to public CI or include them in public file-sharing uploads. CI uses only synthetic paths, addresses and counters.


## Final snapshot semantics

At report finish, the collector rejects new access operations and drains DirectStorage requests already executing before generating the final access reports. `Execute()` holds a thread-affine `OperationScope` from before the source read through its file/memory counters and provenance registration/copy. On normal finalization, the collector waits for all active scopes; an operation already holding a scope may finish recording even after the enabled flag is cleared. Only after that drain are memory-origin mappings cleared and the final report snapshot written.

The title-crash callback can finish a report on the same worker thread that owns an operation scope. To avoid waiting for that thread's own stack to unwind, finalization identifies scopes owned by the calling thread, drains all scopes on other threads, revokes the caller's unfinished scope(s), and increments the dropped-event count for them. This freezes the report as incomplete rather than deadlocking or allowing post-snapshot mutation. The scope is non-movable/thread-affine. Synthetic concurrency tests cover both cross-thread draining (including preserving file-read and provenance updates) and same-thread crash-style finalization.

The per-thread active-scope map is allocated lazily inside `BeginOperation()`'s guarded path, so construction of the collector remains non-throwing. Each scope also carries a run generation. Freezing increments the generation after all other threads drain; re-enabling collection starts a new generation. A revoked scope therefore remains invalid even after a later run enables collection. Synthetic same-thread coverage verifies that a stale scope cannot record into the subsequent run, while a newly acquired scope can.
