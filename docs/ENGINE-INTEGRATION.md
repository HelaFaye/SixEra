# SixEra engine integration design

Last revised: 2026-12-20

## End state

SixEra is one C++20 Windows x64 product on the OpenEra source foundation, with VIctory's complete compatible runtime, shader, renderer, GTA VI profile, diagnostic and optimization behaviour ported into it. It is not intended to launch an unrelated Rust runtime as a second product.

The VIctory submodule is the pinned source of truth for feature behaviour, provenance and comparison while native C++ ports are implemented. Keep the submodule immutable during a port; changes to the source reference are separate reviewed pin updates.

## Module crosswalk

| VIctory crate / app | OpenEra / SixEra native destination | Integration approach |
|---|---|---|
| `victory-core` | `src/Core`, `src/App/Settings` | Port config semantics, structured logging, repository output-path guard and asset policy into existing Core abstractions. |
| `victory-pe` | `src/Loader/PeReader`, `src/Core/ByteReader` | Compare supported PE/COFF forms, errors and parser edge cases; keep existing bounds-checked C++ parser and port missing semantics/tests. |
| `victory-loader` | `src/Loader` | Port preparation, profile selection, map/bind/start behaviour, TLS, crash reporting and import policy; preserve OpenEra tested order and C++/Windows error contracts. |
| `victory-hle` | `src/Kernel`, `src/Loader/HostModules` | Map every HLE module and export to an existing shim or a new module. Preserve import resolution precedence and pseudo-handle semantics. |
| `victory-gpu` | `src/Graphics`, plus queue support in `src/Kernel` | Port D3D12 object/command execution, descriptor state, memory tracking, write guards, submission scheduling, texture transfers and device diagnostics. |
| `victory-shader` | `src/Graphics/Rdna2Translator`, `NativeProgram`, `ShaderTranslator` | Port IR/SSA, structural transforms, resource tracing and DXIL emission. Compare instruction coverage and preserve exact semantic tests. |
| `victory-formats` | `src/Graphics/TextureLayout`, `TextureComputer`, future format/audio modules | Port texture tiling/conversion, compression and codec semantics. BCPack built-in tables are blocked by their explicit source-policy exception. |
| `victory-pipeline` | `src/Graphics/ShaderCache`, `src/App` pipeline/bake commands | Port content-addressed conversion caches, versioning, invalidation and pipeline warm-up. |
| `victory-game` | new `src/Game` or `src/Title` module | Port GTA VI profiles, build identities and title-specific patch control, with exact file-level provenance. |
| `apps/victory` | `src/App` | Port CLI commands, options, config, logs, run/census/inspect/translate/warm/replay flows to one SixEra executable. |
| `xtask` | `tools`, root CI and policy scripts | Port source policy, output-path validation, developer hooks and CI gates. |

## Integration rules

1. Inventory all exports, modules, commands, feature flags and tests in the pinned VIctory workspace. Keep a row for every item.
2. For each row, record the current OpenEra behaviour and gaps before editing.
3. Pick one owner per behaviour. Do not leave duplicate C++ paths with subtly different synchronization or persistence semantics.
4. Port source-derived algorithms with file-level provenance. Preserve author notices and source licence.
5. Translate Rust concurrency and ownership into explicit C++ RAII/lifetime/lock/fence rules. Do not mechanically translate syntax.
6. Add synthetic tests before enabling the path in the runtime.
7. Keep per-build GTA behaviour behind explicit profile selection. Generic titles must not receive GTA VI patches.
8. Run the C++ gates from OpenEra CONTRIBUTING and the new tests. Keep reference Rust checks separate and access-gated because the submodule is private.

## First parity milestones

- Loader/HLE/API parity matrix and runnable native SixEra launcher.
- D3D12 command/list/queue execution and descriptors.
- Shader compiler feature coverage and persistent cache.
- Fine-grained memory/descriptor write tracking, submission scheduling and GPU copies.
- Texture uploads/readback, sparse textures, indirect work and residency.
- GTA VI profiles and all renderer optimization switches.
- Ray tracing, ambient settling, FSR bridge, keyboard/mouse and replay/performance tooling.

## Non-goals

- Shipping the Rust and C++ engines side by side as independent products.
- Copying proprietary game assets or system binaries.
- Importing BCPack's expressly unlicensed built-in table.
- Backporting undocumented RE mappings from SixEra into OpenEra without independent OpenEra-compliant evidence.

