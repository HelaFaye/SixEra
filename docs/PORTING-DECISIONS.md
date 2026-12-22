# SixEra porting decisions and provenance

Last updated: 2026-12-21

## Source roles

| Source | Exact revision | Role in SixEra | Boundary |
|---|---|---|---|
| HelaFaye/OpenEra | `4512c123b1c4330e91daa361ebd2cc5c04b63573` | Native C++20 base and primary product architecture | OpenEra's original CONTRIBUTING applies to OpenEra only and remains unchanged. |
| HelaFaye/Belobug-HUD-Audit-Handoff | `8f27949d74de1da2caf8aa597fdcd328b85ea906` | Full VIctory feature reference, pinned as submodule `vendor/VIctory` | Private repository; access required. Workspace declares GPL-3.0-or-later. Preserve all source notices. |
| Marvisak/VIctory, fxceless, DexNom and other credited contributors | Exact source commits are recorded in the pinned repository history and per-feature records | Upstream code provenance | Preserve upstream credits, commit attribution and licence for each file/port. |

## Core decision

SixEra is not a conservative general-purpose subset and is not a second engine launcher. Its target is the VIctory feature set implemented on OpenEra's C++ foundation. All general platform features and GTA VI-specific optimizations are in scope for parity. VIctory is kept as an immutable source reference while the native C++ modules are ported and tested.

## Feature disposition

| VIctory feature family | SixEra disposition |
|---|---|
| Loader, PE inspection, profiling, module loading, crash reporter, TLS/unwind | Port complete capability parity into the native C++ loader; preserve OpenEra implementation where stronger and add parity tests. |
| HLE/runtime services: kernel, memory, files, storage/DirectStorage, XMem, GameInput, audio, Gaming Runtime, async | Full parity; adapt each module into OpenEra shim boundaries. |
| D3D12 backend, D3D12.X objects, queue/list lifecycle, descriptors, memory, texture/sparse paths | Full parity; native C++ port, with explicit fences/ownership/lifetime tests. |
| Thin recording, parallel list translation, async submit/joined preparation | Port as first-class performance features; preserve ordering and bounded workers. |
| Write guards, descriptor journal/mirroring, shader-write landing/relay, card-side steps | Port full semantics; compare with OpenEra memory/physical-memory/GPU-address maps. |
| Shader IR/SSA, flow structuring, EXEC/wave semantics, descriptor-resource tracing, DXIL emitter, shader/pipeline cache and warm-up | Full parity; preserve shader correctness tests and add independent synthetic fixtures. |
| GTA build profiles, Series S/X options, output sizing, renderer patch switches, frame interval, ambient settling, texture streaming | Port all licensed feature behaviour into isolated profile/config controls. Never use source defaults without measurement. |
| GTA keyboard/mouse and controller mapping | Port, then validate against GTA VI specifically; the source documents a GTA V-style preset, which must not be assumed correct for VI. |
| Ray tracing/BVH/indirect lighting and visual workarounds | Port licensed source implementation with attribution, optional switch and known limitations; do not claim correctness until actual-title tests. |
| FSR/FidelityFX integration | Port bridge and capability logic; SDK binaries remain external unless redistribution rights are verified. |
| Frame capture/replay, pass timing, shader variants, diagnostics and HUD | Full parity; synthetic CI only, real title traces outside Git. |
| Run-scoped DirectStorage file-offset and memory-origin access telemetry | Adapt generic OpenEra telemetry at PR #26 source head `f78695cbd3b683765dc5501cc2ca82b79a7911ef`; this port is OpenEra-derived, not VIctory-derived. See `docs/ACCESS-TELEMETRY.md`; synthetic tests only. |
| Asset-policy guard, runtime path guard, hooks and CLI workflows | Adapt into SixEra's native repository and C++/PowerShell conventions. |

## Explicit exclusions / blockers

- The Belobug asset policy says its 77,982-byte `bcpack-tables.bin` is not covered by that repository's licence. Do not copy or distribute it and do not link it into a SixEra binary without a separate written licence/permission. A replacement must be lawfully sourced and independently validated.
- Do not redistribute the game's executable, package data, models, textures, sounds, video, text, shader dumps, screenshots, memory dumps or other proprietary assets.
- No proprietary GDK headers, samples, libraries, SDK dumps, console firmware, certificates, keys or Microsoft system binaries.
- Third-party libraries and assets bundled or referenced by the VIctory tree require separate licence/provenance review before copying into the native SixEra distribution.
- Runtime SDK/DLL files for FidelityFX/FSR stay external unless redistribution is explicitly licensed.

