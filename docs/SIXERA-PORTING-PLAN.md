# SixEra porting plan

Last revised: 2026-12-21

## Objective

Make SixEra effectively **VIctory rebuilt on the OpenEra foundation**: retain OpenEra's C++20 Windows x64 runtime and repository lineage, and port the full viable VIctory/Belobug feature set—including GTA VI-specific behaviour and optimizations—into the native SixEra C++ implementation.

This is not limited to general-purpose ideas. Every meaningful VIctory subsystem and GTA VI optimization is in scope for a parity assessment. Each item must end up as one of: ported, adapted, independently implemented with equivalent behaviour, blocked by a concrete technical/licensing reason, or deliberately deprecated with evidence.

## Fixed baselines

- OpenEra base imported into SixEra through commit `99f2075ceb2d66d86c1924bacd3a960df9c348de`, whose second parent is OpenEra `4512c123b1c4330e91daa361ebd2cc5c04b63573`.
- VIctory/Belobug source reference: private submodule `vendor/VIctory`, pinned to `8f27949d74de1da2caf8aa597fdcd328b85ea906`.
- VIctory workspace: Rust 2024, minimum Rust 1.88; source licence declared GPL-3.0-or-later. Retain the root LICENSE and all per-file notices.
- OpenEra base: C++20 / Windows x64 / MSVC + Clang-CL / D3D12, GPL-3.0.
- The VIctory source repo is private. CI agents and engineers must be explicitly authorized to fetch the submodule.

## Product architecture

- SixEra's runnable product is one native C++ implementation rooted in the OpenEra tree.
- VIctory remains a pinned, immutable implementation/reference subtree while features are ported. Do not ship two separate runtimes as the end state.
- Where VIctory already implements a capability that OpenEra lacks or implements less completely, port its behaviour and optimization into SixEra's C++ subsystem with source attribution and tests.
- Where OpenEra is demonstrably more complete or better tested, keep that implementation and port the missing VIctory semantics/optimizations into it.
- Use a subsystem comparison and public API/behaviour contracts; do not force a Rust/C++ one-to-one translation where the ownership or execution model differs.
- SixEra is not an exception to OpenEra policy. **Only backport changes that independently comply with OpenEra's original `CONTRIBUTING.md`**; require a separate clean-room/provenance review and OpenEra verification. GPL compatibility by itself is insufficient.

## Full parity inventory

### Runtime, loader and compatibility
- PE census/inspection, executable preparation, mapping, relocations, imports/exports, delay imports, TLS, unwind/crash reporting, module loading and title start.
- HLE/API modules: kernel/base, memory, virtual file system, storage/DirectStorage, XMem, GameInput, audio, Gaming Runtime/offline services, process/thread/async and all VIctory module families.
- Host pass-through policy, title-local DLL loading, API override precedence, pseudo handles, import diagnostics and safe stub/trap policy.
- GTA VI profile and supported-build identity/selection, including Series X/S profile configuration and per-build runtime options.

### GPU and renderer
- D3D12.X object model and host D3D12 backend, command allocators/lists/queues, barriers, fences, presentation, resource/heap/residency handling, descriptor heaps and shadow/mirror state.
- VIctory thin command-list recording, parallel translation, worker partitioning, async submit preparation, join-parts scheduling and measured thread-count controls.
- Fine-grained descriptor write detection, descriptor journal, memory write guards, page/view lifetime tracking, shader-write relay/landing and AVX2 compare paths.
- GPU-side card-buffer fills/copies, delayed publication, asynchronous texture uploads/copy queue, sparse texture updates, texture-store/cache, GPU-to-CPU texture readback and CPU-visible coherence.
- Indirect dispatch/draw correctness, overflow/remaining-work handling and device-loss diagnosis.

### Shader/compiler/pipeline
- Native shader container/SGD5 parsing, SSA IR, control-flow structuring and EXEC/lane semantics.
- Descriptor/resource tracing, scalar/vector memory accesses, wave operations, helper-lane behaviour, DXIL emission and DXC integration.
- Shader cache/versioning, pipeline cache, warm-up/shader scan commands, worker scheduling, compile diagnostics and replay variant comparison.
- Publicly documented RDNA2 instruction semantics plus VIctory-licensed title shader support; validate independently and retain the exact test provenance.