## Descriptor runtime integration and submission lifetime

### Existing native integration surface

The current descriptor path is concentrated in `src/Graphics/ConsoleDevice.cpp`. Extend these existing seams rather than introducing a parallel subsystem:

- Heap lifecycle and title-to-host handle translation: `DeviceCreateDescriptorHeap`, `DescriptorRanges`, `PlaceInTitleMemory`, `HeapGetCpuStart`, and `StandIn::~StandIn`.
- Descriptor writes currently mapped: `DeviceCreateShaderResourceView`, `DeviceCreateUnorderedAccessView`, `DeviceCreateRenderTargetView`, `DeviceCreateDepthStencilView`, `DeviceCreateSampler`, including the console sampler adapter.
- CPU descriptor copies: `DeviceCopyDescriptors` and `DeviceCopyDescriptorsSimple`.
- Recorded binding state: `ListSetDescriptorHeaps`, `ListSetGraphicsRootDescriptorTable`, `ListSetComputeRootDescriptorTable`, root-signature tracking and draw/dispatch methods.
- Submission and queue ordering: `QueueExecuteCommandLists`, queue signal/wait and existing fence wrappers.
- Existing metadata: `ViewTargets` retains selected render-target/depth-view resource, format and sample information. Audit its behavior for descriptor copies, overwrite and heap destruction.

The branch audit did not find `CreateConstantBufferView` in the current device slot mapping. Verify whether the target console interface exposes it and whether SixEra supports it. Public D3D12 method presence is not evidence for an undocumented console vtable slot: use the recording stand-in and a controlled test application as required by the applicable repository policy. Record unsupported or unverified paths explicitly.

### Heap and slot identity

A descriptor heap owner must carry a stable identity independent of raw CPU/GPU handles, a device/heap lifetime generation, heap type, queried increment, requested logical descriptor count, actual host-backed count, and internal reserved ranges. The existing title range may be larger than the host-backed heap when host capacity is capped; bounds must use the actual usable backing, excluding internal ShaderMemory reservations.

Use a per-heap record/dirty domain or an explicitly collision-free composite key. PR #3's `DescriptorRecordTable` indexes slots and stores a 64-bit key; it does not itself contain heap identity or the associated descriptor/resource record. Slot generations advance on successful replacement/write and copy destination publication. Heap destruction invalidates the heap epoch. Record allocator-driven slot free/reuse only where the actual allocator/interception boundary makes it observable; D3D12 has no generic API for freeing one descriptor slot. Generation exhaustion must retire/fail the identity rather than silently wrap into a previously valid generation.

Descriptor values are opaque driver-defined data. Never dereference handles, inspect their target memory, serialize opaque descriptor bytes, or model descriptors as trivially copyable C++ structs. Use the D3D12 descriptor creation/copy APIs. Keep resource ownership separate: descriptors and handles do not keep heaps or referenced resources alive for the application.

### CPU descriptor-copy contract

The current native path uses CPU-timeline `ID3D12Device::CopyDescriptors` and `CopyDescriptorsSimple`. Preserve the public D3D12 contract:

- Source and destination descriptor totals must match; source and destination range segmentation need not match. Correctly expand sparse-to-contiguous and contiguous-to-sparse copies.
- A null range-size array means every corresponding range has size one.
- Source and destination heap types must match the supplied `D3D12_DESCRIPTOR_HEAP_TYPE`. CPU-copy source ranges must come from non-shader-visible heaps; destination ranges may target shader-visible or non-shader-visible heaps.
- Source and destination ranges must not overlap. Such overlap is invalid and produces undefined results; do not emulate it as `memmove`. Reject malformed/overlapping operations in the shim/tracker with a diagnostic and no partial metadata publication. Also reject conflicting destination/destination range overlap conservatively.
- Source ranges may be segmented independently; validate integer overflow, range edges, heap identity, type and actual capacity before publishing dirty slots.
- CPU descriptor calls can run free-threaded only in the absence of conflicting CPU/GPU accesses. Serialize conflicting access to the same locations and coordinate CPU updates with in-flight command lists using the required queue/fence synchronization.

GPU-timeline descriptor-copy APIs are a distinct D3D12 feature path. Check whether the pinned Windows SDK and supported device interfaces expose them, then record one of: implemented and tested, explicitly unsupported, or not present in the supported SDK. Do not label CPU device copies as GPU-timeline support.