## OpenEra backport rule

**Only changes that independently comply with OpenEra's original `CONTRIBUTING.md` may be backported.** Each proposed backport requires a separate review of source admissibility, clean-room evidence, behavior/layout provenance, retained attribution and notices, regression tests, and all applicable OpenEra CI gates. GPL compatibility alone does not establish eligibility. If a change's compliance cannot be demonstrated, it remains SixEra-only or is omitted.

## Port record template

For every subsystem port, record:
- source repo + immutable commit + paths;
- file-level original author/notices/licence;
- destination C++ files and architecture adaptation;
- differences in threading, ownership, synchronization, errors and persistence;
- tests added and exact CI run;
- actual-title/driver/hardware benchmark evidence or explicit "not run".

## D3D12 descriptor integration decisions (2026-12-19 review)

These are integration constraints derived from the public D3D12 contract, not permission to copy undocumented console layouts from another project.

- Descriptor handles identify opaque driver-defined descriptors. Never dereference handles or inspect/serialize descriptor bytes. A handle does not retain its descriptor heap, and descriptor contents do not retain the referenced resource for the application; SixEra must own those lifetimes.
- CPU-timeline `CopyDescriptors` range totals must match, while source and destination range segmentation can differ. Null range-size pointers mean one descriptor per range. Heap types must match, and source ranges must be from non-shader-visible heaps.
- CPU descriptor copies whose source and destination ranges overlap are invalid and have undefined results. They are not memmove operations. Reject overlap before tracker or metadata publication. Reject malformed bounds and conflicting destination writes without partially changing tracker state.
- CPU descriptor APIs are free-threaded only when accesses do not conflict. Synchronize CPU writes with in-flight GPU reads of the same descriptor locations using the appropriate queue/fence model. Multi-queue use requires completion of every relevant queue.
- `SetDescriptorHeaps` replaces all previously bound heaps. Descriptor-table state is undefined after a heap change until rebound. Track heap identity and root-table bindings with the root signature's range and volatility semantics.
- The current SixEra console shim's mapped write methods include SRV/UAV/RTV/DSV/sampler. CBV mapping is not present in the inspected slot table and remains an explicit evidence-driven audit item. Do not invent a console-only vtable slot.
- GPU-timeline descriptor copying is separate from the currently mapped CPU device-copy methods. Check SDK/device-interface availability and record its status separately.
- `DescriptorDirtySet::Take()` exchanges words individually, and `DescriptorRecordTable::Get()` reads only the atomic key. The runtime owner must use guarded per-slot state and a documented publication/drain protocol; neither primitive provides a heap-wide coherent snapshot.

