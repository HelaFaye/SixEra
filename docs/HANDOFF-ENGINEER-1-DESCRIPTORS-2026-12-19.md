# Engineer 1 handoff — native descriptor runtime integration

Date: 2026-12-19  
Owner: Engineer 1 — D3D12 descriptor/runtime integration  
Repository: [HelaFaye/SixEra](https://github.com/HelaFaye/SixEra)

## Mission

Turn the two already-tested descriptor primitives into a working native D3D12 descriptor tracking/mirror path. Own the descriptor lifecycle, descriptor-write detection, generation validity and draw-time synchronization. This is a runtime integration task, not another isolated data-structure port.

## Exact starting state

- SixEra integration PR [#1](https://github.com/HelaFaye/SixEra/pull/1), branch `integration/victory-full-port-20261219`, prior docs head `abac7551f418684f3cabdb7b4ac4044a3cd15ce6`; exact-head workflow [#50545448096](https://github.com/HelaFaye/SixEra/actions/runs/50545448096) passed all four jobs. The documentation revision containing this handoff needs its own exact-head CI.
- Descriptor dirty-set PR [#2](https://github.com/HelaFaye/SixEra/pull/2), head `554a9948f2740594c6e01b689a8be1b2d314e88f`; [workflow #50532841793](https://github.com/HelaFaye/SixEra/actions/runs/50532841793) passed all four jobs.
- Descriptor-record PR [#3](https://github.com/HelaFaye/SixEra/pull/3), head `3495633fc40acd235141db044571499626d8696d`; [workflow #50533414407](https://github.com/HelaFaye/SixEra/actions/runs/50533414407) passed all four jobs. PR #3 is stacked on PR #2.
- Descriptor runtime successor [PR #5](https://github.com/HelaFaye/SixEra/pull/5), branch `feat/descriptor-mirror-runtime-20261219`, current head `a93a0ee221460f90d3ee70443acf1ab9c131f0e3`; draft, based on PR #3. Exact-head workflow [#50546594463](https://github.com/HelaFaye/SixEra/actions/runs/50546594463) is in progress. This slice contains tracker/lease foundations and synthetic tests only; native D3D12 interception and queue/fence attachment remain open.
- Source reference: private submodule `vendor/VIctory`, pinned to `8f27949d74de1da2caf8aa597fdcd328b85ea906`. Authorized submodule access is required.

Do not amend or force-push PR #2 or #3. The successor branch `feat/descriptor-mirror-runtime-20261219` already exists from PR #3's exact feature head, and PR #5 is the draft successor. Keep PR #2 → #3 → PR #5 as a reviewable sequence. PRs remain drafts; do not merge them on behalf of maintainers.

## Authoritative reading

Read before coding:

- `AGENTS.md`
- `docs/SIXERA-PORTING-PLAN.md`
- `docs/SIXERA-PORTING-PROGRESS.md`
- `docs/ENGINE-INTEGRATION.md`
- `docs/VICTORY-FEATURE-PARITY.md`
- `docs/PORTING-DECISIONS.md` and `docs/ASSET-POLICY.md`
- Pinned VIctory source instructions and design documents have been read at `8f27949d74de1da2caf8aa597fdcd328b85ea906`: root `AGENTS.md` (blob `d831e4535d607f28ff68e0b9cb3c95df9a961212`; the recursive source tree has no nested `AGENTS.md`), `README.md`, `docs/architecture.md`, `docs/findings.md`, `docs/replay.md`, and `docs/asset-policy.md`. The source tree is private; obtain approved access and initialize the submodule locally before inspecting descriptor code or running source-side tests.
- Then inspect `crates/victory-gpu/src/descriptor.rs`, `descriptor/host.rs`, `shadow.rs`, `book.rs`, `port_descriptors.rs`, and `port_journal.rs`. Preserve exact pinned revisions and source-file provenance; do not infer missing behavior from README/performance descriptions.

Inspect current SixEra D3D12 heap, descriptor write/copy, command-list and resource-release paths before choosing integration points. Reuse or extend the existing OpenEra-derived architecture; do not create a parallel descriptor subsystem without documenting why.

### Existing native integration points already audited

The current implementation is concentrated in `src/Graphics/ConsoleDevice.cpp`:

- Heap creation/range mapping/destruction: `DeviceCreateDescriptorHeap`, `DescriptorRanges`, `PlaceInTitleMemory`, `HeapGetCpuStart`, and `StandIn::~StandIn`.
- Existing mapped descriptor creation: `DeviceCreateShaderResourceView`, `DeviceCreateUnorderedAccessView`, `DeviceCreateRenderTargetView`, `DeviceCreateDepthStencilView`, `DeviceCreateSampler`, and the console sampler adapter.
- CPU descriptor copies: `DeviceCopyDescriptors` and `DeviceCopyDescriptorsSimple`.
- Binding and work: `ListSetDescriptorHeaps`, `ListSetGraphicsRootDescriptorTable`, `ListSetComputeRootDescriptorTable`, draw/dispatch entry points and `QueueExecuteCommandLists`.
- Existing resource metadata: `ViewTargets` retains selected view/resource/format/sample information. Audit copy propagation, overwrite and heap destruction; copied or invalidated RTV/DSV metadata must not remain stale.

The inspected slot table does not currently map `CreateConstantBufferView`. Treat CBV coverage as an explicit audit item. Do not infer an undocumented console vtable slot from the desktop interface or from VIctory. Use the recording stand-in and a controlled test application under the applicable repository procedure. If the call is not exposed/verified on the supported console interface, record it as unverified rather than fabricating support.

A capacity distinction already exists: `PlaceInTitleMemory` allocates for the requested title descriptor count, while the actual desktop heap can be capped and may reserve ShaderMemory views. Track requested logical count, actual host-backed count and internal reserved ranges separately; bounds must use the actual usable host capacity.

### Descriptor identity and record model

The new owner must provide a stable heap ID independent of CPU/GPU handle values, heap/device lifetime generation, heap type, queried descriptor increment, logical capacity, actual backed capacity and per-slot generation. PR #3's `DescriptorRecordTable` indexes slots and stores a 64-bit key; it does not itself provide heap identity or the descriptor/resource record. Use one record/dirty domain per heap or an unambiguous composite key. Do not reuse a heap ID within a device lifetime. Generation exhaustion must retire/fail the identity rather than silently wrap into a previously valid generation.

D3D12 does not expose a generic per-slot free operation. Record slot free/reuse only at the actual title allocator/interception boundary if it is observable. Otherwise, advance generations on successful descriptor replacement/copy publication and whole-heap invalidation on heap destruction; document the lack of a per-slot free signal rather than inventing one.

### Descriptor/submission lease contract — blocking coordination requirement

Engineer 1 owns descriptor validation, snapshot/version resolution, resource retention and the descriptor-specific lease API. Engineer 2 owns scheduler placement, queue selection, command execution and fence signaling. Agree on the concrete interface and failure contract in writing before either branch modifies shared queue/command-list code.

The agreed lifecycle must have these semantics:

1. **Prepare before execute:** for the complete command batch, validate every captured heap/root-table reference against heap IDs, heap epochs, slot generations, actual backing bounds and root-signature range/volatility rules. Resolve the descriptor versions that the D3D12 contract says the batch may observe. Return an opaque move-only lease retaining every required heap, descriptor version and referenced resource. If preparation fails, do not submit that batch.
2. **Execute on the selected queue:** Engineer 2 calls `ExecuteCommandLists` for the batch. This method returns `void`; its return is not a completion signal.
3. **Queue-ordered completion marker:** after that batch on the same queue, Engineer 2 signals a monotonically increasing fence value and associates the lease with `(queue identity, fence, value)`. If several queues can access a shared descriptor/resource version, retain it until every relevant queue point is complete, or until an explicit aggregate fence establishes the same guarantee.
4. **Retire only on completion:** Engineer 1 may release/recycle the lease's descriptor versions, heaps and resources only after every required fence point reports completion.
5. **Failure after possible execution:** if execution may have reached the queue but fence signaling fails or device removal occurs, quarantine the lease/resources. Never infer that they are no longer in use from a failed signal. Release only after device-removal/teardown handling proves that outstanding GPU references can no longer execute.
6. **Cancellation before execution:** a batch cancelled before queue submission may abandon its lease and release the captured references.

No thread may block on a GPU fence while holding slot guards or heap metadata locks. Document a global lock order for heap and striped slot locks; acquire multiple locks in canonical order and do not call callbacks/re-entrant code while holding them.

Do not assume descriptor content is frozen at root-table bind time. Capture the root signature and its descriptor range/static/volatile promises, then establish the descriptor version required at execution according to the D3D12 semantics. A heap switch invalidates descriptor-table state until the tables are rebound.

### Copy semantics and failure policy

For the currently mapped CPU-timeline `CopyDescriptors` and `CopyDescriptorsSimple` APIs:

- Source and destination descriptor totals must match, but their range segmentation may differ. Correctly support sparse-to-contiguous and contiguous-to-sparse copies.
- A null range-size array means one descriptor per corresponding range.
- Source and destination heap types must match. CPU-copy source ranges must be from non-shader-visible heaps; destinations may be shader-visible or non-shader-visible.
- Source/destination overlap is invalid and has undefined results. Do not support it as a memmove. Reject with a diagnostic and make no partial mirror/journal/metadata update. Reject malformed ranges and conflicting destination writes conservatively.
- Validate count arithmetic, range edges, source and destination heap identities and actual backed capacities before publishing dirty slots. Preserve exact destination slot coverage for every valid copy.
- Coordinate concurrent CPU writes/copies with GPU reads of the same descriptor locations using the queue/fence protocol. GPU-timeline descriptor-copy APIs, if exposed by the supported SDK/interface, are a separate audit/implementation item.

Use D3D12 APIs to create/copy opaque descriptors. Do not inspect descriptor memory bytes or attempt to serialize/copy them as ordinary C++ data.



## Owned implementation scope

1. Define a native descriptor mirror/heap-tracking owner that composes the existing `DescriptorDirtySet` and `DescriptorRecordTable`.
2. Connect descriptor heap creation and destruction to tracking state, with explicit heap identity and generation/lifetime handling.
3. Detect every supported descriptor write and CPU copy at the actual native API boundary, including an explicit CBV coverage audit. Mark exactly the affected destination slots for valid operations; reject invalid source/destination overlap and malformed ranges before any partial tracker publication.
4. Invalidate or advance slot generations when descriptors/heap slots are replaced, freed or reused. Stale records must never resolve to newly reused slots.
5. Capture bound shader-visible heaps, GPU root-table handles, root-signature range/volatility semantics and descriptor generations; prepare a move-only submission lease before the matching command batch is executed. Use the agreed queue/fence contract for retirement.
6. Add the descriptor journal/mirror path and title descriptor-store interception only after the basic heap/write/copy/draw path is correct.
7. Coordinate the pre-submit hook with Engineer 2. Engineer 1 owns the descriptor synchronization contract and the descriptor-specific hook API. Engineer 2 owns the queue/submission scheduler and its invocation point. Agree on a small interface in writing before both branches touch integration code.

## Required invariants and tests

- A write dirties exactly the affected slots; repeated writes coalesce safely.
- Valid CPU copy operations preserve independently segmented source/destination ranges, equal total counts, null-size semantics and exact destination coverage at every boundary. Source/destination overlap is rejected because D3D12 defines it as invalid with undefined results.
- Copies propagate or invalidate any tracked `ViewTargets` resource/format/sample metadata so a destination never retains stale view metadata.
- If GPU-timeline descriptor copying is exposed by the supported SDK/interface, its range and barrier semantics are separately audited and tested; it is not conflated with CPU device-copy calls.
- Generation changes invalidate stale records on slot reuse; empty, out-of-range and unallocated slots fail closed.
- Concurrent descriptor updates and dirty-set drains cannot lose changes or publish a partially updated record.
- Command-list descriptor references are resolved against the correct root-signature static/volatile semantics; a bind-time snapshot is not assumed to be the execution-time content without evidence.
- The prepared submission lease holds every heap, descriptor version and underlying resource required by all command lists in the batch.
- A lease is retired only after every associated queue/fence completion point is satisfied. A failed signal after possible execution quarantines the lease until safe device teardown.
- Switching descriptor heaps invalidates prior root-table state until the command list rebinds the affected descriptor tables.
- Dirty-set drain and record publication use a per-slot consistency protocol; do not claim `Take()` is a heap-wide atomic snapshot or `Get()` is a complete record snapshot.
- Descriptor/heap/resource destruction is deferred until all relevant GPU work has completed; do not free or recycle a descriptor still referenced by in-flight commands.
- Exercise lock ordering, fence ordering, device-removal/error paths and cleanup after partial failure.
- Add deterministic unit tests using a fake descriptor heap/backend where useful, plus Windows D3D12 integration tests where the workflow can exercise them. Do not make CI depend on a live game or user asset.

## Non-goals and boundaries

- Do not port VIctory's whole renderer or submission scheduler in this workstream.
- Do not change the pinned source submodule.
- Do not add GTA VI assets, shader dumps, memory dumps, proprietary binaries, SDK material, keys or certificates.
- Preserve GPL-3.0-or-later source notices and record exact source file/revision, licence, native destination and semantic adaptations.
- **Only backport changes that independently comply with OpenEra's original `CONTRIBUTING.md`.** Every proposed backport requires a separate clean-room/provenance review, tests and applicable OpenEra CI. GPL compatibility or a passing SixEra test is not enough; when compliance is not proven, keep the work SixEra-only or omit it.
- Do not claim a performance improvement from passing host tests. Benchmark only after runtime wiring is correct, using identical title build, scene, settings, hardware and run protocol.

## Deliverables

- One focused SixEra PR after PR #3, with the descriptor heap/mirror path, tests and source-provenance notes.
- A parity-matrix update that distinguishes data structures from runtime-integrated descriptor behavior.
- Exact-head results for MSVC + C++ Core Check/CTest, Clang-CL/CTest, clang-format/clang-tidy and compatibility documentation.
- Progress notes with exact commits, test evidence, unresolved runtime assumptions and the interface agreed with Engineer 2.

## Coordination

- Engineer 1 owns descriptor heap/mirror and descriptor-specific tests.
- Engineer 2 owns command-list recording and submission scheduling.
- Do not independently edit the same shared queue/command-list files. Agree on the hook API, then isolate implementation files and use a small adapter change where needed.
- Raise conflicts or architectural changes in the SixEra integration PR discussion; do not change OpenEra main or its contribution policy.

## Current native implementation status — 2026-12-19

Successor PR [#5](https://github.com/HelaFaye/SixEra/pull/5), `feat/descriptor-mirror-runtime-20261219`, is at exact head `0af01708e4f287670c9f9c8b13f03a358cd6b84d`. Workflow [#50548150278](https://github.com/HelaFaye/SixEra/actions/runs/50548150278) is in_progress/pending; Build and test (MSVC + Core Check): in_progress; Build and test (Clang-CL): in_progress; clang-format and clang-tidy: completed/failure; Compatibility docs: completed/success.

The current implementation extends the pre-existing `ConsoleDevice.cpp` heap/handle, descriptor-write and descriptor-copy seams. It has a retained native heap owner and generation/dirty tracking for mapped API writes and CPU descriptor copies, with batch copy semantics and synthetic tests. It is not yet complete: no full opaque native mirror heap has been populated, root-table state is not yet captured against full root-signature range/volatility semantics, direct title-memory descriptor write watching is not wired, and leases are not yet connected to Engineer 2's queue/fence scheduler. The move-only lease API is the intended boundary, not proof of fence retirement.

Do not amend PRs #2/#3. Do not merge drafts. Only backport changes independently demonstrated to comply with OpenEra's original `CONTRIBUTING.md`.

### Implementation checkpoint — PR #5 at b4fb617c3586d78b19f661a7f8830af18f6770f2

PR #5 currently wires the tracker into native heap lifetime, mapped SRV/UAV/RTV/DSV/sampler API writes and CPU descriptor copies. It serializes native operations with tracker publication, rejects partial tracked copies and invalid overlaps, and updates `ViewTargets` metadata during copies. The exact CI state is: Exact-head [workflow #50548904528](https://github.com/HelaFaye/SixEra/actions/runs/50548904528) is in_progress/pending. Build and test (MSVC + Core Check): completed/failure; Build and test (Clang-CL): in_progress; clang-format and clang-tidy: completed/failure; Compatibility docs: completed/success

Do not consider this the complete mirror path. Next owned stage: parse public root-signature descriptors, retain per-root-parameter descriptor-table ranges/flags, and capture graphics/compute table handles and bound heap identities in command-list state. Then resolve table ranges to slot references and prepare submission leases. Direct title-memory write-watch and E2 queue/fence attachment remain open. Do not edit queue scheduler files; agree with Engineer 2 before exposing the final lease API.

### Current implementation checkpoint — c98b0c860a7763d7b826af8f83736b3cfbf55bdc

The successor contains native heap lifetime tracking, mapped SRV/UAV/RTV/DSV/sampler API write tracking, CPU ranged/simple copy tracking, transactional tracker publication, fail-closed partial-copy handling, and ViewTargets propagation for RTV/DSV copies. [Workflow #50549303123](https://github.com/HelaFaye/SixEra/actions/runs/50549303123) in_progress/pending; Build and test (MSVC + Core Check)=in_progress/pending; Build and test (Clang-CL)=in_progress/pending; clang-format and clang-tidy=in_progress/pending; Compatibility docs=completed/success.

Continue with public root-signature deserialization (including v1.0/v1.1 ranges and descriptor volatility flags), command-list binding capture and pre-submit lease preparation. The actual mirror heap population and direct title-memory descriptor write-watch remain incomplete. Do not edit queue scheduler files; agree with Engineer 2 on the fence-retirement interface first.

### Latest code and CI checkpoint — e0c616a826c1e5b47bec58563795fb406bb111f6

The current branch includes non-overlapping title descriptor-range registration and RTV/DSV-only `ViewTargets` propagation in addition to heap/write/copy transaction integration. Exact-head CI: No exact-head workflow run is visible yet.

Proceed next with root-signature v1.0/v1.1 table-layout parsing from the public root-signature serialization, capturing bound heaps and graphics/compute table handles in the existing command-list state, and an explicit pre-submit lease-preparation method. Keep queue/fence invocation and retirement with Engineer 2; do not modify shared scheduler files before agreeing on the API.

### Current implementation checkpoint — c2e1ad44caf905369a2b8c62f16a362b5fbfec33

The current PR #5 head is [`c2e1ad44caf905369a2b8c62f16a362b5fbfec33`](https://github.com/HelaFaye/SixEra/commit/c2e1ad44caf905369a2b8c62f16a362b5fbfec33) on `feat/descriptor-mirror-runtime-20261219`, based on PR #3. The tracker is connected to native descriptor heap lifetime, mapped API writes and CPU simple/segmented copies. Per-range continuity, heap type/increment/visibility/backing, overlap, duplicate destinations and partial-tracking rejection are covered by the implementation; native writes/copies run inside tracker publication transactions. `ViewTargets` metadata is copied only for RTV/DSV heaps. Exact-head [workflow #50549877744](https://github.com/HelaFaye/SixEra/actions/runs/50549877744) is running: Compatibility docs passed; MSVC + Core Check, Clang-CL and clang-format/clang-tidy are pending.

Next: parse public root-signature v1.0/v1.1 descriptor-table ranges and flags; capture current graphics/compute root signatures, root-table handles and shader-visible heap identities; resolve the table handles to tracked slots. Then prepare an opaque move-only lease at the pre-submit boundary. Engineer 2 still owns queue/fence association and retirement. Actual opaque mirror population/versioning, title-memory write-watch and multi-queue/device-removal quarantine are not yet implemented. No GPU/title test or runtime parity claim.

### Descriptor runtime checkpoint — d9886bf293185f0857719cf09bbd8e827bc1833b

Current PR #5 head: [`d9886bf293185f0857719cf09bbd8e827bc1833b`](https://github.com/HelaFaye/SixEra/commit/d9886bf293185f0857719cf09bbd8e827bc1833b); exact-head [workflow #50554433387](https://github.com/HelaFaye/SixEra/actions/runs/50554433387) is running (Compatibility docs passed; MSVC/Core Check, Clang-CL and format/tidy pending).

Completed on the descriptor side:
- Native descriptor heap lifetime and mapped write/copy tracking with per-slot generations and retained resource references.
- CPU simple/segmented descriptor copies with checked heap/range/visibility/overlap handling and ordered tracker transactions.
- Owned root-signature layouts parsed from D3D12 serialized versions 1.0/1.1/1.2; shader-visible heap binding and graphics/compute root-table capture.
- GPU table handles map to usable tracker slots; `AcquireRanges` captures multiple heap ranges under a stable multi-heap shared-lock snapshot.
- `ListBindings::PrepareDescriptorLease()` returns an optional move-only lease and fails closed when any parsed descriptor-table parameter is not resolved to tracked slots.

Next:
1. Preserve `D3D12_ROOT_SIGNATURE_FLAGS` in `RootSignatureLayout`. Explicitly fail closed for `CBV_SRV_UAV_HEAP_DIRECTLY_INDEXED` and `SAMPLER_HEAP_DIRECTLY_INDEXED` until a complete direct-index heap lifetime policy exists.
2. Apply descriptor-range volatility/data flags to mirror versioning and update rules; they are copied but not enforced yet.
3. Implement actual opaque mirror descriptor storage/population and generation publication for the consuming backend.
4. Intercept or otherwise detect direct CPU writes to title-owned descriptor heap memory. Current API-call hooks alone do not prove those writes are observed.
5. Add versioned root-signature parser/table-resolution tests and Windows integration coverage for native descriptors and table lifetime.

Do not change `QueueExecuteCommandLists`/queue-fence integration; Engineer 2 owns that boundary. No runtime/title compatibility claim.

### Current descriptor checkpoint — 69422f52eb9078619127de2faae47d5d862608e2

PR #5 current head [69422f52eb9078619127de2faae47d5d862608e2](https://github.com/HelaFaye/SixEra/commit/69422f52eb9078619127de2faae47d5d862608e2); exact-head [workflow #50555242433](https://github.com/HelaFaye/SixEra/actions/runs/50555242433) is running (Compatibility docs passed; compiler/test and format/tidy pending).

Root-signature versions 1.0/1.1/1.2 are copied into owned layouts including root flags, parameter types/visibility and descriptor-range type/count/register/space/flags/offset. Graphics/compute command-list state captures root signatures, descriptor heaps and root-table GPU handles. Tracker resolution checks base, increment, type, shader-visible flag and usable capacity. PrepareDescriptorLease rejects missing/unparsed layouts and direct heap-indexing flags, then captures all table ranges through one coherent multi-heap AcquireRanges snapshot. Multi-heap acquisition uses the same owner_before comparator/order as copy-batch locking.

Next:
1. Implement descriptor-range volatility semantics and tests; flags are captured but not enforced.
2. Implement opaque mirror descriptor storage/population/versioning and define how snapshots map to backend descriptor bytes.
3. Detect direct title-memory writes into descriptor heaps; existing API-call hooks alone do not cover arbitrary writes.
4. Add parser, table-binding and lease integration tests, including direct-index rejection.
5. Keep direct heap indexing disabled until a sound per-heap lifetime and queue-retirement policy exists.

Engineer 2 owns QueueExecuteCommandLists/QueueSignal lease attachment and retirement. No queue integration or runtime/title claim is complete.

### Descriptor volatility and pinning checkpoint — d0aa3d21cfc7ff0738981e93f038d201e3383d20

Current PR #5 head [`d0aa3d21cfc7ff0738981e93f038d201e3383d20`](https://github.com/HelaFaye/SixEra/commit/d0aa3d21cfc7ff0738981e93f038d201e3383d20); exact-head [workflow #50558047728](https://github.com/HelaFaye/SixEra/actions/runs/50558047728) is in progress (Compatibility docs passed; compiler/test and format/tidy jobs are pending).

Static descriptor ranges capture their descriptor-slot generations when a root table is recorded. A changed generation causes pre-submit lease preparation to fail closed. Volatile ranges accept the current descriptor generation at pre-submit. Both range types are pinned after preparation until the scheduler releases the move-only lease. Writes and copy destinations are rejected while a pin is active. Root-signature flags/direct-indexing modes are retained; directly indexed heaps and unparsed non-null signatures are rejected.

Current E1 tasks: implement resource-data `DATA_*` lifetime/volatility semantics; implement opaque mirror descriptor storage/population/versioning; observe direct title-memory writes; add parser/static-vs-volatile Windows integration tests. Engineer 2 still owns the queue/fence insertion and retirement path. No runtime/GPU qualification is claimed.

## Direct title descriptor write-watch update — 32bf77c5fd64b5e2f551f525527d33463c9f06dd

Current source: draft [SixEra PR #5](https://github.com/HelaFaye/SixEra/pull/5), head [`32bf77c5fd64b5e2f551f525527d33463c9f06dd`](https://github.com/HelaFaye/SixEra/commit/32bf77c5fd64b5e2f551f525527d33463c9f06dd), stacked on PR #3. Native heap tracking covers mapped API descriptor writes/copies, root-signature 1.0/1.1/1.2 parsing, graphics/compute table binding, static/volatile descriptor generations and move-only multi-heap leases.

Translated title descriptor allocations are probed for Windows write-watch when registered. `ListBindings::PrepareDescriptorLease()` polls/resets the tracked allocation before taking a lease; `XMemGetWriteWatch` and `XMemResetWriteWatch` also report dirty pages. Dirty OS pages invalidate intersecting descriptor slots; if any slot is pinned by a lease, invalidation poisons the heap. Unwatchable translated allocations fail closed.

Limitations: write-watch detects and invalidates but does not decode/populate opaque desktop descriptor bytes; OS page granularity may invalidate adjacent slots; it cannot prevent a raw CPU write racing after poll. Root-signature `DATA_*` resource-data promises remain open. The queue execute/signal wrappers have not yet been connected to call/retain the prepared leases. Exact-head [workflow #50563798306](https://github.com/HelaFaye/SixEra/actions/runs/50563798306) is queued; no green CI or live title/GPU validation is claimed.

### E1 next steps

1. Define native mirror semantics for direct title writes: implement a legitimate descriptor translation/copy path, or explicitly reject/fail unsupported raw descriptor writes. Do not inspect guessed descriptor byte layouts.
2. Implement the resource-data volatility/lifetime promises from descriptor-range `DATA_VOLATILE`, `DATA_STATIC_WHILE_SET_AT_EXECUTE` and `DATA_STATIC`.
3. Add Windows tests for the real write-watch allocation capability, first-write observation, page-to-slot invalidation and observer behavior while a lease is active. Keep synthetic tracker tests distinct from OS integration tests.
4. Hand Engineer 2 the exact pre-submit lease method contract after confirming queue-side error handling and lifetime.
5. Preserve direct-indexed heap rejection until the lifetime/retirement model is independently safe.

## Descriptor copy-span and lease regression follow-up — 2768f62cd263d9ca481f3dbfe220510fd1a774c9

The next exact source head is [`2768f62cd263d9ca481f3dbfe220510fd1a774c9`](https://github.com/HelaFaye/SixEra/commit/2768f62cd263d9ca481f3dbfe220510fd1a774c9), draft PR #5. It converts `DeviceCopyDescriptors` range arrays to validated spans, preserves the null-size-array meaning of one descriptor per range, and uses checked brace initialization for vector reserve sizes. The lease/copy regression test now distinguishes an ordinary rejected copy (which must leave the pinned heap usable) from a write-watch invalidation reported against a pinned slot (which intentionally poisons the heap and is covered separately).

Exact-head [workflow #50564569532](https://github.com/HelaFaye/SixEra/actions/runs/50564569532) completed: Clang-CL=success; Compatibility docs=success; MSVC + Core Check=failure; clang-format/clang-tidy=failure. See the current handoff checkpoint below for diagnostics and ordered next steps. PR #5 remains draft; queue/fence attachment and descriptor-byte mirror population remain open.

<!-- current-descriptor-handoff:2768f62cd263d9ca481f3dbfe220510fd1a774c9 -->
## Next engineer handoff — exact source checkpoint 2768f62cd263d9ca481f3dbfe220510fd1a774c9

### Repository state and stack

- Repository: `HelaFaye/SixEra`.
- Feature branch: `feat/descriptor-mirror-runtime-20261219`.
- Exact feature head: [`2768f62cd263d9ca481f3dbfe220510fd1a774c9`](https://github.com/HelaFaye/SixEra/commit/2768f62cd263d9ca481f3dbfe220510fd1a774c9).
- Feature PR: [#5 — graphics: integrate generation-safe descriptor heap tracking](https://github.com/HelaFaye/SixEra/pull/5); draft, open, mergeable; base `feat/descriptor-record-table-20261219`.
- Required stack base: [PR #3](https://github.com/HelaFaye/SixEra/pull/3), exact head `3495633fc40acd235141db044571499626d8696d`; draft/open/mergeable. Its exact-head run #50533414407 passed MSVC + Core Check, Clang-CL, clang-format/clang-tidy and compatibility docs.
- Current PR #5 exact-head run: [#50564569532](https://github.com/HelaFaye/SixEra/actions/runs/50564569532). Results: **Clang-CL success; Compatibility docs success; MSVC + Core Check failure; clang-format/clang-tidy failure.**
- The integration docs live on `integration/victory-full-port-20261219`, current docs head `18526081d4600b3cce4c10b0a47a6e5fccb02d6a`. Its PR #1 is draft and currently `mergeable_state=dirty` against `main`; do not assume it is merge-ready or rewrite/rebase its history as a shortcut.
- Root `AGENTS.md` and the pinned VIctory source `AGENTS.md` were checked. Preserve the submodule pin `8f27949d74de1da2caf8aa597fdcd328b85ea906`; no source-submodule update or OpenEra backport is part of this task.

### What is implemented at the feature head

- Native heap tracking records logical/native/reserved capacities, per-slot generations and opaque resource-lifetime references; the tracker composes the earlier dirty-slot and descriptor-record primitives.
- Mapped device API writes and CPU descriptor copies are routed through tracker transactions. Range copies validate source/destination extents and reject overlapping or partially tracked operations.
- Root-signature 1.0/1.1/1.2 layouts retain flags and descriptor-range metadata. Graphics and compute root-table bindings are captured; static descriptor generations are checked and volatile descriptors are snapshotted at pre-submit. Directly indexed heap modes and unparsed non-null root signatures fail closed.
- `ListBindings::PrepareDescriptorLease()` returns a move-only multi-heap lease that pins descriptor slots and resource references. Active pins reject ordinary writes/copy destinations.
- Title-backed descriptor allocations are probed for write-watch. The XMem get/reset write-watch shims notify the tracker. Dirty pages invalidate every intersecting slot. A write-watch invalidation against a pinned slot poisons the heap. Copy hooks poll tracked source/destination heaps; lease preparation polls before acquisition and again after pinning.
- PR #5’s newest copy-span follow-up preserves null descriptor-size-array semantics and separates ordinary rejected-copy behavior (must not poison an otherwise valid pinned heap) from a write-watch mutation of a pinned slot (must poison).

### Exact-head CI failures to fix first

1. **MSVC + Core Check** — run job `156022542409`: C26472 at `src/Graphics/ConsoleDevice.cpp:976`, `descriptorRange.Offset = static_cast<UINT>(offset)`. The function already guards `offset > UINT_MAX`; use an approved checked/narrowing idiom at the conversion and retain the range guard.
2. **clang-tidy** — run job `156022542753`: `src/Graphics/DescriptorHeapTracker.cpp:111` flags `DescriptorSubmissionLease::Merge(DescriptorSubmissionLease&& other)` because the rvalue-reference parameter is not recognized as moved from (the implementation moves its member ranges). Review the allocation-failure strong guarantee before changing the API or implementation; its comment says neither input is consumed on allocation failure.
3. **clang-tidy** — `src/Graphics/ConsoleDevice.cpp`: line 215 and 246 need explicit parentheses around division before addition; lines 258 and 480 want pointer-deduced `auto* const`; line 340 wants `auto` for the bit-cast result; line 377 wants a const pointee for the page loop variable; line 379 wants `auto` for the bit-cast result; line 466 wants `auto` for the cast result; line 3673 wants `emplace_back(std::nullopt)` instead of `push_back`.
4. Rerun all four PR #5 checks on one exact commit. The current run is not green; do not mark PR #5 ready or merge it.

### Ordered work after CI repair

**Engineer 1 — descriptor semantics**
- Prove or disprove that the title's XALLOC allocator supplies `MEM_WRITE_WATCH` memory. The per-allocation probe detects capability; it does not add that flag to the title's allocator. Existing tests exercise tracker invalidation only, not a real Windows write-watch allocation.
- Add a Windows integration test for a real write-watch allocation, first-write detection, page-to-slot mapping, reset behavior, and a dirty page observed while a lease pins the affected slot.
- Define the native mirror behavior for direct title writes. Current write-watch only invalidates tracker state; it does not decode title bytes or populate native desktop descriptor bytes. Support a proven translation path or reject unsupported raw writes; do not guess undocumented layouts.
- Enforce `DATA_VOLATILE`, `DATA_STATIC_WHILE_SET_AT_EXECUTE`, and `DATA_STATIC` resource-data lifetime promises. Preserve rejection of direct-indexed heaps until tracked safely.
- CBV handling remains an evidence-driven audit; do not assume parser acceptance means the console's CBV write path is mapped.

**Engineer 2 — queue/fence lifetime**
- Integrate the prepared lease at common `QueueExecuteCommandLists`; the console wrapper delegates to it.
- Prepare per-list leases, merge into a batch lease and reserve queue-retention storage before native execution. Any prepare/merge failure must prevent execution and the post-execute CPU-write loop.
- Tie retention to a successful same-queue signal and retire only after completion. Track all queues that can reference the descriptor version.
- Quarantine after a possibly executed batch with failed signaling, or device removal/uncertain completion. Never infer completion from `ExecuteCommandLists` itself.
- Coordinate the raw title-write race and mirror semantics with Engineer 1: write-watch is a detection/reset mechanism, not a page-protection barrier.

### Important limitations and guardrails

- No native descriptor-byte mirror is populated for arbitrary raw title CPU writes.
- Write-watch is page-granular and can invalidate neighboring slots. It cannot prevent a CPU write that races after the last poll.
- A translated allocation that is not write-watch-enabled is unobservable and therefore fails closed at submission.
- Root-signature `DATA_*` semantics are not enforced. Queue/fence retention is not implemented.
- No live title, GPU runtime, GTA VI compatibility or performance qualification is claimed. Clang-CL and synthetic tests are not substitutes for those checks.
- Preserve all existing branches/worktrees; do not reset, force-push, or rebase the stacked PR as a shortcut. Keep the PR draft until exact-head CI is green.

## Current descriptor lease and CI checkpoint — 2026-12-21
This checkpoint supersedes the earlier pending/failing PR #5 CI notes above.
- Draft [PR #5](https://github.com/HelaFaye/SixEra/pull/5), branch `feat/descriptor-mirror-runtime-20261219`, exact head `561c7ff996442c37143977c787a02530fd010fd6`.
- Exact-head [workflow #50845026937](https://github.com/HelaFaye/SixEra/actions/runs/50845026937) completed successfully: MSVC + Core Check/CTest, Clang-CL/CTest, clang-format/clang-tidy, and compatibility docs all passed.
- The latest lease merge correction preserves the allocation-failure guarantee by preparing/copying the combined vectors before consuming the source lease; the exact-head static-analysis gate is now green. This is a CI/static-analysis result, not proof of the Windows raw-memory observer or real D3D12 path.
### Queue-facing API facts checked against the current head
- `DescriptorSubmissionLease` is move-only. Its public surface includes `Merge(DescriptorSubmissionLease&&)`, `Slots()` and RAII release; the tracker provides `AcquireRanges()`.
- `ListBindings::PrepareDescriptorLease()` in `src/Graphics/ConsoleDevice.cpp` collects graphics and compute table ranges, checks expected generations, polls write-watch before and after `AcquireRanges()`, and returns the lease.
- That helper currently has no call site in the native `QueueExecuteCommandLists` path. The existing PR #10 queue retirement owner retains `CommandRecorder` segments only; it does not acquire or retain this lease.
- The current lease API has no public pre-submit revalidation method for the exact admitted snapshot. Engineer 1 must define the safe validation/poll result and failure semantics with Engineer 2 before integration; a replacement lease must not be silently reacquired after preparation.
- PR #5 and PR #10 both modify `src/Graphics/ConsoleDevice.cpp`; the combined branch must explicitly reconcile this shared file.
### Remaining Engineer 1 work
1. Define a stable queue-facing prepare-and-validate lease contract with Engineer 2. Admission must acquire the lease synchronously before the queue wrapper returns and before async preparation.
2. Keep one admitted snapshot through preparation; add same-lease pre-submit validation. Write-watch is detection/invalidation, not write protection, and cannot close a raw CPU-write race after its last poll.
3. Add Windows integration tests for a real write-watch allocation, first-write detection, page-to-slot invalidation and dirty-page behavior while a lease is pinned. Keep OS integration evidence distinct from the current synthetic tracker tests.
4. Continue enforcing root-signature `DATA_*` resource lifetime promises and audit CBV/raw descriptor semantics; arbitrary opaque native descriptor bytes remain unpopulated/unverified.
5. Do not merge PR #5 or mark descriptor parity complete merely because its component CI is green. The real queue/fence attachment and native descriptor mirror semantics remain open.
No Windows D3D12 runtime, GPU, live-title, GTA VI, Orange Pi/MI50 or performance qualification is claimed.