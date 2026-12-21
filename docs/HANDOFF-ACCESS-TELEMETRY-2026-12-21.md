# Access telemetry implementation handoff — 2026-12-21

## Objective

Add run-scoped file-offset and memory-origin statistics to both OpenEra and SixEra without confusing DirectStorage source activity with arbitrary CPU/GPU memory traffic. Make the report format suitable for later import into repack.upload and for conservative runtime-loading experiments.

## Repository state

- OpenEra PR [#26](https://github.com/HelaFaye/OpenEra/pull/26), draft, branch `feat/access-telemetry-20261221`, source head `8786979ec3f6e60ad7427968e8b329d3e2317b77`.
- SixEra feature branch `feat/access-telemetry-20261221`, based on `integration/victory-full-port-20261219` at `871f128bd08df03de05add0f0ffb5b2a8eb3d6ba`. The integration PR #1 remains a separate stacked dependency.
- OpenEra's original `CONTRIBUTING.md` was not changed. This feature is generic OpenEra-derived instrumentation, not a VIctory-derived behavior port.
- The OpenEra PR is still draft/unmerged; `8786979ec3f6e60ad7427968e8b329d3e2317b77` is the source revision synchronized into SixEra at this checkpoint, not a merged upstream release.

## Implementation

- `src/Kernel/AccessStats.h/.cpp`: thread-safe run-scoped counters, 64 KiB source-range buckets, exact/source-span/address-only attribution and snapshot/report formatting.
- `src/Kernel/StorageShims.cpp`: time and count DirectStorage file reads and explicit memory-source operations; retain title-relative paths; register file-backed destination ranges after successful uncompressed reads and transformed source spans after zlib inflation.
- `src/Kernel/MemoryShims.cpp`: invalidate provenance when tracked allocations are released/decommitted or physical-page mappings are replaced.
- `src/App/RunReport.cpp`: reset counters at run start and atomically write `access.txt` alongside the existing report.
- Synthetic Catch2 tests cover repeated file ranges, exact source correlation, transformed source spans, provenance propagation, stale-origin invalidation and run-report output.
- `docs/ACCESS-TELEMETRY.md` defines scope and data handling.

## Measurement semantics

1. **File read:** the DirectStorage request's source file, offset, successfully read bytes and time spent in the source-read operation.
2. **Memory-source read:** explicit DirectStorage requests with a memory source. If that address is within a tracked destination range, its source file and offset are recovered; otherwise it is address-only.
3. **Exact provenance:** uncompressed one-to-one copies only.
4. **Approximate provenance:** decompressed or size-changing output maps to the source span, not a false exact byte mapping.
5. **Unknown provenance:** preserved as address-only rather than silently discarded or guessed.

The counters do not see arbitrary CPU loads/stores or GPU shader memory reads, and do not represent all Win32/C runtime file I/O. OS-level ETW/WPA collection is a separate measurement source. No hardware, title compatibility, or performance result is claimed.

## Privacy and repository policy

The report contains potentially sensitive title filenames, offsets, request counts and timings, but no payload bytes. Real reports remain in the local title-data report directory. They must not be committed, placed in GitHub Actions artifacts, added to PRs/issues, or uploaded to public file sharing. Synthetic fixtures only in CI.

## Next validation steps

1. Wait for exact-head OpenEra PR #26 CI to complete and fix any compile, format, static-analysis or test issues there first.
2. Run SixEra exact-head CI against the integration PR base; confirm no conflicts with PR #1's branch.
3. Review the full diff and ensure only code, synthetic tests and documentation changed.
4. Once stable, add a versioned export/import contract for repack.upload. Do not change game archive layouts or enable prefetch/repacking policy from unqualified statistics.
5. For actual device performance, collect ETW/device telemetry separately and compare cold/warm runs by storage medium.

## Source provenance

SixEra's telemetry implementation is adapted from HelaFaye/OpenEra PR #26, source head `8786979ec3f6e60ad7427968e8b329d3e2317b77`, with the matching module, CMake, DirectStorage, memory-shim and run-report paths listed above. This port is not sourced from the private VIctory submodule. Revalidate against the final OpenEra merge result if PR #26 changes during review.


## Exact-head validation checkpoint

- SixEra PR #13 current head: `2aea6f3cc062681336796fad5e8f73fad686ddb8`; exact-head workflow [#50885720225](https://github.com/HelaFaye/SixEra/actions/runs/50885720225) is queued. Earlier runs #50884207198 and #50885073776 are superseded and must not be used to claim current validation.
- OpenEra PR #26 synchronized source head: `8786979ec3f6e60ad7427968e8b329d3e2317b77`; exact-head workflow [#50885655114](https://github.com/HelaFaye/OpenEra/actions/runs/50885655114) is in progress.
- Exact-head CI must pass build/test, clang-format/clang-tidy and compatibility-doc jobs before either PR is considered ready. No local Windows compiler run has been performed.
- SixEra source corrections were copied from the OpenEra branch only after verifying the relevant initial baseline files matched the OpenEra source. The port remains derived from OpenEra's generic C++ base, not private VIctory code.