### Command-list snapshot semantics

For each command list, track the shader-visible CBV/SRV/UAV and sampler heaps, heap identity/generation, GPU handle bases, root signature, and graphics/compute root-table handles. Resolve table ranges from the bound root-signature layout, including range flags and static/volatile descriptor promises; do not assume that a CPU snapshot taken at bind time is always the descriptor content that execution must observe.

A `SetDescriptorHeaps` call unsets the previously bound heaps. Descriptor-table state is undefined after the heap change until the relevant tables are rebound. Reset and bundle paths must preserve the applicable D3D12 rules. The lease must cover all descriptor/resource versions that the submitted batch can legally access, not merely the most recently bound table.

### Shared descriptor submission lease

Engineer 1 owns descriptor validation, snapshot/resource retention and the descriptor-specific lease API. Engineer 2 owns scheduling, queue selection, execution, fence signaling and invocation at the pre-submit boundary. Before either edits shared integration files, agree in writing on the concrete interface and error contract.

The lifecycle is:

1. **Prepare:** immediately before submission, Engineer 1 validates the recorded batch's descriptor heap/table references and generations, resolves the descriptor versions required by the root-signature semantics, and returns an opaque move-only lease holding all required heap, descriptor-version and resource references. Failure prevents the batch from being submitted.
2. **Execute:** Engineer 2 submits the command lists to the selected D3D12 queue. `ExecuteCommandLists` returns `void`; do not treat the absence of an HRESULT as proof of GPU completion.
3. **Fence marker:** after the batch on that same queue, Engineer 2 signals a monotonically increasing fence value. Bind the lease to that queue/fence/value. If multiple queues can access the same underlying descriptor/resource version, retain it until every relevant queue completion point is satisfied, or until a documented aggregate fence proves the same.
4. **Retire:** Engineer 1 releases/recycles eligible descriptor versions, heaps and referenced resources only after all associated completion points report completion.
5. **Cancel/error:** a lease abandoned before queue execution can be cancelled and released. If execution may have reached a queue but its signal fails or device removal occurs, quarantine the lease/resources; never infer that they are idle from a failed signal. Release only after the device-removal and teardown path establishes that outstanding GPU work can no longer reference them.

No thread may wait for a GPU fence while holding descriptor slot guards or heap metadata locks. Document one global lock order for heap and striped slot locks; acquire multiple heap/slot locks in canonical order and avoid callback/re-entry while holding them. This lifecycle is the shared acceptance contract for both engineer workstreams.

### Public D3D12 references used for this contract

