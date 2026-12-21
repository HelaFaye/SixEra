# Access telemetry implementation handoff — 2026-12-21

## Objective

Add run-scoped file-offset and memory-origin statistics to both OpenEra and SixEra without confusing DirectStorage source activity with arbitrary CPU/GPU memory traffic. Make the report format suitable for later import into repack.upload and for conservative runtime-loading experiments.

## Repository state

- OpenEra PR [#26](https://github.com/HelaFaye/OpenEra/pull/26), draft, branch `feat/access-telemetry-20261221`, source head `29a5e601a6ced93a2ae54cf0db525ed254c50775`.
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

- SixEra PR #13 current head: `0571bc29848b7827b7af2ddf66c7183b60882178`; exact-head workflow [#50886524899](https://github.com/HelaFaye/SixEra/actions/runs/50885720225) is pending. Earlier runs #50884207198 and #50885073776 are superseded and must not be used to claim current validation.
- OpenEra PR #26 synchronized source head: `8786979ec3f6e60ad7427968e8b329d3e2317b77`; exact-head workflow [#50886506141](https://github.com/HelaFaye/OpenEra/actions/runs/50885655114) is pending.
- Exact-head CI must pass build/test, clang-format/clang-tidy and compatibility-doc jobs before either PR is considered ready. No local Windows compiler run has been performed.
- SixEra source corrections were copied from the OpenEra branch only after verifying the relevant initial baseline files matched the OpenEra source. The port remains derived from OpenEra's generic C++ base, not private VIctory code.

## Current exact-head checkpoint — 2026-12-21 (supersedes earlier checkpoint above)

- SixEra PR [#13](https://github.com/HelaFaye/SixEra/pull/13) is currently at 99db0b8d53565d5fd2b598a67506aca4b8d06f70, branch feat/access-telemetry-20261221, based on integration/victory-full-port-20261219 at 871f128bd08df03de05add0f0ffb5b2a8eb3d6ba. Exact-head workflow [#50891049608](https://github.com/HelaFaye/SixEra/actions/runs/50891049608) is queued.
- OpenEra PR [#26](https://github.com/HelaFaye/OpenEra) is currently at source head 1171c569a5c047dacbd3c74555be87212fd00129, branch feat/access-telemetry-20261221, draft/unmerged. Exact-head workflow [#50891018978](https://github.com/HelaFaye/OpenEra/actions/runs/50891018978) is queued.
- Both branches independently applied the same StartRunReport declaration formatting correction. The prior OpenEra/SixEra formatting failures and cancelled workflows refer to superseded commits. Do not treat them as failures of these exact heads or as passes.
- Earlier comparisons verified matching kernel implementation, tests, app/config/report integration and transformed-source extent semantics. Recompare at the latest exact heads before final port acceptance.
- PR #13 remains draft until both current exact-head CI matrices pass. No title run, generic CPU/GPU memory profiler, hardware qualification, performance claim, repack transformation or prefetch behavior is included.

## Second-stage profiling design — 2026-12-21

The next step after source acquisition telemetry is not to broaden DirectStorage counters beyond their API boundary. Keep actual consumption separate:

- **CPU:** proposed opt-in FEX instrumentation around guest memory IR operations. FEX's IR explicitly separates guest memory from CPU context state and its pass manager supports custom IR passes. Audit scalar, pair, TSO, masked and gather forms. Use per-thread bounded records/sampling, guest-PC/address/width/read-write metadata, and the existing file-origin map; distinguish sampled from exact counts. A fork/patch is required; current FEX does not supply this per-access feature.
- **GPU:** proposed shader-side instrumentation in the selected translated shader backend. Existing descriptor and queue tracking proves resource binding/lifetime, not shader memory reads. A first GPU prototype should instrument a selected storage-buffer path with bounded per-dispatch counters and fence-safe readback; textures need a verified tiling/format mapping before reporting archive-byte offsets.
- **Profile joining:** version records with title/build, workload, scene, cold/warm cache, storage medium, hardware/driver and sample rate. Join only where provenance supports it; keep reports local-only and use comparable runs before deriving repack priority.

References: [FEX IR](https://github.com/FEX-Emu/FEX/blob/986fd6949b3c46853e5f9ad18836029a9ea87580/FEXCore/docs/IR.md), [FEX IR pass manager](https://github.com/FEX-Emu/FEX/blob/5d3bcec8bc6427eaddf47a28dc9ee1bbff771789/FEXCore/Source/Interface/IR/PassManager.cpp), [FEX profiler interface](https://github.com/FEX-Emu/FEX/blob/b13e348551369b0ed70d17936912ed01eaa5013b/FEXCore/include/FEXCore/Utils/Profiler.h). These are architectural references; no FEX or shader instrumentation has been implemented or qualified.