### Game-specific rendering and input
- GTA VI build profiles, render-target/output-size controls, Series S/X profiles, title renderer patches, command/data-path optimization switches, frame interval, ambient settling, texture streaming and visual workarounds.
- GTA keyboard/mouse mapping, mouse-lock/focus/cursor behaviour and controller mapping; verify against GTA VI rather than assume GTA V mappings are identical.
- VIctory's ray-tracing/BVH and indirect-lighting path, optional activation, AS build/dispatch details, debug controls and known image defects. Port the existing licensed implementation with provenance; do not claim visual correctness without title-run evidence.
- FidelityFX/FSR 4/3 bridge, quality presets and adapter/version capability checks. Runtime SDK DLLs remain external user-supplied files unless redistribution rights are separately confirmed.
- Ambient lighting stand-in, texture residency/demand mips, shader/pipeline warm-up and all measurable renderer patches.

### Diagnostics and product workflow
- CLI commands (run, census, inspect, shaders/translate, warm, replay/record and diagnostics), config, log/report formats, crash reporting, device-removal data and performance HUD.
- Frame record/replay, per-pass timings, shader variant comparison and divergence reporting. Use synthetic traces in CI; title captures remain local.
- Asset policy guard, repository-output-path guard, git hooks and CI policy checks.

## Run-scoped storage and memory-origin profiling

OpenEra's run-report path is extended with a separate DirectStorage access report. SixEra ports the generic implementation and keeps it aligned with OpenEra's clean-room contribution boundary.

- Count DirectStorage file-source reads by title-relative source path and 64 KiB source-offset bucket; track successful bytes and time spent inside the source operation.
- Count explicit DirectStorage memory-source requests. Correlate them to previously tracked file-backed destination ranges when provenance is available.
- Preserve exact offsets only for one-to-one uncompressed copies. Mark decompressed or size-changing output as an approximate source span, and unmapped memory as address-only.
- Invalidate mappings when tracked title memory is released, decommitted or remapped.
- Write local per-run `access.txt` beside the normal run summary; never include real title reports in Git, issues, PRs, public CI or public uploads.
- Make collection opt-in and default-off via diagnostics.access_stats. The launcher sets a one-shot next-run flag; StartRunReport consumes and clears it, and finishing the report disables collection.

These statistics are a future input to repack.upload's measured repack priority and to controlled runtime-prefetch experiments. This implementation does not yet optimize RPF layout, automatically prefetch assets, or tune a storage medium. It also does not count arbitrary CPU loads/stores, GPU shader memory accesses, or every ordinary Win32/C runtime file read. Broader memory access sampling and OS/device-level I/O tracing remain separate instrumentation tasks.


## Follow-on CPU/GPU memory-access profiling — planned, not implemented

The DirectStorage report is the source/provenance layer, not a profiler for arbitrary accesses after data is resident in memory. Keep three measurement layers separate:

1. **Source acquisition (implemented in PR #13, pending exact-head CI):** DirectStorage file reads, explicit memory-source requests, source operation timing, and conservative memory-to-file provenance. This captures only the operations routed through the DirectStorage shim.
2. **Guest CPU loads/stores (proposed FEX work):** instrument FEX's guest-memory IR operations, not its CPU-context/register operations. FEX's current IR documentation distinguishes explicit guest LoadMem/StoreMem-style operations from tracked x86 state; its Pass/PassManager architecture permits a narrowly scoped IR pass. The current tree includes LoadMem, StoreMem, pair/TSO forms and vector masked/gather paths, so an implementation must audit the full guest-memory opcode family rather than only scalar loads. Candidate reference revisions: [FEX IR documentation](https://github.com/FEX-Emu/FEX/blob/986fd6949b3c46853e5f9ad18836029a9ea87580/FEXCore/docs/IR.md), [IR pass manager](https://github.com/FEX-Emu/FEX/blob/5d3bcec8bc6427eaddf47a28dc9ee1bbff771789/FEXCore/Source/Interface/IR/PassManager.cpp), and [FEX profiler interface](https://github.com/FEX-Emu/FEX/blob/b13e348551369b0ed70d17936912ed01eaa5013b/FEXCore/include/FEXCore/Utils/Profiler.h). These are design references only; no FEX patch or per-memory-access feature is claimed.
3. **GPU accesses (separate proposed work):** D3D12 descriptor/resource/queue telemetry identifies submitted resources and lifetimes, not actual shader reads. Exact or sampled shader accesses require instrumentation in the translated shader representation (and a bounded counter/readback path). Texture tiling/swizzle and compression mean shader coordinates cannot be naively treated as linear RPF byte offsets. Begin with resource/descriptor usage and instrument selected buffer ranges only after a concrete backend path is identified.


### PengVIn inspiration review

Reviewed [PengVIn on Radicle](https://radicle.network/nodes/iris.radicle.network/rad%3Az2K8fticzSEZb5PF9YDFk2GHY3V3b), source revision bd66bedcb0c35edd55cee7e90a3a0a9e207dce47. The workspace is GPL-3.0-or-later and targets Linux, AVX2 and AMD RDNA 2/3/4; that is not a direct fit for ARM64 RK3588 + MI50 gfx906/Vega 20. The requested clone could not resolve iris.radicle.network from the engineering environment, so review used the official Radicle node's project and raw-source views; no local checkout or local build is claimed.

Use only the design lessons: opt-in probes at explicit runtime boundaries; separate probe events from persisted run profiles; refuse resource reclamation when writer/free coverage is incomplete; and account host/device texture residency explicitly. Do not copy PengVIn code, shaders, assets, glyph images or RDNA4 budget assumptions. Its workspace GPL and mixed third-party inventory require file-level review before any future source reuse. No PengVIn source or assets were copied into SixEra or OpenEra.

### Proposed CPU instrumentation contract

- Keep collection opt-in and default-off, consistent with diagnostics.access_stats. The disabled path must not allocate event buffers, take per-access locks, or add calls to generated guest code.
- Add a profiling mode distinct from DirectStorage counters: sampled guest memory events versus fully counted events must be labelled differently. Never present weighted samples as exact counts.
- Event identity should include profile schema version, title/build identity, workload/scene label, guest PC (when reliably available), guest virtual address, access width, read/write direction, vector/gather lane information where available, thread/worker identity, sample probability/weight, and provenance precision.
- Prefer per-thread bounded rings or counters with aggregation outside the hot path; avoid a global mutex or formatting/report I/O on each translated memory operation. Drop/overflow counts must be explicit.
- Instrument only guest memory IR operations; exclude FEX context-state operations, translator metadata and host runtime accesses. Validate all scalar, pair, TSO, masked and gather/vector forms. Guest PC attribution must be proven from instruction-boundary metadata; where unavailable, report block-level or address-only attribution rather than inventing a PC.
- Join sampled guest addresses with the existing provenance map only when the complete access range is inside a tracked origin. Report exact, source-span and address-only separately; invalidate mappings on decommit/release/remap as the current DirectStorage layer does.
- Benchmark the disabled path and sampled path independently on ARM64 RK3588. Full event instrumentation can materially perturb the game; sampling/filtering is the initial mode, and any result must disclose sampling rate and overhead.

### Proposed GPU instrumentation contract

- Preserve the current descriptor/queue lifetime work as a resource-level foundation; do not call resource binds or barriers actual shader reads.
- Identify one concrete shader translation path first. Prototype counters for selected storage buffers/resource ranges with per-shader/per-dispatch attribution, a bounded GPU counter buffer, and fence-safe readback. Keep shader instrumentation opt-in.
- Treat images/textures separately: record resource/subresource and logical texel/region where possible; do not claim exact archive byte offsets without a verified mapping through tiling, compression and format layout.
- Validate counters against synthetic shaders with known reads/writes, multiple queues, shader variants, barriers, device removal and readback lifetime. Measure instrumentation overhead before considering a real title run.

### Profile/repack contract and gates

- Store schema version, build identity, scene/workload, storage medium, cold/warm-cache state, hardware/driver, instrumentation mode and sample rate with every run. Keep real title-derived reports local-only.
- Keep acquisition, CPU-consumption and GPU-consumption records distinct and join them only through explicit provenance with a precision label. Unknown mappings remain unknown.
- Compare only equivalent builds/workloads/cache states. A later repack.upload importer may rank hot source ranges and co-access groups, but it must not rewrite archive layout or enable prefetch automatically from a single unqualified run.
- Acceptance gates: deterministic synthetic IR/shader fixtures; zero/near-zero disabled-path overhead demonstrated; bounded buffers and explicit drop counters; complete opcode coverage; address/provenance invalidation tests; exact-versus-sampled semantics; repeated controlled A/B measurements. No CPU/GPU memory profiler, shader instrumentation, automatic repacking or prefetch is implemented by PR #13.


## Sequencing and gates

1. **Foundation**: source pin, clean-room boundary, licences and two-tree build/test baseline.
2. **Inventory**: line-by-line feature matrix across VIctory crates/apps and OpenEra subsystems; map APIs, data models, external dependencies and duplicate implementations.
3. **Runnable baseline**: port the VIctory loader/HLE/CLI parity into OpenEra's native C++ runtime, retaining its current tested path until parity is demonstrated.
4. **GPU parity**: host D3D12 and D3D12.X objects, descriptors, synchronization, memory tracking, textures, queue and submission path.
5. **Shader parity**: translator/IR, resource tracing, DXIL generation, cache, pipeline and warm.
6. **GTA VI optimization parity**: port all eligible profile-specific renderer patches and tuning controls, one independently testable patch at a time.
7. **Ray tracing and reconstruction**: port optional ray-tracing/ambient/FSR work, with correct external SDK/runtime handling and per-adapter capability gates.
8. **Replay, profiling and release**: deterministic test harness, benchmark protocol, compatibility evidence, package and license audit.

No stage is complete merely because its documentation or source reference exists. Every native port needs tests and CI; game behaviour needs the actual title and hardware path.

## Acceptance

- All VIctory source features have a recorded SixEra disposition; no silent omissions.
- The C++ product can be built/tested without relying on a second shipped Rust runtime.
- Tests validate queue/fence ordering, descriptor/memory coherence, resource lifetime, shader semantics, format handling, input mapping and error paths.
- All source licences/notices are preserved. Belobug's stated-unlicensed BCPack table is not redistributed.
- GTA VI boot, frame rate, visual or ray-tracing claims are tied to reproducible runs on explicitly recorded hardware/software.


## Delegated engineering work packages

## Delegated engineering ownership

Two parallel work packages are assigned. The names below are role labels; map them to the two engineer accounts outside the repository.

- **Engineer 1 — descriptor runtime integration:** owns the successor to PR #3: compose the dirty-slot and generation-record primitives into the native D3D12 descriptor heap/mirror lifecycle, write/copy interception, draw-time synchronization, fence-safe reuse and descriptor tests. Handoff: [HANDOFF-ENGINEER-1-DESCRIPTORS-2026-12-19.md](HANDOFF-ENGINEER-1-DESCRIPTORS-2026-12-19.md).
- **Engineer 2 — submission pipeline and source validation:** owns the independent thin-list/parallel-preparation/asynchronous-submit workstream, D3D12 queue/fence ordering, and diagnosis of Belobug PR #9's repeated CI failures at the exact revisions. Handoff: [HANDOFF-ENGINEER-2-SUBMISSION-2026-12-19.md](HANDOFF-ENGINEER-2-SUBMISSION-2026-12-19.md).

**Shared contract:** Engineer 1 defines the descriptor pre-submit synchronization API; Engineer 2 owns the scheduler insertion point and invokes it before submitting the matching command batch. Agree on its signature, thread/lifetime guarantees and failure behavior before editing shared runtime files. Keep the two feature branches independent; neither may amend PR #2/#3.



Implementation order and interface dependency:

1. Engineer 1 integrates descriptors on a successor branch based on PR #3's feature head; do not amend PR #2/#3.
2. Engineer 2 develops command recording and asynchronous submission from the SixEra integration head independently.
3. Agree on the descriptor pre-submit hook before merging the two runtime streams. The scheduler must preserve title submission order and call the hook before the matching command batch is submitted.
4. After both focused PRs pass host CI, run combined integration tests for descriptor generation, queue/fence ordering, resource lifetime and concurrent submission.
5. Continue with unified-memory guards/landing and card-side steps, then texture upload/readback/residency, shader/pipeline parity and game-specific work.

Source-side CI diagnosis for Belobug PR #9 is assigned to Engineer 2 but is a separate source-repository task; no SixEra submodule pin change is allowed until an independently reviewed source revision and its tests are green.

## Descriptor runtime integration gate (2026-12-19)

The descriptor workstream is a runtime integration milestone, not another pair of isolated data-structure ports. The first tracker/lease foundation is in draft PR #5 on `feat/descriptor-mirror-runtime-20261219`; it does not yet constitute native D3D12 mirror behavior. Track the remaining native wiring and exact-head CI in `docs/SIXERA-PORTING-PROGRESS.md`.

1. Preserve the reviewable dependency chain: PR #2 dirty-slot primitive → PR #3 generation-record primitive → a successor descriptor-runtime PR based on PR #3's feature head. Do not amend or force-push PR #2/#3.
2. Audit the existing native D3D12 seams in `src/Graphics/ConsoleDevice.cpp`: heap creation/range translation/destruction; descriptor creation; CPU descriptor copies; heap and root-table binding; draw/dispatch; queue execution; and the `ViewTargets` resource/format/sample metadata.
3. Define stable per-device heap identity, heap lifetime generation, per-slot generation, descriptor type/increment, requested logical capacity, actual native backing capacity, and internal reserved capacity. A native handle is not a stable identity and must never be dereferenced as memory.
4. Detect all supported descriptor writes. Audit the missing CBV entry explicitly; do not invent an undocumented console vtable slot. Use public D3D12 documentation and the repository's controlled-observation procedure for undocumented console interfaces.
5. Model CPU-timeline `CopyDescriptors` and `CopyDescriptorsSimple` according to their public contract: equal source/destination descriptor totals, independently segmented source and destination ranges, null range-size arrays meaning one descriptor per range, matching heap types, non-shader-visible source heaps, and no source/destination overlap. Invalid overlap is undefined and must fail closed in the tracker/shim rather than be treated like `memmove`. Audit GPU-timeline descriptor copying separately if the supported Windows SDK/device interface exposes it.
6. Track shader-visible heap bindings and root descriptor-table handles with the root signature's declared ranges and static/volatile descriptor promises. A `SetDescriptorHeaps` call replaces the previously bound heaps and leaves descriptor-table state undefined until rebound.
7. Agree on a move-only descriptor submission lease with Engineer 2. Capture and validate the descriptors/resources referenced by a command batch; associate the lease with the completion fence points for every queue that can access it; retire only after all relevant fences complete. If submission may have reached the queue but its fence signal fails, quarantine the lease until device-removal/teardown handling proves reuse is safe.
8. Test concurrent writes/drains, multi-range copies, invalid overlaps, root-table invalidation/rebinding, heap and slot reuse, multi-queue fence retirement, device removal, and partial failure with deterministic synthetic fixtures. Use Windows D3D12 integration tests where supported. No live title or game asset is a CI dependency.

Do not claim descriptor runtime parity until the native path is wired and these lifecycle gates pass. Data-structure CI alone is not descriptor-runtime verification.

### Descriptor runtime status update — 2026-12-19

The current successor PR is [#5](https://github.com/HelaFaye/SixEra/pull/5), head `0af01708e4f287670c9f9c8b13f03a358cd6b84d`. It has progressed beyond the standalone data structures into native heap lifetime, mapped API writes and CPU descriptor copies. Workflow [#50548150278](https://github.com/HelaFaye/SixEra/actions/runs/50548150278) is in_progress/pending; Build and test (MSVC + Core Check): in_progress; Build and test (Clang-CL): in_progress; clang-format and clang-tidy: completed/failure; Compatibility docs: completed/success. The remaining runtime gates are listed in `docs/SIXERA-PORTING-PROGRESS.md`; do not mark descriptor parity complete until native mirroring, root-table resolution, write-watch, queue/fence retirement and integration tests pass.

### Descriptor runtime implementation checkpoint — 2026-12-19

Successor PR #5 is at `b4fb617c3586d78b19f661a7f8830af18f6770f2`. Native heap lifecycle, mapped descriptor API writes and CPU descriptor copy tracking have been connected to `ConsoleDevice.cpp`, with transactional metadata publication and synthetic tests. Exact-head [workflow #50548904528](https://github.com/HelaFaye/SixEra/actions/runs/50548904528) is in_progress/pending. Build and test (MSVC + Core Check): completed/failure; Build and test (Clang-CL): in_progress; clang-format and clang-tidy: completed/failure; Compatibility docs: completed/success Root-signature range capture, actual mirror descriptor storage/versioning, direct title-memory write-watch and queue/fence retirement remain mandatory before marking this milestone complete. See `docs/SIXERA-PORTING-PROGRESS.md`.

### Descriptor runtime checkpoint — c98b0c860a7763d7b826af8f83736b3cfbf55bdc

PR #5 has connected the tracker to native heap lifetime, mapped API descriptor writes and CPU descriptor copies. [Workflow #50549303123](https://github.com/HelaFaye/SixEra/actions/runs/50549303123) in_progress/pending; Build and test (MSVC + Core Check)=in_progress/pending; Build and test (Clang-CL)=in_progress/pending; clang-format and clang-tidy=in_progress/pending; Compatibility docs=completed/success. This is not full descriptor mirror parity. Root-signature/table-range resolution, opaque mirror population/versioning, direct title-memory write-watch, and queue/fence retirement remain mandatory gates. See the latest progress checkpoint in `docs/SIXERA-PORTING-PROGRESS.md`.

### Descriptor implementation update — e0c616a826c1e5b47bec58563795fb406bb111f6

The native heap/write/copy integration is in draft PR #5 and has the exact CI state: No exact-head workflow run is visible yet. The implementation now rejects overlapping heap-range registrations and limits ViewTargets metadata copying to RTV/DSV. It remains incomplete pending root-signature/table capture, mirror descriptor storage/versioning, title-memory write-watch and E2 queue/fence retirement.

### Descriptor runtime checkpoint — c2e1ad44caf905369a2b8c62f16a362b5fbfec33

PR #5 is at [`c2e1ad44caf905369a2b8c62f16a362b5fbfec33`](https://github.com/HelaFaye/SixEra/commit/c2e1ad44caf905369a2b8c62f16a362b5fbfec33) on `feat/descriptor-mirror-runtime-20261219`. It now covers native heap lifetime, mapped API descriptor writes, CPU simple/ranged copies, tracked-range continuity, overlap/partial-tracking rejection, transactional publication, and RTV/DSV-only metadata copying. Exact-head [workflow #50549877744](https://github.com/HelaFaye/SixEra/actions/runs/50549877744) has Compatibility docs passing while MSVC, Clang-CL and clang-format/clang-tidy are still running. The remaining gates are public root-signature range/flag parsing, bound heap/root-table capture and GPU-handle resolution, actual mirror storage/versioning, title-memory write-watch, and Engineer 2's pre-submit lease attachment and queue/fence retirement. Keep the PR draft; do not call this full descriptor parity.

### Descriptor runtime checkpoint — d9886bf293185f0857719cf09bbd8e827bc1833b

PR #5 is at [`d9886bf293185f0857719cf09bbd8e827bc1833b`](https://github.com/HelaFaye/SixEra/commit/d9886bf293185f0857719cf09bbd8e827bc1833b) and remains draft. The descriptor side now includes versioned root-signature 1.0/1.1/1.2 range parsing, graphics/compute heap and table capture, checked GPU-handle resolution, and coherent multi-heap `AcquireRanges`/move-only `PrepareDescriptorLease` preparation. Synthetic tracker tests cover multi-heap/multi-range acquisition and fail-closed invalid slots. Exact-head [workflow #50554433387](https://github.com/HelaFaye/SixEra/actions/runs/50554433387) has Compatibility docs passing; both compiler/test jobs and format/tidy are still running.

Next owner split:
- Engineer 1: capture root-signature flags and explicitly reject or implement direct heap indexing; enforce descriptor-range volatility semantics; build opaque mirror storage/versioning; cover direct title-memory writes with a write-watch or another proven interception; add parser/mapping tests.
- Engineer 2: integrate `PrepareDescriptorLease` at the queue pre-submit boundary, merge one lease across each submitted list batch, retain it across the matching queue/fence signal, retire only after completion, and quarantine on failed signals/device removal. No shared queue integration has been changed yet.

PR #5 is not full descriptor parity. It must stay draft until the descriptor mirror, title-memory write path, scheduler lifecycle, exact-head CI and Windows integration evidence are complete.

### Descriptor runtime checkpoint — 69422f52eb9078619127de2faae47d5d862608e2

PR #5 is at [69422f52eb9078619127de2faae47d5d862608e2](https://github.com/HelaFaye/SixEra/commit/69422f52eb9078619127de2faae47d5d862608e2) and remains draft. It now captures root-signature flags and rejects directly indexed heap modes at lease preparation; unknown/unparsed non-null layouts also fail closed. Root-table bindings are translated into tracker ranges and collected using AcquireRanges, which acquires unique heaps in the same owner_before ordering as multi-heap copy batches and captures a coherent multi-heap slot snapshot. Exact-head [workflow #50555242433](https://github.com/HelaFaye/SixEra/actions/runs/50555242433) has Compatibility docs passing while the two compiler/test jobs and format/tidy are running.

Next descriptor tasks for Engineer 1: enforce root descriptor-range volatility/data flags; define and implement opaque mirror descriptor storage/population/versioning; detect direct title-memory writes; add parser/table/lease tests including direct-index rejection and volatility behavior; add Windows native descriptor integration evidence. Do not re-enable direct heap indexing without an explicit lifetime/retirement strategy.

Engineer 2 remains responsible for inserting PrepareDescriptorLease before native ExecuteCommandLists, combining leases across command-list batches, queue-ordered fence association, completion-based retirement and quarantine on failed signal/device removal. That scheduler path is not yet implemented. PR #5 is not full descriptor parity.

### Descriptor volatility and lease checkpoint — d0aa3d21cfc7ff0738981e93f038d201e3383d20

PR #5 at [`d0aa3d21cfc7ff0738981e93f038d201e3383d20`](https://github.com/HelaFaye/SixEra/commit/d0aa3d21cfc7ff0738981e93f038d201e3383d20) extends root-table capture into descriptor-version validation. Root-signature 1.0/1.1/1.2 flags are retained. Static descriptor ranges capture their slot generations when `SetRootDescriptorTable` is recorded and are revalidated at pre-submit; volatile ranges use the latest valid generation at pre-submit. All submitted table ranges are pinned in one multi-heap lease so CPU writes/copy destinations are blocked until retirement. Direct heap-indexing flags remain rejected.

Exact-head [workflow #50558047728](https://github.com/HelaFaye/SixEra/actions/runs/50558047728) is running (Compatibility docs passed; compiler/test and format/tidy jobs pending). The next gates are resource-data volatility semantics, opaque native mirror storage/population/versioning, direct title-memory write observation, and Engineer 2's queue/fence lease lifecycle. Do not mark descriptor parity complete.

<!-- descriptor-write-watch-checkpoint:32bf77c5fd64b5e2f551f525527d33463c9f06dd -->
## Descriptor write-watch checkpoint — 32bf77c5fd64b5e2f551f525527d33463c9f06dd

Draft PR #5 at [`32bf77c5fd64b5e2f551f525527d33463c9f06dd`](https://github.com/HelaFaye/SixEra/commit/32bf77c5fd64b5e2f551f525527d33463c9f06dd) adds a conservative observer for direct writes into translated title descriptor memory. A translated allocation is probed with `GetWriteWatch(WRITE_WATCH_FLAG_RESET)` when registered. `ListBindings::PrepareDescriptorLease()` polls/resets each referenced heap before capturing its multi-heap descriptor lease. `XMemGetWriteWatch` and `XMemResetWriteWatch` also forward dirty pages to the tracker. Dirty OS pages invalidate all intersecting descriptor slots; invalidation against an active slot lease poisons the heap. Unwatchable translated allocations fail closed.

Limitations: this detects/invalidate writes; it does not decode or populate opaque native desktop descriptor bytes. OS page granularity can invalidate adjacent descriptor slots. Write-watch is not a protection barrier and cannot prevent an unsynchronized CPU write racing after a poll. The pre-submit lease method is not yet connected to `QueueExecuteCommandLists`; Engineer 2 still owns batch lease merging, queue retention, fence-completion retirement and quarantine.

Still open: enforce root-signature `DATA_*` resource-data lifetime/volatility promises; define and populate/version native mirror descriptor bytes (or explicitly reject unsupported raw descriptor semantics); connect `PrepareDescriptorLease()` to the queue execution boundary; complete queue/fence retirement and failure recovery.

Exact-head [workflow #50563798306](https://github.com/HelaFaye/SixEra/actions/runs/50563798306) is queued at `32bf77c5fd64b5e2f551f525527d33463c9f06dd`. Do not call this head green until MSVC + Core Check, Clang-CL, clang-format/clang-tidy and compatibility docs have all passed. No live title/GPU qualification, GTA VI compatibility or performance result is claimed.

## Descriptor copy-span and lease regression follow-up — 2768f62cd263d9ca481f3dbfe220510fd1a774c9

The next exact source head is [`2768f62cd263d9ca481f3dbfe220510fd1a774c9`](https://github.com/HelaFaye/SixEra/commit/2768f62cd263d9ca481f3dbfe220510fd1a774c9), draft PR #5. It converts `DeviceCopyDescriptors` range arrays to validated spans, preserves the null-size-array meaning of one descriptor per range, and uses checked brace initialization for vector reserve sizes. The lease/copy regression test now distinguishes an ordinary rejected copy (which must leave the pinned heap usable) from a write-watch invalidation reported against a pinned slot (which intentionally poisons the heap and is covered separately).

Exact-head [workflow #50564569532](https://github.com/HelaFaye/SixEra/actions/runs/50564569532) completed: Clang-CL=success; Compatibility docs=success; MSVC + Core Check=failure; clang-format/clang-tidy=failure. See the current handoff checkpoint below for diagnostics and ordered next steps. PR #5 remains draft; queue/fence attachment and descriptor-byte mirror population remain open.

<!-- current-descriptor-handoff:2768f62cd263d9ca481f3dbfe220510fd1a774c9 -->
## Current descriptor execution sequence — 2026-12-19

Authoritative code checkpoint: [SixEra PR #5](https://github.com/HelaFaye/SixEra/pull/5), branch `feat/descriptor-mirror-runtime-20261219`, exact head [`2768f62cd263d9ca481f3dbfe220510fd1a774c9`](https://github.com/HelaFaye/SixEra/commit/2768f62cd263d9ca481f3dbfe220510fd1a774c9), stacked on [PR #3](https://github.com/HelaFaye/SixEra/pull/3) at base head `3495633fc40acd235141db044571499626d8696d`. PR #5 is draft/open/mergeable. PR #3 is draft/open/mergeable and its exact-head workflow #50533414407 passed all four jobs.

Exact-head [PR #5 workflow #50564569532](https://github.com/HelaFaye/SixEra/actions/runs/50564569532) completed with Clang-CL=success and Compatibility docs=success; MSVC + Core Check and clang-format/clang-tidy failed. Keep PR #5 draft until both failed gates pass on the same exact head.

Next sequence:
1. Fix the specific MSVC Core Check narrowing warning and clang-tidy findings recorded in the current Engineer 1 handoff; rerun all four jobs on the new exact head.
2. Add a real Windows integration test for title-provided descriptor memory that is and is not allocated with `MEM_WRITE_WATCH`. Existing tracker tests exercise synthetic invalidation only; they do not qualify the title allocator contract.
3. Engineer 1: specify the native descriptor mirror semantics for untracked direct title writes without guessing/decoding unknown descriptor byte layouts; implement supported translation/population or fail closed. Enforce root signature `DATA_VOLATILE`, `DATA_STATIC_WHILE_SET_AT_EXECUTE`, and `DATA_STATIC` promises.
4. Engineer 2: attach the prepared lease to the common queue execute/signal lifecycle, including batching, retention, retirement and quarantine. Keep this separate from descriptor-byte population and coordinate the contract with Engineer 1.
5. Add Windows integration coverage for write-watch page mapping, first-write observation, page-to-slot invalidation and writes observed during/after lease preparation. Then qualify on a real supported title/runtime; CI alone is not compatibility evidence.

Do not claim complete descriptor mirror parity, live-title compatibility, GPU qualification or a performance result. Direct heap indexing remains rejected; CBV coverage remains an evidence-driven audit item. The integration-docs PR #1 is currently `mergeable_state=dirty` against `main`; this documentation update does not resolve that separate branch conflict.


## Orange Pi 5 Plus + MI50 target execution route — 2026-12-21

The target platform is ARM64 Linux on RK3588 with a 32 GiB GFX906/Vega 20 MI50. The native SixEra implementation remains a Windows x64/D3D12 program at this stage. The current working hypothesis is to execute that Windows x64 program through an ARM64 FEX x86-64 environment plus Wine/Proton, translate D3D12 through vkd3d-proton, and forward Vulkan to the ARM64 host's RADV driver on the MI50. This is an unqualified route, not a compatibility claim.

Read [PORTWATCH-UPSTREAM-REVIEW-2026-12-21.md](PORTWATCH-UPSTREAM-REVIEW-2026-12-21.md) for source commits, adaptation candidates, platform evidence and test order. VODKA is the leading donor for Linux/Proton launch and packaging behavior; FEX is the candidate x86-64/AVX2-on-ARM bridge; ProjectLeonida's GFX906/RADV tests are useful adjacent hardware evidence.

Target-specific feature gates:

- FEX page-size/rootfs/AVX2, Wine/Proton startup and Vulkan host forwarding must be tested on the RK3588 before runtime integration.
- Probe the exact MI50/RADV capabilities. A Vega 20/GFX906 sibling test reports native wave64 only and no mesh-shader or native fragment-barycentric extension; SixEra therefore needs wave64 support and tested mesh/barycentric fallbacks instead of RDNA-only requirements.
- Keep texture retention, cache budgets, residency, upload/readback and PCIe traffic bounded. The MI50's 32 GiB VRAM does not replace the Orange Pi's 16 GiB system RAM.
- CI continues to validate host semantics, synthetic fixtures and package/runtime wiring. Final GTA VI qualification requires user-owned local title files and the actual Orange Pi + MI50 hardware; no proprietary title data goes into CI.

## Access telemetry output and finalization — 2026-12-21

The implementation writes top-128 human-readable access.txt with omitted-row disclosure and full versioned access.json with process-address redaction. Both are local-only by default. At report finish, collection is disabled under the recorder mutex before the final snapshot, so in-flight calls drain and late calls cannot mutate the saved reports. A separate run flag keeps the frozen reports eligible for output after disable.

SixEra PR #13 code head 6a53d6cfa0d228358546c62fed25c886b227069c passed all four CI gates in [#50912372479](https://github.com/HelaFaye/SixEra/actions/runs/50912372479). Current PR head 29261df222bf9550df9a5f4c53d666872a750d8e adds a Windows VirtualFree(MEM_RELEASE) invalidation regression; exact-head CI [#50913663239](https://github.com/HelaFaye/SixEra/actions/runs/50913663239) is queued.

A separate read-only vicerpf profile inspector exists as draft PR #6; it validates/summarizes v1 only and cannot yet map profile offsets to entries. The current producer does not measure source sizes or SHA-256, so identity verification is a hard blocker. No profile-guided layout change, warm-up or prefetch is enabled.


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
