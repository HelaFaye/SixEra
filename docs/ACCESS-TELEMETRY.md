# Access telemetry

SixEra writes run-scoped DirectStorage access statistics to `access.txt` alongside the existing per-run `summary.txt`, in the report folder chosen by the title-data/report subsystem.

## Enable collection

Collection is opt-in. Set `diagnostics.access_stats = true` in the user's `openera.toml` or the title-specific `openera.toml`. It defaults to `false`. The existing `openera config` command shows the effective value and which configuration layer supplied it. When disabled, DirectStorage hooks return before taking the telemetry mutex or updating maps; an `access.txt` report is not written. When enabled, statistics are reset at run start and disabled again after the run report is finalized.

## Current coverage

- File-backed DirectStorage source reads, including title-relative file path, source offset, bytes successfully read, request count and time spent in the source-read operation.
- Explicit DirectStorage memory-source reads, including source address range, request count, byte count and source-copy duration.
- Repeated source-offset counts grouped into 64 KiB buckets.
- Memory destination ranges registered with their source origin. One-to-one uncompressed copies retain exact source offsets. Decompressed or size-changing transformations retain approximate `source-span` provenance.
- Later explicit memory-source DirectStorage requests can be correlated back to tracked file-backed ranges. Unmapped memory sources are reported as `address-only`.

The 64 KiB bucket is a reporting and prioritization unit. It does not mean that every byte in the bucket was accessed. Exact file-backed ranges report touched buckets. Approximate `source-span` mappings and `address-only` ranges retain their starting offset/address and complete `extent bytes`; they are not split into invented byte-accurate subranges.

## Measurement boundaries

This is **not** a general CPU/GPU memory profiler. It does not count arbitrary CPU loads/stores, GPU shader memory operations, cache hits/misses, or all ordinary Win32/C runtime file reads. It records the source operations routed through the current DirectStorage shim implementation and memory-origin relationships that those operations establish.

Durations are measured around the source read/copy inside the DirectStorage worker. They are not physical storage service times, storage queue latency or total request latency. Use an OS tracing tool such as Windows ETW/WPA for device-level I/O and broader process file activity.

A `source-span` is intentionally approximate. Decompression and other size-changing transformations do not preserve a one-to-one relationship between destination addresses and source offsets. Do not use this as exact range attribution.

## Repack and runtime use

The access report is a measurement artifact, not an optimizer. A later repack.upload importer can consume repeated file-offset buckets to rank hot ranges and identify workload co-access patterns. A future runtime loader can consume versioned profiles for conservative prefetch decisions, but no automatic repacking, prefetching, or storage-specific layout change is enabled by this initial port.

Keep separate profiles per title build, workload/scene, storage medium, and cold/warm-cache state. Do not merge incomparable runs into one priority ranking.

## Report completeness and address handling

The human-readable report shows at most 128 ranges, ordered by request count. It states the number shown, the total number recorded, and how many rows were omitted. If more than 128 ranges were recorded, the report remains incomplete and must not be treated as the sole input to a profile-guided repack decision.

For `address-only` rows, the `offset` is a process virtual address, not an archive-file offset. It cannot be mapped to an entry and is sensitive process metadata; keep the raw report local and do not upload or publish it. A source operation touching multiple buckets can contribute its full duration to each bucket, so row durations are not additive device-I/O times.

## Data handling

No file contents are captured. Paths are title-relative where the active title file system can resolve them. Offsets, names, access frequencies and timings can still reveal proprietary asset structure.

Keep real title reports, traces and profile files outside the repository and local to the user's title-data directory. Do not commit them, attach them to issues/PRs, upload them to public CI or include them in public file-sharing uploads. CI uses only synthetic paths, addresses and counters.