Public references:
- [Direct3D 12 Resource Binding Functional Specification](https://microsoft.github.io/DirectX-Specs/d3d/ResourceBinding.html)
- [ID3D12Device::CopyDescriptors](https://learn.microsoft.com/en-us/windows/win32/api/d3d12/nf-d3d12-id3d12device-copydescriptors)
- [ID3D12Device::CopyDescriptorsSimple](https://learn.microsoft.com/en-us/windows/win32/api/d3d12/nf-d3d12-id3d12device-copydescriptorssimple)
- [ID3D12GraphicsCommandList::SetDescriptorHeaps](https://learn.microsoft.com/en-us/windows/win32/api/d3d12/nf-d3d12-id3d12graphicscommandlist-setdescriptorheaps)
- [Creating Descriptor Heaps](https://learn.microsoft.com/en-us/windows/win32/direct3d12/creating-descriptor-heaps)

### Descriptor API integration status — 2026-12-19

The PR #5 successor extends existing SixEra D3D12 stand-in methods for mapped SRV/UAV/RTV/DSV/sampler writes and CPU descriptor copies. API operations and generation publication share tracker access transactions; multi-range copies preserve independent source/destination segmentation and reject overlapping source/destination slot sets before native execution. The tracker stores resource ownership/version metadata, not opaque descriptor memory bytes. Full descriptor mirror population, CBV support if independently verified, direct title-memory write-watch, root-table capture and queue/fence retirement remain unimplemented. No OpenEra backport is implied.

### Descriptor API integration checkpoint — 2026-12-19

PR #5 at `b4fb617c3586d78b19f661a7f8830af18f6770f2` now tracks native heap lifetime and mapped API descriptor writes/copies through existing SixEra stand-in entry points. Native writes/copies are serialized with metadata publication; the tracker records generation and resource lifetime metadata without inspecting descriptor bytes. CPU copy range expansion follows the documented D3D12 contract and rejects overlapping source/destination ranges. Exact-head [workflow #50548904528](https://github.com/HelaFaye/SixEra/actions/runs/50548904528) is in_progress/pending. Build and test (MSVC + Core Check): completed/failure; Build and test (Clang-CL): in_progress; clang-format and clang-tidy: completed/failure; Compatibility docs: completed/success CBV remains explicitly unaudited/unmapped in the observed console slot table; direct title-memory writes and full root-table semantics remain separate evidence-driven gates. No OpenEra backport is implied.

## Descriptor write-watch evidence — 2026-12-20

Draft SixEra PR #5 is at [`32bf77c5fd64b5e2f551f525527d33463c9f06dd`](https://github.com/HelaFaye/SixEra/commit/32bf77c5fd64b5e2f551f525527d33463c9f06dd), stacked on the PR #3 descriptor record-table head. The native descriptor path now includes mapped API writes/copies, root-signature/table capture, static/volatile descriptor-generation validation, move-only multi-heap leases and write-watch observation for direct writes into translated title descriptor allocations. The write-watch probe is per allocation; pre-submit lease preparation polls/resets each referenced heap; XMem get/reset write-watch shims also notify the tracker. Dirty pages conservatively invalidate all intersecting slots; a dirty write reported against an active lease poisons that heap. Unwatchable translated allocations fail closed.

The observer does not inspect, decode or populate native desktop descriptor bytes. OS page granularity may invalidate neighboring descriptor slots, and write-watch does not prevent CPU writes racing after a poll. Root-signature `DATA_*` resource-data semantics remain unenforced. The lease is not connected to the common queue execute/signal path, so queue/fence attachment, retirement and quarantine remain Engineer 2 work. This is not complete descriptor parity and is not GTA VI runtime qualification.

Exact-head [workflow #50563798306](https://github.com/HelaFaye/SixEra/actions/runs/50563798306) is queued; no green result is claimed until all required jobs pass. No OpenEra backport is implied.

<!-- current-descriptor-handoff:2768f62cd263d9ca481f3dbfe220510fd1a774c9 -->
### Descriptor write-watch and lease decision — current checkpoint 2768f62cd263d9ca481f3dbfe220510fd1a774c9

Keep write-watch as a conservative invalidation signal only. Probe each title-provided descriptor allocation; do not infer `MEM_WRITE_WATCH` from the XALLOC callback or allocation attributes. If the allocation cannot be observed, reject submission for that heap. Dirty OS pages invalidate every intersecting descriptor slot; if a slot is pinned, poison the heap. Page granularity can conservatively invalidate neighboring descriptors.

Do not read or guess undocumented descriptor-byte layouts. The current tracker stores generations and opaque resource-lifetime references; it is not a populated native descriptor-byte mirror. Do not claim write-watch prevents a raw CPU write racing after the poll. A separate synchronization/ownership contract is needed before treating a prepared lease as atomic against title CPU writes.

Root-signature descriptor flags are retained and static descriptor generations are validated; resource-data `DATA_*` promises are not yet enforced. Direct heap indexing remains rejected. Queue/fence attachment is not implemented. PR #5 exact-head run #50564569532 has Clang-CL and compatibility docs passing, with MSVC/Core Check and clang-tidy failing; see the current Engineer 1 handoff. No OpenEra backport is implied.


## Run-scoped access telemetry provenance — 2026-12-21

**Source:** HelaFaye/OpenEra, PR [#26](https://github.com/HelaFaye/OpenEra/pull/26), source branch checkpoint `5b7140b8f394e4cc27527777a550f56344e127ca` (draft/unmerged at the time of this port). The source implementation is in `src/Kernel/AccessStats.h/.cpp` and `tests/AccessStatsTests.cpp`; integration points are `src/Kernel/StorageShims.cpp`, `src/Kernel/MemoryShims.cpp`, `src/App/RunReport.cpp`, and their CMake/test lists.

**SixEra destinations:** same native C++ paths plus `docs/ACCESS-TELEMETRY.md` and `docs/HANDOFF-ACCESS-TELEMETRY-2026-12-21.md`.

**Provenance and licence:** this is a generic extension of the OpenEra C++ base (GPL-3.0), not a port from the pinned private VIctory source. Keep OpenEra attribution and licence notices as applicable. No VIctory-only title logic, game assets, captures, memory dumps, private API layouts or proprietary data are introduced. The source PR is not merged yet; revalidate this port against the final OpenEra reviewed revision if that source changes.

**Semantic adaptation:** SixEra retains the source module's 64 KiB aggregation, source path/offset counters, exact one-to-one provenance, approximate transformed source spans, and address-only unknowns. SixEra run reports use the inherited report-directory mechanism. The feature is measurement-only: it does not yet implement repacking, prefetch, automatic layout changes, or general CPU/GPU load sampling.

**Validation:** synthetic unit and report tests are included. CI and formatting results are pending exact-head runs. No real title run, storage-medium comparison or performance claim is made.


## DirectStorage telemetry and future access profiling checkpoint — 2026-12-21

**Generic source:** OpenEra PR [#26](https://github.com/HelaFaye/OpenEra/pull/26), draft/unmerged branch checkpoint `5b7140b8f394e4cc27527777a550f56344e127ca`. SixEra PR [#13](https://github.com/HelaFaye/SixEra/pull/13) is at `9ef707da66ac2f81fdec9b4c7e495fe9ed3122e4`. Exact-head workflows are pending: OpenEra [#50892077383](https://github.com/HelaFaye/OpenEra/actions/runs/50892077383), SixEra [#50892108782](https://github.com/HelaFaye/SixEra/actions/runs/50892108782). Previous branch heads and CI runs are superseded; do not use them as current provenance.

**Current scope:** DirectStorage file-source and explicit memory-source events only; default-off opt-in; 64 KiB exact file-range buckets; exact one-to-one provenance; transformed source spans retain starting offset plus complete extent; unknown remains address-only; mappings invalidate on release/decommit/remap. No arbitrary CPU load/store counts, GPU shader loads, general OS file I/O, repack rewrite, or prefetch.

**Second-stage decision:** keep CPU consumption profiling in a separate FEX workstream. FEX's IR distinguishes guest LoadMem/StoreMem operations from context-state loads/stores and provides an IR Pass/PassManager seam. A dedicated SixEra FEX patch can test sampled guest PC/address/width/read-write instrumentation with per-thread bounded buffers; all guest-memory op variants (scalar, pair, TSO, masked and gather/vector) must be included. Start sampled, opt-in, and disclose sample probability and overhead. FEX references: [IR documentation](https://github.com/FEX-Emu/FEX/blob/986fd6949b3c46853e5f9ad18836029a9ea87580/FEXCore/docs/IR.md) and [PassManager](https://github.com/FEX-Emu/FEX/blob/5d3bcec8bc6427eaddf47a28dc9ee1bbff771789/FEXCore/Source/Interface/IR/PassManager.cpp).

**GPU decision:** descriptors, resource barriers and queue fences demonstrate resource binding/use ordering, not actual shader reads. Actual GPU profiling needs shader-side instrumentation and bounded fence-safe counter readback. Start with one selected storage-buffer path; texture offsets need a proven tiled-layout mapping. Keep GPU events distinct from CPU and DirectStorage events.

**No false precision:** only join CPU/GPU events to source file ranges when address coverage is fully inside a tracked origin. Preserve exact/source-span/address-only. Sampled values are not exact counts. Do not automatically alter repack layouts or enable prefetch from unqualified data.

## Verified telemetry checkpoint and PengVIn boundary — 2026-12-21

SixEra PR #13 is at 10bf61a6e7ce1b6af9d3c39b9de37be5a40bb5a2 (docs follow-up), and OpenEra PR #26 source is at 5b7140b8f394e4cc27527777a550f56344e127ca. The source code parity check at SixEra 9ef707d and OpenEra 5b7140b verified 16/16 implementation, integration, CMake and test files byte-identical. The latest exact-head SixEra documentation workflow is #50892316923 (queued); OpenEra exact-head workflow #50892077383 is in progress. SixEra PR #12 PresentX ABI/source-retirement passed all four gates on exact head 3ae3aca in run #50890157582.

The DirectStorage option is opt-in/default-off and one-shot: SetNextRunAccessStats sets the next report's state, StartRunReport consumes and clears it atomically, FinishRunReport disables it. Do not conflate this source telemetry with the separate proposed FEX guest-memory sampler or GPU shader instrumentation.

PengVIn Radicle identity rad:z2K8fticzSEZb5PF9YDFk2GHY3V3b was reviewed at revision bd66bedcb0c35edd55cee7e90a3a0a9e207dce47. Its GPL-3.0-or-later license, Linux/AVX2/RDNA 2/3/4 target and mixed third-party assets make it reference-only here. Transfer only the patterns of opt-in boundary probes, probe/profile separation, fail-closed coverage checks and explicit host/device residency accounting. No PengVIn code or assets were copied. The local clone was blocked by DNS resolution for iris.radicle.network.

## Latest exact-head parity and validation checkpoint — 2026-12-21

- SixEra PR #13 branch head before this handoff refresh: 2cb4dda783daabbab920f364dc3fab2f6ba32843. Exact-head workflow [#50892640503](https://github.com/HelaFaye/SixEra/actions/runs/50892640503) is queued.
- OpenEra PR #26 source head: e4b0196b787538d3de67cb2b47d9aa7ba226fb43. Exact-head workflow [#50892534873](https://github.com/HelaFaye/OpenEra/actions/runs/50892534873) is queued.
- At those exact refs, all 16 telemetry implementation, app/config/report, memory/storage shim, CMake and test files have identical content and identical Git blob SHAs. The source branch is still draft/unmerged; exact-head CI is still required.
- The one-shot access-stats launch option leaves StartRunReport's original public signature unchanged: ReportScope sets the next-run flag, StartRunReport consumes and clears it atomically, and FinishRunReport turns collection off.
- SixEra PR #12 PresentX ABI and source-retirement head 3ae3aca029c393c59d7392efae1939abb160bdc2 passed its four exact-head CI gates in [#50890157582](https://github.com/HelaFaye/SixEra/actions/runs/50890157582). It remains draft pending review and runtime scope.
- PengVIn was reviewed at Radicle revision bd66bedcb0c35edd55cee7e90a3a0a9e207dce47. GPL-3.0-or-later and Linux/AVX2/RDNA2/3/4 assumptions make it reference-only for RK3588 ARM64 + MI50 gfx906. No code or assets were copied. The requested direct clone failed because iris.radicle.network did not resolve in this environment.

## PengVIn licensing and platform decision

PengVIn's Radicle identity rad:z2K8fticzSEZb5PF9YDFk2GHY3V3b was reviewed at revision bd66bedcb0c35edd55cee7e90a3a0a9e207dce47. Its GPL-3.0-or-later workspace and stated Linux + AVX2 + AMD RDNA 2/3/4 target make it unsuitable as a direct backend for the ARM64 RK3588 + gfx906 MI50 platform. Use only architectural ideas: optional low-overhead boundary probes, separate profile storage, completeness gates before resource reclamation, and explicit host/card residency accounting. No PengVIn source/assets were copied; clone DNS resolution failed in this environment.


## DirectStorage access-profile v1 — 2026-12-21

OpenEra PR #26 and SixEra PR #13 now emit access.txt plus versioned access.json. The JSON contains all stored ranges and redacts process virtual addresses; the text report remains capped at 128 rows and can expose raw addresses. Both stay local-only by default. Current producer metadata and source fingerprints remain null where not measured. The repack.upload PR #1 establishes the interchange and policy contract only; no importer or profile-guided repack is implemented. Exact-head CI for source heads 7c9ec605 and fcd3f704 was queued at this checkpoint. Both PRs remain draft. The seven shared core/report/test files were confirmed byte-identical; the per-repository CMake producer label is intentionally different.

## Final access-profile snapshot and inspection boundary — 2026-12-21

Final report ordering: disable the DirectStorage collector under its recording mutex before taking the final access.txt/access.json snapshot. This drains in-flight recording, rejects subsequent worker events, and keeps a separate per-run flag for emitting the frozen reports after disable. Regression tests assert post-finish calls cannot mutate either file.

Validation: SixEra PR #13 head 6a53d6cfa0d228358546c62fed25c886b227069c passed 4/4 in [#50912372479](https://github.com/HelaFaye/SixEra/actions/runs/50912372479). Current head 29261df222bf9550df9a5f4c53d666872a750d8e adds the Windows interior-address release regression; exact-head run [#50913663239](https://github.com/HelaFaye/SixEra/actions/runs/50913663239) is queued.

vicerpf draft PR #6 is a separate read-only v1 sidecar inspector. It validates schema and reports coverage/provenance with sanitized output; it does not open archives or map offsets. Source path alone is insufficient: null source size/SHA-256 blocks identity verification. repack.upload requires complete coverage and independently verified source identity before any later mapping/planning.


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
