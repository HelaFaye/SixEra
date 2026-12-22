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


## Current exact-head checkpoint — 2026-12-21

- SixEra PR [#13](https://github.com/HelaFaye/SixEra/pull/13) is at `9ef707da66ac2f81fdec9b4c7e495fe9ed3122e4`, branch `feat/access-telemetry-20261221`, based on `integration/victory-full-port-20261219` at `871f128bd08df03de05add0f0ffb5b2a8eb3d6ba`. Exact-head workflow [#50892108782](https://github.com/HelaFaye/SixEra/actions/runs/50892108782) is queued.
- OpenEra PR [#26](https://github.com/HelaFaye/OpenEra/pull/26) source branch head is `5b7140b8f394e4cc27527777a550f56344e127ca`, draft/unmerged. Exact-head workflow [#50892077383](https://github.com/HelaFaye/OpenEra/actions/runs/50892077383) is pending.
- The run-report API remains unchanged. The launch scope sets the one-shot `SetNextRunAccessStats(bool)` option; `StartRunReport` consumes and resets it. The user setting `diagnostics.access_stats` defaults to false.
- The latest port includes opt-in collection, range `ExtentBytes`, allocation-wide invalidation for release, transformed extent tests and local-only report documentation. The branches are mergeable but not yet CI-qualified.
- CI must pass MSVC/Core Check, Clang-CL build/test, clang-format/clang-tidy, and compatibility docs on these exact heads. No local Windows compiler run has been performed.
- The feature is generic OpenEra-derived instrumentation, not code from the pinned private VIctory submodule; OpenEra's original contribution boundary remains unchanged.

## Second-stage profiling design — 2026-12-21

The next step after source acquisition telemetry is not to broaden DirectStorage counters beyond their API boundary. Keep actual consumption separate:

- **CPU:** proposed opt-in FEX instrumentation around guest memory IR operations. FEX's IR explicitly separates guest memory from CPU context state and its pass manager supports custom IR passes. Audit scalar, pair, TSO, masked and gather forms. Use per-thread bounded records/sampling, guest-PC/address/width/read-write metadata, and the existing file-origin map; distinguish sampled from exact counts. A fork/patch is required; current FEX does not supply this per-access feature.
- **GPU:** proposed shader-side instrumentation in the selected translated shader backend. Existing descriptor and queue tracking proves resource binding/lifetime, not shader memory reads. A first GPU prototype should instrument a selected storage-buffer path with bounded per-dispatch counters and fence-safe readback; textures need a verified tiling/format mapping before reporting archive-byte offsets.
- **Profile joining:** version records with title/build, workload, scene, cold/warm cache, storage medium, hardware/driver and sample rate. Join only where provenance supports it; keep reports local-only and use comparable runs before deriving repack priority.

References: [FEX IR](https://github.com/FEX-Emu/FEX/blob/986fd6949b3c46853e5f9ad18836029a9ea87580/FEXCore/docs/IR.md), [FEX IR pass manager](https://github.com/FEX-Emu/FEX/blob/5d3bcec8bc6427eaddf47a28dc9ee1bbff771789/FEXCore/Source/Interface/IR/PassManager.cpp), [FEX profiler interface](https://github.com/FEX-Emu/FEX/blob/b13e348551369b0ed70d17936912ed01eaa5013b/FEXCore/include/FEXCore/Utils/Profiler.h). These are architectural references; no FEX or shader instrumentation has been implemented or qualified.

## Current verified checkpoint — 2026-12-21, supersedes earlier telemetry status

- SixEra PR #13 current head: 10bf61a6e7ce1b6af9d3c39b9de37be5a40bb5a2. Documentation follow-up exact-head workflow [#50892316923](https://github.com/HelaFaye/SixEra/actions/runs/50892316923) is queued. Prior code-head workflow [#50892108782](https://github.com/HelaFaye/SixEra/actions/runs/50892108782) is for the immediately preceding code head and must not be described as validating 10bf61a unless the current workflow passes.
- OpenEra PR #26 source head: 5b7140b8f394e4cc27527777a550f56344e127ca. Exact-head workflow [#50892077383](https://github.com/HelaFaye/OpenEra/actions/runs/50892077383) is in progress.
- Current comparison at SixEra 9ef707da66ac2f81fdec9b4c7e495fe9ed3122e4 and OpenEra 5b7140b8f394e4cc27527777a550f56344e127ca verified all 16 implementation, integration, CMake and test files byte-identical. The SixEra 10bf61a head adds documentation follow-ups after that code parity check.
- The run-scoped option is now one-shot: the launcher calls SetNextRunAccessStats, StartRunReport atomically consumes and clears the flag, default false, and FinishRunReport disables collection. The original StartRunReport function signature remains unchanged.
- Separate graphics milestone: SixEra PR #12 PresentX plane ABI/source-retirement branch at 3ae3aca029c393c59d7392efae1939abb160bdc2 passed all four exact-head gates in [#50890157582](https://github.com/HelaFaye/SixEra/actions/runs/50890157582). It remains draft pending review/runtime scope; no live title or real GPU qualification is claimed.
- Earlier failed/cancelled telemetry workflows refer to superseded heads. Keep PR #13 and OpenEra PR #26 draft until their current exact-head matrices pass.

## PengVIn provenance and adaptation note

The Radicle project rad:z2K8fticzSEZb5PF9YDFk2GHY3V3b (reviewed at revision bd66bedcb0c35edd55cee7e90a3a0a9e207dce47) is GPL-3.0-or-later and targets Linux + AVX2 + AMD RDNA 2/3/4. It is not compatible as a direct renderer/backend for the RK3588 ARM64 + MI50 gfx906 target. The useful patterns for SixEra are optional boundary probes, separate profile recording, fail-closed resource reclamation when observation coverage is incomplete, and explicit host/card residency accounting. No code or assets were copied. A local git clone did not succeed because the iris.radicle.network hostname did not resolve in this environment.

## Latest exact-head parity and validation checkpoint — 2026-12-21

- SixEra PR #13 branch head before this handoff refresh: 2cb4dda783daabbab920f364dc3fab2f6ba32843. Exact-head workflow [#50892640503](https://github.com/HelaFaye/SixEra/actions/runs/50892640503) is queued.
- OpenEra PR #26 source head: e4b0196b787538d3de67cb2b47d9aa7ba226fb43. Exact-head workflow [#50892534873](https://github.com/HelaFaye/OpenEra/actions/runs/50892534873) is queued.
- At those exact refs, all 16 telemetry implementation, app/config/report, memory/storage shim, CMake and test files have identical content and identical Git blob SHAs. The source branch is still draft/unmerged; exact-head CI is still required.
- The one-shot access-stats launch option leaves StartRunReport's original public signature unchanged: ReportScope sets the next-run flag, StartRunReport consumes and clears it atomically, and FinishRunReport turns collection off.
- SixEra PR #12 PresentX ABI and source-retirement head 3ae3aca029c393c59d7392efae1939abb160bdc2 passed its four exact-head CI gates in [#50890157582](https://github.com/HelaFaye/SixEra/actions/runs/50890157582). It remains draft pending review and runtime scope.
- PengVIn was reviewed at Radicle revision bd66bedcb0c35edd55cee7e90a3a0a9e207dce47. GPL-3.0-or-later and Linux/AVX2/RDNA2/3/4 assumptions make it reference-only for RK3588 ARM64 + MI50 gfx906. No code or assets were copied. The requested direct clone failed because iris.radicle.network did not resolve in this environment.

## PengVIn architecture note

The canonical Radicle project is [PengVIn](https://radicle.network/nodes/iris.radicle.network/rad%3Az2K8fticzSEZb5PF9YDFk2GHY3V3b), reviewed at revision bd66bedcb0c35edd55cee7e90a3a0a9e207dce47. Its workspace declares GPL-3.0-or-later and its README targets Linux, AVX2 and AMD RDNA 2/3/4. This does not directly map to RK3588 ARM64 plus MI50 gfx906. Transfer only the ideas of opt-in boundary probes, separate profile recording, fail-closed reclamation when writer/free coverage is incomplete, and explicit host/device residency accounting. No source or assets were copied; no local clone/build is claimed because the Radicle host did not resolve in the environment.


## Versioned DirectStorage access profile — superseding checkpoint 2026-12-21

Source-code checkpoint before this documentation refresh:
- OpenEra PR #26 source head 7c9ec605a704fcce8e9480bbc053c24925f824bb; exact-head workflow #50901041611 was queued.
- SixEra PR #13 source head fcd3f7041280bbd147194e48226d4055585d0ace; exact-head workflow #50901052178 was queued.
- Both PRs remain draft/open and unmerged. SixEra remains stacked on integration/victory-full-port-20261219.

The shared runtime and dedicated test files AccessStats.h/.cpp, StorageShims.cpp, MemoryShims.cpp, RunReport.cpp, AccessStatsTests.cpp, and RunReportTests.cpp were checked byte-identical at these source refs. The only intended build divergence is the CMake producer label, OpenEra versus SixEra. SixEra retains its own porting and handoff documentation.

The run report now writes both access.txt and access.json. The text view is capped at 128 request-ranked ranges and reports shown, total, and omitted counts; address-only rows retain a raw process virtual address for local diagnosis. The JSON sidecar uses repack.upload/access-profile version 1, exports every stored range, preserves exact/source-span/address-only precision, includes range_count and dropped_event_count, marks collection incomplete when events were dropped, and redacts raw process addresses.

Producer revision, timestamps, title/build/workload identity, cache state, storage-device details, source file size, and SHA-256 remain null or unknown because the collector does not measure them. Title-relative paths, offsets, access frequency and timing are still sensitive; keep both reports local by default. JSON does not make a profile safe to upload.

Coverage remains DirectStorage file-source reads and explicit memory-source operations routed through the shim, with tracked memory-to-file provenance. It does not count arbitrary CPU loads/stores, shader/GPU reads, cache hits/misses, or all Win32/C-runtime file I/O. Durations are source-read/copy time inside the worker, not device service latency; one operation duration may be repeated across touched buckets. No archive mapper, repack planner, runtime warm-up, prefetch, or automatic repack exists in this SixEra PR. vicerpf draft PR #6 adds a separate read-only v1 profile inspector; it does not map offsets or modify archives.

The original OpenEra CONTRIBUTING.md was rechecked: it imposes clean-room and source-provenance restrictions but contains no AI/LLM-generated-code prohibition. The OpenEra PR uses existing OpenEra shim interfaces and public VirtualQuery documentation; no private VIctory source or proprietary game assets were used. The original file is unchanged.

## Final snapshot lifecycle and current exact-head validation — 2026-12-21

SixEra PR #13 now freezes access telemetry before the final report snapshot. FinishRunReport disables the collector before WriteLocked; the collector mutex drains a recording call already in progress, and later worker calls are ignored. A per-run CollectAccessStats flag allows the human and JSON reports to be written from the frozen snapshot after collection is disabled. RunReportTests.cpp verifies late records cannot alter either file, and AccessStatsTests.cpp verifies snapshots remain readable after disable.

SixEra PR #13 code head 6a53d6cfa0d228358546c62fed25c886b227069c passed all four CI gates in [#50912372479](https://github.com/HelaFaye/SixEra/actions/runs/50912372479). Current PR head 29261df222bf9550df9a5f4c53d666872a750d8e adds a Windows VirtualFree(MEM_RELEASE) regression for provenance tracked at an interior address; exact-head workflow [#50913663239](https://github.com/HelaFaye/SixEra/actions/runs/50913663239) is queued. Do not report the earlier successful run as validation of the later test addition.

Consumer boundary: HelaFaye/vicerpf draft PR #6 adds vicerpf profile inspect. It validates/summarizes v1 and is read-only; it does not open archives or map profile ranges. The current runtime exporter leaves size/SHA-256 null, so source identity is not independently verified. repack.upload policy continues to require complete coverage and verified source fingerprints before mapping or planning.


## Access telemetry synchronization checkpoint — 2026-12-21

Current exact branch state:
- OpenEra PR #26: `4f98966f6df7e8745384b4ac13c1593cbc025a3b`, based on `main`. Exact-head workflow [#50914969359](https://github.com/HelaFaye/OpenEra/actions/runs/50914969359): Compatibility docs and Clang-CL build/test passed; MSVC + Core Check and clang-format/clang-tidy were still running at this checkpoint.
- SixEra PR #13: `ccc8b4eaf3679ffcbe0006cda798a5d7304e0b99`, based on `integration/victory-full-port-20261219`. Exact-head workflow [#50916048517](https://github.com/HelaFaye/SixEra/actions/runs/50916048517) was pending; the preceding run on `2b54746fad86c5964e30f8e3cda66f90bf534cc9` had Compatibility docs passed, with Clang-CL, MSVC/Core Check and clang-tidy still running.
- vicerpf PR #6: `da7a46c924f6a0f80e4266304942dbd7966e050c`. Exact-head workflow [#50915966107](https://github.com/HelaFaye/vicerpf/actions/runs/50915966107) was queued.
- repack.upload PR #1: documentation head `a96c23d4b065b36a66231643908b1cb198630bc4`; source contract and synthetic sample are documented. No runtime importer or archive rewrite is implemented here.

The two telemetry branches now contain the same implementation and regression-test blobs across 16 of 17 shared source/config/test files. The only intentional content difference is `src/Kernel/CMakeLists.txt`, which sets the producer identity to `OpenEra` or `SixEra`. The current code adds full-allocation invalidation for intercepted `VirtualFree(MEM_RELEASE)`, a shim-level interior-destination regression, and final report freezing: collector disable drains the recorder mutex before the final snapshot; a per-run output flag still writes the frozen reports afterward.

The v1 counter contract was clarified from the actual collector aggregation: exact file bytes partition successful file-source bytes; request counts are per touched bucket. Exact memory provenance partitions attributed bytes. Non-exact `source_span` and `address_only` full-extent rows fold each 64 KiB bucket contribution into one record, so their memory request/byte/duration fields can exceed run-level totals. Consumers must not interpret these per-bucket aggregates as unique-operation totals. The read-only vicerpf inspector now accepts this shape with a synthetic multi-bucket test; it remains unable to map offsets because source size and SHA-256 are not currently emitted and no local archive identity is verified.

All profiles and report files remain local-only. CI remains synthetic-only. No automatic upload, warm-up, prefetch, profile-guided repack, general CPU-load sampling, or GPU shader instrumentation is enabled. Keep the PRs draft until the current exact-head jobs pass.


## Full-allocation decommit clarification — 2026-12-21

The latest telemetry code handles both whole-reservation VirtualFree(MEM_RELEASE) and zero-size VirtualFree(MEM_DECOMMIT). The shim captures the full VirtualQuery allocation extent before the operation and invalidates all overlapping provenance after successful decommit/release, including origins registered at interior destinations. Partial decommits continue to invalidate only the requested region. Both OpenEra and SixEra have identical MemoryShims.cpp and FileMemoryShimTests.cpp blobs for the two full-allocation regression tests. Exact-head CI is running on OpenEra caf4579fb2b6bd898e7f8180165ee9cf464890ba (workflow #50916956454) and SixEra 0689027d6c734218a077a0cac3650cda6333f9c3 (workflow #50916970598); keep both draft until their current-head workflows pass.


## In-flight DirectStorage operation drain — 2026-12-21

A separate follow-on branch, `fix/access-stats-drain-operations-20261221`, stacked on the latest PR #13 head `e2d094af6b690cf0501276d38a84c1ac53b6f834`, closes a final-snapshot race not covered by the earlier recorder-mutex test. `StorageShims::Execute` now holds a move-only `AccessStats::OperationScope` across the complete source operation and its post-read provenance registration/copy. `SetEnabled(false)` first rejects new operation scopes, waits for all existing scopes to drain, and only then clears provenance. Existing in-flight scopes retain authority to finish their counter and provenance updates after the enabled flag is cleared; a late unscoped call or a newly attempted scope cannot update the frozen collector.

The synthetic concurrency regression pauses an active operation while finalization starts, verifies the finalizer does not return early, then releases the operation and checks that the file read, file-backed memory origin and correlated memory read are all present. It also checks that a post-freeze operation is rejected. The shared implementation, DirectStorage shim and test blobs are byte-identical with OpenEra. The existing PR #13 base/head and its already-passed exact-head CI are untouched; this is a separate stacked draft pending its own CI. No hardware or real-title profile qualification is claimed.


## Crash-safe same-thread access report finalization — 2026-12-21

The drain barrier now handles the native Windows title-crash path as well as normal launcher-thread finalization. OpenEra/SixEra's title-crash callback may call `FinishRunReport` on a thread that is itself inside `StorageShims::Execute`; waiting for all scopes would self-deadlock. `OperationScope` is now thread-affine and non-movable, and the collector tracks active scopes by originating thread. During finalization it rejects new operations, waits for all other threads to drain, revokes any unfinished scope owned by the finalizing thread, increments the dropped-event count for those scopes, freezes the collector, and only then writes the final snapshot. That crash-path report is deliberately marked incomplete rather than deadlocking or accepting late counter/provenance updates.

Synthetic tests cover both ordinary cross-thread draining and finalization from inside the active operation's own thread. The four shared runtime/test files remain byte-identical between OpenEra and SixEra. The separate vicerpf PR #6 workflow is still running and has not been cancelled or restarted. No FEX guest-memory instrumentation or Linux/ARM-specific implementation is part of this follow-on.


## Lazy scope bookkeeping and run-generation revocation — 2026-12-22

The per-thread active-scope map is allocated lazily inside `BeginOperation()`'s guarded path; this avoids introducing a potentially throwing `std::map` constructor into the collector's `noexcept` initialization path. Each thread-affine scope carries the collector generation in which it was acquired. Finalization increments the generation when it freezes the collector, and re-enabling collection starts a new generation. A scope interrupted by the crash callback therefore remains revoked even after a subsequent run enables collection; it cannot record into the new run. Synthetic coverage verifies both stale-scope rejection after re-enable and successful recording through a newly acquired scope.