- [Direct3D 12 Resource Binding Functional Specification](https://microsoft.github.io/DirectX-Specs/d3d/ResourceBinding.html) — descriptor opacity/lifetime, CPU and GPU descriptor copies, overlap, CPU/GPU synchronization and heap-binding state.
- [ID3D12Device::CopyDescriptors](https://learn.microsoft.com/en-us/windows/win32/api/d3d12/nf-d3d12-id3d12device-copydescriptors) and [CopyDescriptorsSimple](https://learn.microsoft.com/en-us/windows/win32/api/d3d12/nf-d3d12-id3d12device-copydescriptorssimple) — public CPU-copy parameters and source/destination constraints.
- [Creating Descriptor Heaps](https://learn.microsoft.com/en-us/windows/win32/direct3d12/creating-descriptor-heaps) — handle semantics, descriptor heap capacities and lifetime.
- [SetDescriptorHeaps](https://learn.microsoft.com/en-us/windows/win32/api/d3d12/nf-d3d12-id3d12graphicscommandlist-setdescriptorheaps) — heap replacement and descriptor-table state.
- [Creating and Recording Command Lists and Bundles](https://learn.microsoft.com/en-us/windows/win32/direct3d12/recording-command-lists-and-bundles) — command-list object lifetime and application-owned resource retention.

### Native descriptor transaction contract — implementation status

The current PR #5 implementation uses per-heap exclusive access for native writes/copies and shared access for snapshots/drains. Multi-heap `CopyDescriptors` batches lock all participant heaps before the native call and publish destination versions afterward. The tracker stores opaque resource lifetime references, not descriptor bytes. The native mirror heap population, command-list root-table snapshot semantics and queue/fence lease association remain to be integrated; this contract is a staged implementation rather than a completion claim.

### Descriptor implementation checkpoint — PR #5

At successor head `b4fb617c3586d78b19f661a7f8830af18f6770f2`, the current descriptor owner extends the existing `ConsoleDevice.cpp` stand-in path for heap lifetime, mapped descriptor writes and CPU descriptor copies. Native API writes/copies and tracker publication run under per-heap access transactions; multi-heap copy batches lock in stable order and propagate `ViewTargets` metadata. The tracker records descriptor generations and resource lifetime tokens, not opaque descriptor bytes. Exact-head [workflow #50548904528](https://github.com/HelaFaye/SixEra/actions/runs/50548904528) is in_progress/pending. Build and test (MSVC + Core Check): completed/failure; Build and test (Clang-CL): in_progress; clang-format and clang-tidy: completed/failure; Compatibility docs: completed/success Root-table metadata and actual mirror storage are not yet implemented, and the move-only submission lease is not yet attached to queue/fence completion.

### Descriptor runtime status — c98b0c860a7763d7b826af8f83736b3cfbf55bdc

The current PR #5 implementation integrates tracked native heap lifetime, mapped API writes and CPU descriptor copies into the existing D3D12 stand-in methods. Per-heap transactions serialize native operations with dirty/generation publication; multi-heap copy transactions lock their participants in stable order. [Workflow #50549303123](https://github.com/HelaFaye/SixEra/actions/runs/50549303123) in_progress/pending; Build and test (MSVC + Core Check)=in_progress/pending; Build and test (Clang-CL)=in_progress/pending; clang-format and clang-tidy=in_progress/pending; Compatibility docs=completed/success. The root-signature/table, actual opaque mirror and queue/fence-retirement stages remain unimplemented.

### Descriptor implementation update — e0c616a826c1e5b47bec58563795fb406bb111f6

PR #5 integrates native heap lifetime, mapped API writes and CPU descriptor copies into the existing `ConsoleDevice.cpp` path. Heap-range registration rejects overlap/overflow; native writes/copies execute in tracker transactions; multi-heap copy batches lock participants in stable order; RTV/DSV metadata is propagated separately from other heap types. No exact-head workflow run is visible yet. Root-table semantics, actual mirror population and queue/fence lease association remain unimplemented.

## Concrete descriptor lease API and queue boundary — d9886bf293185f0857719cf09bbd8e827bc1833b

PR #5 current descriptor head is [`d9886bf293185f0857719cf09bbd8e827bc1833b`](https://github.com/HelaFaye/SixEra/commit/d9886bf293185f0857719cf09bbd8e827bc1833b). The descriptor-side preparation API is now concrete but not wired into queue submission.

- `ListBindings::PrepareDescriptorLease() const noexcept`: validates all descriptor-table parameters represented by the parsed graphics/compute root signatures and returns an optional move-only lease.
- `DescriptorHeapRange` plus `DescriptorHeapTracker::AcquireRanges`: takes all referenced ranges in one operation, locks unique heaps in stable owner order, and captures slot generations/resource references while every participating shared lock is held. This avoids mixing generations across independently acquired tables.
- `DescriptorSubmissionLease::Merge`: combines per-list leases before execution. The returned lease owns heap/resource references but holds no heap metadata locks.

The current source boundary is `QueueExecuteCommandLists` (around line 6058), with `QueueExecuteCommandListsConsole` delegating to it (around line 6100), and `QueueSignal` (around line 6108). The common execute wrapper currently calls native `ExecuteCommandLists` before applying queued CPU writes; there is no descriptor lease retention in either method.

The scheduler implementation must preflight and merge all leases before native execution, reserve pending-retention capacity before the call, and skip both native execution and the CPU-write post-loop if preparation fails. After native execution, retain the lease in queue-owned pending state; on a successful same-queue fence signal, bind pending leases to that fence/value. Release only after completion. Failed signal/device-removal paths quarantine rather than release. A batch with no subsequent signal remains retained until a proven-safe teardown. Keep queue execution/signal bookkeeping serialized per queue, and keep distinct retirement state per queue.

Unresolved descriptor-side cases: `RootSignatureLayout` does not yet preserve `D3D12_ROOT_SIGNATURE_FLAGS`, so direct heap indexing is not safely handled; descriptor-range volatility flags are stored but not yet enforced; mirror descriptor contents and direct title-memory writes are not yet represented. The current exact-head [workflow #50554433387](https://github.com/HelaFaye/SixEra/actions/runs/50554433387) has Compatibility docs passing while the three other jobs are running.

## Descriptor lease checkpoint — 69422f52eb9078619127de2faae47d5d862608e2

PR #5 current head [69422f52eb9078619127de2faae47d5d862608e2](https://github.com/HelaFaye/SixEra/commit/69422f52eb9078619127de2faae47d5d862608e2); exact-head [workflow #50555242433](https://github.com/HelaFaye/SixEra/actions/runs/50555242433) has compatibility docs passing with compiler/test and format/tidy pending.

The descriptor side preserves root-signature flags, rejects directly indexed root-signature modes and unparsed non-null layouts, and prepares move-only leases across graphics/compute root-table ranges. AcquireRanges takes coherent multi-heap snapshots, using the same shared_ptr::owner_before order as the multi-heap copy transaction. The lease remains unattached to any queue.

Engineer 2 owns the existing common QueueExecuteCommandLists pre-submit and QueueSignal fence path: preflight and merge before native execute, reserve retention before native execution, attach to same-queue fence values, retire after completion, and quarantine on uncertainty. No queue changes have been made yet.

Remaining descriptor work: enforce range volatility semantics, populate opaque mirror descriptor bytes/versioning, observe direct title-memory writes, and add runtime integration tests. Direct heap indexing stays disabled until its lifetime policy is proven.

## Descriptor semantics and queue handoff — d0aa3d21cfc7ff0738981e93f038d201e3383d20

The current descriptor successor [PR #5](https://github.com/HelaFaye/SixEra/pull/5) at [`d0aa3d21cfc7ff0738981e93f038d201e3383d20`](https://github.com/HelaFaye/SixEra/commit/d0aa3d21cfc7ff0738981e93f038d201e3383d20) now preserves root-signature flags and applies descriptor-range volatility to descriptor versions:
- Root-signature 1.0 ranges are treated with the version-1.0 volatile descriptor/data behavior.
- Root-signature 1.1/1.2 ranges without `DESCRIPTORS_VOLATILE` capture initial descriptor generations at `SetRootDescriptorTable`; a generation change before pre-submit fails closed.
- `DESCRIPTORS_VOLATILE` ranges may be updated before submission; the current slot versions are snapshotted when the lease is prepared.
- Every range is pinned across execution through `ListBindings::PrepareDescriptorLease()`; active pins prevent writes and copy destinations from changing the leased version.
- Root signatures using directly indexed descriptor heaps and unparsed non-null root signatures are rejected until those access patterns have explicit tracking.

Still open: `DATA_*` resource-data volatility promises are not enforced; opaque native mirror descriptor storage/population/versioning and direct title-memory write detection are missing. Queue code is unchanged. Engineer 2 owns the common `QueueExecuteCommandLists` pre-submit path, `QueueSignal`, queue-specific completion tracking, multi-queue retirement and quarantine. The console execute wrapper delegates to the common wrapper; integrate only once.

Exact-head [workflow #50558047728](https://github.com/HelaFaye/SixEra/actions/runs/50558047728) is running (Compatibility docs passed; MSVC + Core Check, Clang-CL and format/tidy pending).

<!-- descriptor-write-watch-checkpoint:32bf77c5fd64b5e2f551f525527d33463c9f06dd -->
## Descriptor write-watch checkpoint — 32bf77c5fd64b5e2f551f525527d33463c9f06dd

Draft PR #5 at [`32bf77c5fd64b5e2f551f525527d33463c9f06dd`](https://github.com/HelaFaye/SixEra/commit/32bf77c5fd64b5e2f551f525527d33463c9f06dd) adds a conservative observer for direct writes into translated title descriptor memory. A translated allocation is probed with `GetWriteWatch(WRITE_WATCH_FLAG_RESET)` when registered. `ListBindings::PrepareDescriptorLease()` polls/resets each referenced heap before capturing its multi-heap descriptor lease. `XMemGetWriteWatch` and `XMemResetWriteWatch` also forward dirty pages to the tracker. Dirty OS pages invalidate all intersecting descriptor slots; invalidation against an active slot lease poisons the heap. Unwatchable translated allocations fail closed.

Limitations: this detects/invalidate writes; it does not decode or populate opaque native desktop descriptor bytes. OS page granularity can invalidate adjacent descriptor slots. Write-watch is not a protection barrier and cannot prevent an unsynchronized CPU write racing after a poll. The pre-submit lease method is not yet connected to `QueueExecuteCommandLists`; Engineer 2 still owns batch lease merging, queue retention, fence-completion retirement and quarantine.

Still open: enforce root-signature `DATA_*` resource-data lifetime/volatility promises; define and populate/version native mirror descriptor bytes (or explicitly reject unsupported raw descriptor semantics); connect `PrepareDescriptorLease()` to the queue execution boundary; complete queue/fence retirement and failure recovery.

Exact-head [workflow #50563798306](https://github.com/HelaFaye/SixEra/actions/runs/50563798306) is queued at `32bf77c5fd64b5e2f551f525527d33463c9f06dd`. Do not call this head green until MSVC + Core Check, Clang-CL, clang-format/clang-tidy and compatibility docs have all passed. No live title/GPU qualification, GTA VI compatibility or performance result is claimed.

<!-- current-descriptor-handoff:2768f62cd263d9ca481f3dbfe220510fd1a774c9 -->
## Descriptor write-watch and submission handoff — 2768f62cd263d9ca481f3dbfe220510fd1a774c9

Current source is [PR #5](https://github.com/HelaFaye/SixEra/pull/5) at [`2768f62cd263d9ca481f3dbfe220510fd1a774c9`](https://github.com/HelaFaye/SixEra/commit/2768f62cd263d9ca481f3dbfe220510fd1a774c9), stacked on PR #3. The translated title descriptor allocation is probed for write-watch on registration. `XMemGetWriteWatch` and `XMemResetWriteWatch` forward dirty pages into the tracker. Root-table lease preparation polls referenced heaps before acquisition and again after pinning. `CopyDescriptorsSimple` and segmented `CopyDescriptors` poll tracked source/destination heaps before native mirror copies. Dirty pages invalidate all intersecting slots; a dirty report against a pinned slot poisons the heap. Unwatchable translated allocations fail closed.

This is not an atomic write barrier. A raw title CPU write can race after the final poll. No opaque descriptor bytes are decoded or populated into a native mirror; this path only invalidates metadata and prevents leases when the tracked state is no longer trustworthy. OS page granularity can invalidate adjacent descriptor slots.

### Queue integration contract for Engineer 2

- Use the common `QueueExecuteCommandLists` path. The console execute wrapper delegates to it; do not add a second integration.
- For each submitted list, prepare its descriptor lease immediately before native execution. Merge all list leases into one batch lease.
- If any preparation or merge fails, do not call native `ExecuteCommandLists` and do not apply the post-execute CPU-write mirror loop.
- Reserve per-queue retention capacity before native execution. `ExecuteCommandLists` returns `void`; it is not a completion point.
- Associate the batch lease with a successful same-queue fence signal. Retain independently for every queue that may reference the descriptor version; retire only after every relevant completion point passes.
- If execution may have occurred but signaling fails, or device removal makes completion uncertain, quarantine the lease. Do not release it early.
- Coordinate with Engineer 1 on the outstanding raw title-write race and descriptor-byte mirror semantics before claiming full descriptor lifetime correctness.

Exact-head [PR #5 workflow #50564569532](https://github.com/HelaFaye/SixEra/actions/runs/50564569532) completed with Clang-CL/docs success and MSVC/Core Check plus clang-tidy failure. No queue/fence code has been committed. No live-title/GPU qualification is claimed.


## Descriptor admission versus asynchronous pre-submit — 2026-12-19

The current PR #5 descriptor head is [`6a9c89ad3a22b68e8e78898298569cffb7dc68f3`](https://github.com/HelaFaye/SixEra/commit/6a9c89ad3a22b68e8e78898298569cffb7dc68f3). Its latest exact-head [workflow #50590261816](https://github.com/HelaFaye/SixEra/actions/runs/50590261816) is pending; all four jobs were queued at last inspection. The preceding failed build/lint findings and correction sequence are recorded in `docs/SIXERA-PORTING-PROGRESS.md`.

### Current lease payload

`DescriptorSubmissionLease` retains tracker heap/slot state, slot generations and opaque resource lifetime references. It does not create or retain immutable native descriptor bytes or a populated descriptor-mirror version. A lease must not be described as preserving the descriptor contents the GPU will read until mirror storage/population/versioning exists and is included in the retained payload.

### Required scheduler handoff point

The independent `SubmissionScheduler` calls `PreparedSubmission::BeforeSubmit` from its single ordered submitter after worker preparation. That callback is too late to perform the first descriptor lease acquisition: queue admission has already returned to the title, which may perform descriptor writes before the asynchronous submitter reaches the callback.

For the integration boundary, require:
- **Synchronous admission:** before `QueueExecuteCommandLists` returns, acquire/validate the descriptor lease for the complete owned batch and move it into that batch's retained state.
- **Asynchronous preparation:** carry the already-acquired move-only lease unchanged with the batch through bounded worker preparation.
- **Ordered pre-submit:** `BeforeSubmit` may revalidate/consume the admitted snapshot and fail closed before native execution; it must not be the first point that pins slots.
- **GPU lifetime:** after execution, associate retention with successful same-queue fence markers; retire only when all relevant queue completions pass. Quarantine on uncertain post-execute signaling or device-removal failure.

This is the required design resolution for the open Engineer 2 timing question; it is not yet an implemented queue integration or proof of agreement on a shared API. Engineer 1 owns descriptor snapshot/lease semantics, while Engineer 2 owns the queue admission/scheduler/fence path. Do not edit shared queue or command-list integration files until both workstreams have agreed on the concrete signature, ownership transfer, cancellation and error/quarantine behavior.

### SixEra/OpenEra separation

OpenEra's [PR #25](https://github.com/HelaFaye/OpenEra/pull/25) is documentation-only and its exact-head [workflow #50536708366](https://github.com/HelaFaye/OpenEra/actions/runs/50536708366) passed all four OpenEra CI gates. Its original `CONTRIBUTING.md` remains authoritative. The private VIctory-derived descriptor tracker and its undocumented source mappings remain SixEra-only; a direct backport is not eligible without an independent OpenEra provenance/evidence review under that original policy.

## Engineer 2 scheduler Stage 1 checkpoint — 2026-12-20
[PR #7](https://github.com/HelaFaye/SixEra/pull/7) now carries the bounded preparation/FIFO scheduler on the current integration base. Current branch head is `206692a93bd2a41f0c715a0085be5eb9e6813b38`; it is a normal merge-forward commit whose second parent is the current integration tip `18526081d4600b3cce4c10b0a47a6e5fccb02d6a`. The branch is 33 commits ahead and zero behind, and GitHub reports it mergeable (the PR remains draft).
Exact-head [run #50568516149](https://github.com/HelaFaye/SixEra/actions/runs/50568516149) passed MSVC + Core Check build/tests, Clang-CL build/tests, compatibility documentation and clang-format/clang-tidy. The code remains an isolated primitive: no per-list title command recording/replay, native D3D12 queue sequencing, descriptor lease invocation, GPU fence retirement or device-removal quarantine has been added. `Wait()` is CPU callback disposition only.
The next integration gate is an owned per-list operation format and replay tests. After that, add the ordered per-queue Execute/Wait/Signal/Present coordinator and fence-based resource retention. Engineer 1's descriptor lease must be prepared at the agreed pre-submit boundary, merged for the submitted batch and retained until every relevant queue completion point is proven. Failed signaling or device removal must quarantine potentially in-flight resources. These remain separate gates; the current CI result is host build/test evidence only.
## Engineer 2 Stage 2A recorder foundation — 2026-12-20
The separate Stage 2 branch `feat/command-recording-stage2-20261220` adds a generic, bounded per-list `CommandRecorder` primitive and synthetic tests. It is based on the exact-green Stage 1 PR #7 head `c97b3c926ffa138079fb0e2acd55fb67cbc0c73e`. The recorder accepts move-only callables, owns their call-time captures, seals immutably, and replays serially in call order. A shared atomic recording budget accounts for node size and caller-declared dynamic capture storage and is held until the recorder is destroyed.
No `ConsoleDevice.cpp` call sites have been converted, no native list operation is replayed, and no scheduler integration is present. Stage 2B must convert the selected vtable methods as one ordered boundary, deep-copy pointer-backed inputs, retain COM resources and preserve binding/target/state bookkeeping; partial deferral would reorder operations. Stage 3 connects worker preparation/replay to the queue scheduler and holds recording/resource lifetime until fence completion. D3D12 allocator association and reset constraints are explicit requirements for the Stage 2B/Stage 3 design.