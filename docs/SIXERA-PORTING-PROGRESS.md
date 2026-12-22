# SixEra porting progress

Last updated: 2026-12-21 (DirectStorage telemetry CI and profile-consumer checkpoint)

## Mission and architecture

SixEra is the GTA VI-focused VIctory implementation on the OpenEra C++20 / Windows x64 / D3D12 foundation. The objective is full viable VIctory feature parity, including GTA VI-specific renderer/runtime behaviour. The intended product is one native C++ runtime, not a Rust runtime launched alongside OpenEra.

OpenEra remains a separate general GameCore project governed by its original `CONTRIBUTING.md`. SixEra-only VIctory-derived work is not automatically eligible for OpenEra.

## Source and repository state

- OpenEra base: `4512c123b1c4330e91daa361ebd2cc5c04b63573`.
- History-preserving SixEra import commit: `99f2075ceb2d66d86c1924bacd3a960df9c348de`; its second parent is the exact OpenEra base.
- VIctory reference: private submodule `vendor/VIctory`, pinned to `8f27949d74de1da2caf8aa597fdcd328b85ea906`.
- The pinned source root `AGENTS.md` was read directly from `HelaFaye/Belobug-HUD-Audit-Handoff` at that commit (blob `d831e4535d607f28ff68e0b9cb3c95df9a961212`). A recursive tree check found no nested `AGENTS.md` files at the pin.
- Also inspected pinned source `README.md` (blob `ef201af2d3a86258ef591b127efe6b683567a897`), `docs/architecture.md` (`90baaf9b6648ef3d8e017605ffbb0abdc138b3d8`), `docs/findings.md` (`6ad9b32b11b8bc1b9e827fb22c09829f807bdac5`), `docs/replay.md` (`11c01d65f397753e6231603116efc853871cf78a`) and `docs/asset-policy.md` (`e895aade40fa26890ac1c80aee6727530a779ec1`). The submodule pin stays fixed during current ports; source-side implementation still requires authorized submodule initialization for local builds/tests.
- Preserve one native C++ product. The Rust tree remains a pinned, immutable implementation/reference and provenance source while ports are under review.

## Current exact-head pull requests

| PR | Branch / exact head | Scope | Exact-head CI |
|---|---|---|---|
| [#1](https://github.com/HelaFaye/SixEra/pull/1) | `integration/victory-full-port-20261219` / pre-review docs head `1a6170b34add5c65ccaa0e028c467a1f6682b8e7` | OpenEra ancestry, policies, VIctory pin, parity inventory and engineer handoffs | Exact-head [#50536613267](https://github.com/HelaFaye/SixEra/actions/runs/50536613267): all four jobs passed (MSVC + Core Check, Clang-CL, clang-format/clang-tidy, compatibility docs). Older [#50536443247](https://github.com/HelaFaye/SixEra/actions/runs/50536443247) was cancelled and is superseded. The documentation revision recorded below needs its own exact-head validation. |
| [#2](https://github.com/HelaFaye/SixEra/pull/2) | `feat/descriptor-dirty-set-20261219` / `554a9948f2740594c6e01b689a8be1b2d314e88f` | Atomic dirty-slot bitmap and synthetic concurrency/bounds tests | [#50532841793](https://github.com/HelaFaye/SixEra/actions/runs/50532841793): all four jobs passed. |
| [#3](https://github.com/HelaFaye/SixEra/pull/3) | `feat/descriptor-record-table-20261219` / `3495633fc40acd235141db044571499626d8696d` | Generation-keyed descriptor records and 16,384 striped locks | [#50533414407](https://github.com/HelaFaye/SixEra/actions/runs/50533414407): all four jobs passed. |

All three SixEra PRs are currently open drafts and reported mergeable. Keep the integration sequence #1 → #2 → #3. PR #2/#3 are host-CI-verified data structures only; they are not a wired descriptor mirror, D3D12 heap lifecycle implementation or demonstrated optimization.

## Cross-repository handoff state

- OpenEra boundary handoff: [PR #25](https://github.com/HelaFaye/OpenEra/pull/25), currently open/draft/mergeable. Its latest update has CI run [#50535088710](https://github.com/HelaFaye/OpenEra/actions/runs/50535088710); at the last inspection clang-format/clang-tidy and compatibility-doc jobs were green, while MSVC and Clang-CL were still running. OpenEra's original contribution policy remains unchanged.
- Belobug source handoff: [PR #9](https://github.com/HelaFaye/Belobug-HUD-Audit-Handoff/pull/9), current head `b0ec9b8bbae497db1fb17754c28e98fe907f3cb6`. Exact-head workflow [#50535652005](https://github.com/HelaFaye/Belobug-HUD-Audit-Handoff/actions/runs/50535652005) failed Default tests, Diagnostics tests, Clippy and aggregate `check`; prior runs [#50535555013](https://github.com/HelaFaye/Belobug-HUD-Audit-Handoff/actions/runs/50535555013), #50534044666, #50533747359 and #50530906986 fail the same job set. Connected log downloads returned `BlobNotFound`; root cause remains unknown. Engineer 2 owns source reproduction/triage.

## Delegated engineering ownership

Two parallel work packages are assigned. The names below are role labels; map them to the two engineer accounts outside the repository.

- **Engineer 1 — descriptor runtime integration:** owns the successor to PR #3: compose the dirty-slot and generation-record primitives into the native D3D12 descriptor heap/mirror lifecycle, write/copy interception, draw-time synchronization, fence-safe reuse and descriptor tests. Handoff: [HANDOFF-ENGINEER-1-DESCRIPTORS-2026-12-19.md](HANDOFF-ENGINEER-1-DESCRIPTORS-2026-12-19.md).
- **Engineer 2 — submission pipeline and source validation:** owns the independent thin-list/parallel-preparation/asynchronous-submit workstream, D3D12 queue/fence ordering, and diagnosis of Belobug PR #9's repeated CI failures at the exact revisions. Handoff: [HANDOFF-ENGINEER-2-SUBMISSION-2026-12-19.md](HANDOFF-ENGINEER-2-SUBMISSION-2026-12-19.md).

**Shared contract:** Engineer 1 defines the descriptor pre-submit synchronization API; Engineer 2 owns the scheduler insertion point and invokes it before submitting the matching command batch. Agree on its signature, thread/lifetime guarantees and failure behavior before editing shared runtime files. Keep the two feature branches independent; neither may amend PR #2/#3.



### Engineer 1 — descriptor mirror integration

Owns the runtime path after the two data-structure PRs: descriptor heap lifecycle, descriptor creation/write/copy detection, generation invalidation on slot reuse, descriptor mirror/journal, dirty-slot draining at draw/table binding, fence-safe resource retirement and descriptor-specific regression tests. Start the successor branch from PR #3's head; do not amend the #2/#3 branches.

### Engineer 2 — submission pipeline and source validation

Owns the independent list-recording/parallel-preparation/asynchronous-submit path, bounded worker scheduling, queue/fence ordering, D3D12 device-removal and shutdown handling. Start from the current integration head, not Engineer 1's descriptor branch. Also owns Belobug PR #9 CI/source-baseline triage and the evidence-backed report/fix proposal.

### Interface and conflict rule

Engineer 1 owns the descriptor synchronization hook and descriptor state contract. Engineer 2 owns the scheduler insertion point and invokes the hook before submitting the corresponding command batch. Agree on signature, ordering, thread-safety, lifetime and error propagation before shared integration edits. Keep implementation files separate and coordinate unavoidable shared-file adapters.

## Licence and clean-room constraints

- Preserve GPL-3.0-or-later notices, per-file authorship and commit provenance for every source-derived port.
- Belobug identifies `crates/victory-formats/src/bcpack-tables.bin` (77,982 bytes) as outside its repository licence. Do not copy, redistribute or link it into SixEra absent separate permission or a lawful replacement.
- Do not commit game executables, assets, shader dumps, memory dumps, screenshots, proprietary binaries, private SDK material, firmware, keys or certificates.
- FSR runtime binaries remain external unless redistribution rights are separately verified.
- SixEra's title-specific work does not relax OpenEra's original clean-room rules. No blanket backport is authorized.

## Verification limits

- PR #1 verifies the imported OpenEra C++ base and repository documentation only.
- PR #2/#3 verify descriptor data structures under host CI only.
- The private Rust submodule was not fetched/tested by the SixEra Actions run; Engineer 2 must obtain authorized read access and record source test results separately.
- No full VIctory runtime parity port is complete.
- No GTA VI boot, renderer correctness, ray tracing, input compatibility, visual correctness, frame time or performance gain has been demonstrated by SixEra.
- No physical hardware qualification has been performed.

## Review and integration order

1. Maintainers review PR #1, then PR #2, then PR #3, preserving the stacked dependency.
2. Engineer 1 develops the descriptor integration successor on top of PR #3 without rewriting the prior branches.
3. Engineer 2 develops the submission pipeline from the integration branch in parallel; synchronize its pre-submit contract with Engineer 1.
4. Merge the two new runtime paths only after individual exact-head CI is green and combined descriptor/queue/fence/lifetime tests pass.
5. Keep Belobug PR #9 open until Engineer 2/source maintainers diagnose the repeated failures and the source checks pass.
6. Update the parity matrix for every port. Never equate host CI with GTA VI verification or measured performance.

## Next milestones after these two work packages

1. Unified/physical-memory write guards, alias tracking, shader-write relay/landing and GPU-side copy/fill steps.
2. Texture upload/readback, delayed resource publication, sparse streaming, residency and CPU-visible coherence.
3. Shader SSA/IR, resource tracing, DXIL emission, pipeline and shader cache parity, scan/warm and replay.
4. GTA VI profiles, renderer patches, keyboard/mouse/controller mapping, ray tracing/ambient and external FSR bridge.
5. CLI census/inspect/translate/warm/replay and diagnostics parity.

## Descriptor runtime review — tracker foundation started; native D3D12 wiring pending
### Tracker implementation update — 2026-12-19

- Successor branch: `feat/descriptor-mirror-runtime-20261219`, created from PR #3's exact feature head `3495633fc40acd235141db044571499626d8696d`.
- Draft integration PR: [#5](https://github.com/HelaFaye/SixEra/pull/5), based on `feat/descriptor-record-table-20261219`. Current head: `a93a0ee221460f90d3ee70443acf1ab9c131f0e3`.
- PR #5 adds `DescriptorHeapTracker`, composing #2's dirty set and #3's record table; logical/native/reserved-capacity accounting; generated heap IDs when not supplied; generation-checked per-slot resource references; snapshots and a move-only submission lease; metadata-copy validation; synthetic tests and CMake registration.
- Exact-head workflow [#50546594463](https://github.com/HelaFaye/SixEra/actions/runs/50546594463) is in progress. It is not yet a pass.
- Superseded first attempt [#50546124141](https://github.com/HelaFaye/SixEra/actions/runs/50546124141) exposed clang-format violations, MSVC Core Check C26456 warnings, a test that retained its own caller `shared_ptr`, and a concurrent-drain test that incorrectly expected the final drain alone to contain previously drained slots. These were corrected in `a93a0ee...`; the replacement run is authoritative.
- This is a tracker/lease foundation only. It does not yet create/copy native mirror descriptors, hook native heap creation/destruction, intercept native descriptor writes/copies, propagate `ViewTargets` metadata, capture root-signature descriptor ranges, or attach leases to queue/fence completion. No GPU or title test is claimed.


### Verified repository baseline

The existing implementation already has concrete integration seams in `src/Graphics/ConsoleDevice.cpp`:

- `DeviceCreateDescriptorHeap`, `DescriptorRanges`, `PlaceInTitleMemory`, and `StandIn::~StandIn` cover native heap creation, title-handle translation and current destruction.
- Device methods currently mapped include SRV, UAV, RTV, DSV and sampler creation, plus `DeviceCopyDescriptors` and `DeviceCopyDescriptorsSimple`.
- `ListSetDescriptorHeaps`, graphics/compute root-table binding, draw/dispatch methods and `QueueExecuteCommandLists` provide the current command-list/submission path.
- `ViewTargets` already tracks resource/format/sample metadata for views. Descriptor-copy propagation or invalidation of this metadata must be audited.
- `CreateConstantBufferView` is not currently present in the device slot mapping inspected on this branch. Its availability and interface mapping are an explicit audit item; do not guess a console-only slot.
- `PlaceInTitleMemory` allocates from the requested title capacity, while the host descriptor heap may be capped and may reserve internal ShaderMemory views. Logical capacity, native-backed capacity and reserved capacity must be tracked independently.

### Primitive status and concurrency caveats

- PR #2 provides an atomic dirty-slot bitset; PR #3 provides generation-keyed per-slot keys and striped guards. Both pass their exact-head four-job workflows.
- `DescriptorDirtySet::Take()` exchanges words individually; it is not a single heap-wide atomic snapshot.
- `DescriptorRecordTable::Get()` reads the atomic 64-bit key only. It is not a coherent snapshot of external resource/descriptor metadata. Publish and inspect associated per-slot state under the appropriate slot guard.
- PR #5 now adds a tracker layer for heap identity, actual-backed slot bounds, per-slot generations, resource-reference snapshots and a move-only lease. It does not contain opaque native descriptor contents or create a mirror heap; native D3D12 integration remains unwired.
- Command-list root-table snapshots, native write/copy interception, queue association and fence-based retirement remain outstanding. No GPU or title test is claimed.

### Shared implementation gates

1. Keep Engineer 1/Engineer 2's move-only lease and per-queue fence contract synchronized; do not edit shared scheduler files without the agreed interface.
2. Wire the tracker into native heap creation/destruction with stable lifetime ownership and requested/native/reserved capacity.
3. Intercept supported native API descriptor writes and CPU copies, and propagate/invalidate `ViewTargets` metadata.
4. Track command-list heap/root-table bindings and resolve root-signature range/volatility semantics.
5. Add actual native descriptor mirroring/versioning and queue/fence-scoped retention/deferred retirement, including multi-queue and failed-signal/device-removal cases.
6. Complete shim-level, synthetic concurrency/lifetime and available Windows D3D12 integration tests.
7. Only then add the descriptor journal and title descriptor-store interception.

### Unresolved items / blockers

- Source-instructions access is no longer a blocker: the sole root `AGENTS.md` at the pinned VIctory commit was read directly from the source repository and the recursive tree contained no nested `AGENTS.md`. Engineer 1 must still initialize the authorized private submodule locally to inspect source files and run the prescribed Rust/Windows checks.
- Confirm the pinned Windows SDK / supported device interface for GPU-timeline descriptor-copy APIs; do not conflate these with the existing CPU-timeline device copy methods.
- Establish how the title/native allocator signals per-slot free/reuse. D3D12 exposes heap lifetime, not a generic per-slot free operation. If no allocator/interception signal is observable, record the limitation rather than inventing a free hook.
- The prior integration documentation head `abac7551f418684f3cabdb7b4ac4044a3cd15ce6` passed all four jobs in [#50545448096](https://github.com/HelaFaye/SixEra/actions/runs/50545448096). Later docs-only checkpoints are recorded below; this PR #1 docs revision requires its own exact-head workflow. PRs #2/#3 remain separate and unchanged.

### OpenEra backport gate

Only changes independently compliant with OpenEra's original `CONTRIBUTING.md` may be backported. Each candidate requires a separate evidence/provenance review and the full applicable OpenEra gates. SixEra licensing, a green SixEra workflow, or VIctory GPL compatibility does not waive that requirement.

<!-- descriptor-runtime-native-status:0af01708e4f287670c9f9c8b13f03a358cd6b84d -->
## Descriptor runtime implementation update — 2026-12-19

- Successor branch: `feat/descriptor-mirror-runtime-20261219`, created from PR #3's exact head `3495633fc40acd235141db044571499626d8696d`.
- Draft PR: [#5](https://github.com/HelaFaye/SixEra/pull/5), based on `feat/descriptor-record-table-20261219`; exact current head: `0af01708e4f287670c9f9c8b13f03a358cd6b84d`.
- Native heap lifecycle is now connected to the existing `ConsoleDevice.cpp` stand-in. Each tracked heap retains the native `ID3D12DescriptorHeap` and title allocation through a shared lifetime owner; heap identity, type, increment, logical capacity, native capacity and internal reserved capacity are recorded.
- Existing SRV/UAV/RTV/DSV/sampler write shims (including the special buffer-SRV-at-address path) resolve to tracked slots, retain referenced COM resources and publish slot generations/dirty marks. CBV is still not mapped in the current stand-in table and remains an evidence-driven audit item.
- CPU `CopyDescriptorsSimple` and segmented `CopyDescriptors` are being tracked. The batch path expands independent source/destination ranges, honors null-size-array one-descriptor semantics, validates equal totals, heap type/visibility/backing, rejects source-destination overlap and duplicate destinations, retains source resources, and propagates/clears `ViewTargets` metadata.
- Native descriptor operations are executed inside the tracker transaction. Writers/copies take exclusive heap access; snapshots and drains take shared access. Multi-heap copy batches lock participating heaps together, execute the native copy, then publish the destination versions. Any partial/uncertain destination state is poisoned rather than exposed as valid.
- Added deterministic tests for heap capacity, generation changes, resource/heap lease retention, concurrent writers/drains, simple metadata copy, multi-heap copy batches, overlap and duplicate-destination rejection.
- Exact-head CI: Workflow [#50548150278](https://github.com/HelaFaye/SixEra/actions/runs/50548150278) is in_progress/pending; Build and test (MSVC + Core Check): in_progress; Build and test (Clang-CL): in_progress; clang-format and clang-tidy: completed/failure; Compatibility docs: completed/success.
- Reported job state: Compatibility docs=completed/success, clang-format and clang-tidy=completed/failure, Build and test (MSVC + Core Check)=in_progress/pending, Build and test (Clang-CL)=in_progress/pending
- This is not yet a complete native mirror/runtime path. Still outstanding: explicit native descriptor mirror storage/copying and mirror versioning, command-list root-table capture/resolution from full root-signature ranges/volatility, descriptor-store write-watch for direct title-memory writes, queue/fence lease attachment with Engineer 2, multi-queue deferred retirement and device-removal quarantine, and Windows D3D12 shim integration coverage.
- No GTA VI compatibility, game rendering, GPU performance or hardware result is claimed.

<!-- descriptor-runtime-native-status:b4fb617c3586d78b19f661a7f8830af18f6770f2 -->
## Descriptor runtime progress — exact implementation head b4fb617c3586d78b19f661a7f8830af18f6770f2

- Successor: [PR #5](https://github.com/HelaFaye/SixEra/pull/5), branch `feat/descriptor-mirror-runtime-20261219`, based on PR #3's exact head `3495633fc40acd235141db044571499626d8696d`.
- Current exact implementation head: `b4fb617c3586d78b19f661a7f8830af18f6770f2`.
- The tracker is connected to existing `ConsoleDevice.cpp` heap creation/destruction and title/host handle translation. A shared lifetime owner retains the native COM heap and title allocation after stand-in destruction while an existing submission lease retains the tracker.
- Supported mapped API writes (SRV/UAV/RTV/DSV/sampler, including the buffer-SRV-at-address method) resolve to heap slots, retain referenced COM resources, advance slot generation and mark dirty state. CBV remains unmapped in the observed stand-in method table; no undocumented slot is invented.
- CPU `CopyDescriptorsSimple` and `CopyDescriptors` are expanded and checked against logical/native backing, heap type, increment, visibility and range totals. Null range-size pointers mean one descriptor per range. Independently segmented ranges are supported. Source/destination overlap and duplicate destinations are rejected before native execution. Partially tracked operations fail closed.
- Native write/copy calls share the tracker access transaction with generation publication. Snapshots/drains use shared heap access; writers/copies use exclusive access. Multi-heap copies lock participant heaps in stable order. `ViewTargets` resource/format/sample metadata is propagated or cleared along with copies.
- Synthetic tests cover capacity, generation, retained heap/resource leases, concurrent writes/drains, single-heap and multi-heap copy behavior, overlap/duplicate rejection.
- Exact-head CI: Exact-head [workflow #50548904528](https://github.com/HelaFaye/SixEra/actions/runs/50548904528) is in_progress/pending. Build and test (MSVC + Core Check): completed/failure; Build and test (Clang-CL): in_progress; clang-format and clang-tidy: completed/failure; Compatibility docs: completed/success
- This does not yet constitute full descriptor parity. Outstanding: actual opaque descriptor mirror population/versioning; root signature descriptor range/static/volatile metadata and root-table binding capture; direct descriptor-store write-watch for title-memory modifications; descriptor lease submission/retirement integration with Engineer 2, including multiple queues and failed-signal/device-removal quarantine; Windows D3D12 shim integration tests.
- No actual GPU/title test, GTA VI compatibility claim, benchmark or performance claim is made.

<!-- descriptor-runtime-checkpoint:c98b0c860a7763d7b826af8f83736b3cfbf55bdc -->
## Descriptor runtime checkpoint — c98b0c860a7763d7b826af8f83736b3cfbf55bdc

- Draft successor PR [#5](https://github.com/HelaFaye/SixEra/pull/5), branch `feat/descriptor-mirror-runtime-20261219`, based on PR #3 head `3495633fc40acd235141db044571499626d8696d`.
- Native heap lifetime is connected to the existing D3D12 stand-in path; shared lifetime ownership retains the real descriptor heap COM reference and title allocation until outstanding leases release it.
- Mapped API descriptor writes (SRV/UAV/RTV/DSV/sampler, including buffer SRV-at-address) update tracked slot generations/dirty state and retain referenced COM resources. No CBV slot is invented; CBV support remains unverified in the current console slot map.
- CPU simple/ranged descriptor copies expand logical ranges independently, honor null-size-array defaults, validate totals/type/increment/visibility/backing, reject source/destination overlap and duplicate destinations, and fail closed on partially tracked operations. Multi-heap copies execute and publish under a stable ordered set of heap locks.
- Native writes/copies and metadata publication share tracker transactions; snapshots/drains use shared heap access and writes/copies use exclusive access. `ViewTargets` metadata follows RTV/DSV copies and is not altered for other heap types.
- Synthetic tests cover actual-backed capacity, generations, resource/heap lease retention, concurrency/drains, simple copies, multi-heap copies, overlap and duplicate-destination rejection.
- Exact-head CI: [Workflow #50549303123](https://github.com/HelaFaye/SixEra/actions/runs/50549303123) in_progress/pending; Build and test (MSVC + Core Check)=in_progress/pending; Build and test (Clang-CL)=in_progress/pending; clang-format and clang-tidy=in_progress/pending; Compatibility docs=completed/success.
- Still outstanding before descriptor parity: parse and retain public root-signature descriptor table layouts and static/volatile flags; capture graphics/compute root table bindings and bound heap identities; materialize/version the native mirror descriptors; directly observe title-memory descriptor stores with an evidence-based write-watch; define and integrate E2's pre-submit move-only lease/fence association, multi-queue retirement and failed-signal/device-removal quarantine; add Windows D3D12 integration tests.
- No GTA VI run, GPU hardware test, performance measurement or compatibility claim is made.

<!-- descriptor-runtime-update:e0c616a826c1e5b47bec58563795fb406bb111f6 -->
## Descriptor implementation update — e0c616a826c1e5b47bec58563795fb406bb111f6

PR #5 remains a draft successor to PR #3. Native descriptor heap creation/lifetime now retains the actual COM heap and title allocation through lease ownership. The existing ConsoleDevice API-write methods for SRV/UAV/RTV/DSV/sampler update tracked generations and resource references. CPU simple/ranged copies expand source/destination ranges independently, apply null-size-array defaults, validate totals and heap semantics, reject overlapping source/destination and duplicate destinations, and fail closed if only part of the operation is tracked. Native write/copy calls execute under tracker access transactions; multi-heap batches lock participants in stable order. Descriptor range registration rejects address overlap/overflow. RTV/DSV copy metadata is propagated through `ViewTargets`; other descriptor heap types do not touch that table.

Exact-head CI: No exact-head workflow run is visible yet.

Outstanding: public root-signature deserialization and descriptor-table range/flag capture; graphics/compute root-table binding capture and GPU-handle resolution; native opaque mirror population/versioning; direct title-memory descriptor write-watch; submission-lease association with Engineer 2's queue/fence scheduler; multi-queue retirement/device-removal quarantine; Windows D3D12 integration tests. CBV is not mapped in the existing console stand-in table and no undocumented slot has been added. No GTA VI runtime or performance result is claimed.

<!-- descriptor-runtime-checkpoint:c2e1ad44caf905369a2b8c62f16a362b5fbfec33 -->
## Descriptor runtime checkpoint — c2e1ad44caf905369a2b8c62f16a362b5fbfec33

- Successor branch: `feat/descriptor-mirror-runtime-20261219`; draft [PR #5](https://github.com/HelaFaye/SixEra/pull/5), stacked on PR #3 head `3495633fc40acd235141db044571499626d8696d`.
- Current implementation head: [`c2e1ad44caf905369a2b8c62f16a362b5fbfec33`](https://github.com/HelaFaye/SixEra/commit/c2e1ad44caf905369a2b8c62f16a362b5fbfec33).
- The tracker foundation is now connected to native descriptor heap lifetime, including the native heap COM reference and title allocation; mapped SRV/UAV/RTV/DSV/sampler writes retain referenced resources and publish per-slot generations; CPU simple and segmented descriptor copies validate ranges/totals/types/visibility/backing, reject overlap and partial tracking, and publish under ordered heap transactions. Descriptor range registration rejects address overlap/overflow. RTV/DSV copies alone propagate `ViewTargets` metadata.
- The last superseded formatter run [#50549738861](https://github.com/HelaFaye/SixEra/actions/runs/50549738861) failed on lambda/call layout; this is corrected in the latest head. The latest exact-head [workflow #50549877744](https://github.com/HelaFaye/SixEra/actions/runs/50549877744) is in progress: Compatibility docs=success; MSVC + Core Check=running; Clang-CL=running; clang-format/clang-tidy=running. Do not mark this commit green until all four jobs finish successfully.
- CI has found and corrected earlier issues in sequence: caller-owned resource reference in the lease test; drain test incorrectly expecting the final drain to include slots already returned by earlier drains; Core Check warnings for throwing lock calls and unchecked indexing; C++20 `std::span` iterator misuse; and clang-format layout. Older runs are superseded; judge only the exact current head.
- Not yet complete: no parsed public root-signature table layout/descriptor volatility metadata; no graphics/compute bound-heap and root-table capture/resolution; no opaque mirror population/versioning; no direct title-memory descriptor write-watch; no move-only lease attached to `QueueExecuteCommandLists`/queue fences; no multi-queue retirement or failed-signal/device-removal quarantine integration. No GPU/title test or GTA VI compatibility result is claimed.

<!-- descriptor-runtime-checkpoint:d9886bf293185f0857719cf09bbd8e827bc1833b -->
## Descriptor runtime checkpoint — d9886bf293185f0857719cf09bbd8e827bc1833b

- Successor branch: `feat/descriptor-mirror-runtime-20261219`; draft [PR #5](https://github.com/HelaFaye/SixEra/pull/5), based on PR #3 head `3495633fc40acd235141db044571499626d8696d`. Current implementation [`d9886bf293185f0857719cf09bbd8e827bc1833b`](https://github.com/HelaFaye/SixEra/commit/d9886bf293185f0857719cf09bbd8e827bc1833b).
- Root-signature metadata is copied into SixEra-owned layouts from versioned D3D12 deserialization for versions 1.0, 1.1 and 1.2. The copied layout records the version, parameter types/visibility and descriptor range type, count, register, space, range flags and table offset. Descriptor-table ranges reject mixed sampler/non-sampler heap types and malformed offsets.
- Command-list state now retains graphics/compute root layouts and current shader-visible view/sampler heap trackers. Root descriptor-table GPU handles resolve through the tracker using heap type, shader-visible flags, GPU base, increment alignment and usable capacity. Heap changes and root-signature changes invalidate cached table state.
- Submission preparation now exists on `ListBindings::PrepareDescriptorLease()`. It checks that each descriptor-table parameter in each parsed graphics/compute root signature has a resolved non-empty binding. `DescriptorHeapTracker::AcquireRanges()` validates every requested range, locks all unique heaps in stable shared-owner order, and captures all requested slot generations/resource references under one coherent multi-heap snapshot. The returned `DescriptorSubmissionLease` is move-only. Tests cover GPU-handle boundaries, range acquisition, multiple heaps/ranges and invalid slots.
- The descriptor-side lease is **not yet called by** `QueueExecuteCommandLists`, and no queue/fence retention or retirement has been implemented. The actual queue wrappers are identified in Engineer 2's handoff. The current queue code still calls native `ExecuteCommandLists` and then applies the list's queued `CpuWrites`.
- Remaining descriptor gaps: root-signature flags are not yet copied into `RootSignatureLayout`; direct CBV/SRV/UAV or sampler heap indexing therefore has no safe capture/retention policy. Descriptor-range volatility flags are recorded but not yet enforced. Opaque mirror descriptor population/versioning, direct title-memory descriptor write-watch and Windows descriptor-runtime integration tests remain open.
- Exact-head [workflow #50554433387](https://github.com/HelaFaye/SixEra/actions/runs/50554433387) is in progress: Compatibility docs=success; MSVC + Core Check=running; Clang-CL=running; clang-format/clang-tidy=running. Do not mark this head green until all four jobs finish successfully.
- No GPU/title runtime result, full VIctory descriptor parity, GTA VI compatibility result or performance claim is made.

<!-- descriptor-runtime-checkpoint:69422f52eb9078619127de2faae47d5d862608e2 -->
## Descriptor runtime checkpoint — 69422f52eb9078619127de2faae47d5d862608e2

- Successor branch feat/descriptor-mirror-runtime-20261219; draft [PR #5](https://github.com/HelaFaye/SixEra/pull/5), based on PR #3. Current source head [69422f52eb9078619127de2faae47d5d862608e2](https://github.com/HelaFaye/SixEra/commit/69422f52eb9078619127de2faae47d5d862608e2).
- The descriptor tracker remains connected to native heap lifetime, mapped API writes, and CPU simple/segmented copies. Heap writes/copies publish per-slot generations and retained resource references transactionally. RTV/DSV-only ViewTargets metadata propagation remains separate from tracker records.
- Root signatures 1.0/1.1/1.2 are parsed into owned layouts. The layout now preserves D3D12_ROOT_SIGNATURE_FLAGS as well as parameter/range metadata. Command-list tracking captures graphics/compute signatures, shader-visible view/sampler heaps and root-table handles. GPU handles resolve with heap-type, shader-visible, base, increment-alignment and usable-capacity checks.
- ListBindings::PrepareDescriptorLease validates resolved table state and calls DescriptorHeapTracker::AcquireRanges. It captures all referenced ranges as one coherent snapshot under shared locks, sorted by the same shared_ptr::owner_before heap order used by CopyBatchOperation. The move-only lease retains heap and slot/resource references. Directly indexed CBV/SRV/UAV or sampler heaps are explicitly rejected because their access pattern is not yet represented. Unparsed non-null root signatures also fail closed.
- The lease is still not wired into QueueExecuteCommandLists or QueueSignal; queue/fence retention and retirement remain Engineer 2's task. No queue source edits have been made on PR #5.
- Remaining descriptor gaps: root-range volatility flags are stored but not enforced; opaque mirror descriptor contents/population/versioning is not implemented; direct title-memory descriptor writes are not watched/intercepted; parser/lease Windows integration tests and GPU/title verification remain open.
- Exact-head [workflow #50555242433](https://github.com/HelaFaye/SixEra/actions/runs/50555242433) is in progress: Compatibility docs=success; MSVC + Core Check=running; Clang-CL=running; clang-format/clang-tidy=running. This head is not green until all four jobs complete successfully.
- No GPU/title runtime, full VIctory descriptor parity, GTA VI compatibility, or performance result is claimed.

<!-- descriptor-runtime-checkpoint:d0aa3d21cfc7ff0738981e93f038d201e3383d20 -->
## Descriptor runtime checkpoint — d0aa3d21cfc7ff0738981e93f038d201e3383d20

- Draft [PR #5](https://github.com/HelaFaye/SixEra/pull/5), branch `feat/descriptor-mirror-runtime-20261219`, remains stacked on PR #3's exact head `3495633fc40acd235141db044571499626d8696d`. Current source head: [`d0aa3d21cfc7ff0738981e93f038d201e3383d20`](https://github.com/HelaFaye/SixEra/commit/d0aa3d21cfc7ff0738981e93f038d201e3383d20).
- Native descriptor heap tracking covers heap lifetime/capacity, mapped SRV/UAV/RTV/DSV/sampler writes, CPU simple and segmented descriptor copies, per-slot generations, opaque resource references, overlap/partial-tracking validation, and transactional publication. RTV/DSV-only `ViewTargets` propagation remains separate.
- Root signatures 1.0/1.1/1.2 are copied into owned layouts including root flags and descriptor-table range type/count/register/space/offset/flags. Graphics/compute bindings capture the active shader-visible heaps and root-table GPU handles. Directly indexed heap modes and unparsed non-null root signatures fail closed.
- Static descriptor ranges snapshot their slot generations when the root table is set. At pre-submit, the lease checks those generations; a changed static descriptor rejects submission. Descriptor-volatile ranges take the current version at pre-submit. Both classes are pinned for the submitted lifetime. The version 1.0 defaults are treated as volatile descriptors/data.
- `ListBindings::PrepareDescriptorLease()` acquires the graphics and compute table ranges together through one coherently ordered multi-heap acquisition. It returns a move-only lease retaining heap, descriptor-version and resource references, and fails closed for invalid/untracked slots. Active leases block writes and copy destinations until released.
- Latest exact-head [workflow #50558047728](https://github.com/HelaFaye/SixEra/actions/runs/50558047728) is in progress: Compatibility docs=success; MSVC + Core Check, Clang-CL and clang-format/clang-tidy are running. Do not mark this head green until all four jobs complete.
- The previous exact-head run #50556805587 exposed (1) unchecked pin-vector access, (2) a lease test that assumed active descriptors could be replaced, and (3) 32-bit destination-index arithmetic widened too late. Those are corrected in the current head, pending exact-head verification.
- Remaining: enforce `DATA_VOLATILE` / `DATA_STATIC_WHILE_SET_AT_EXECUTE` / `DATA_STATIC` promises for the referenced resource data; populate/version actual opaque mirror descriptors; detect direct title-memory writes that bypass API hooks; connect the prepared lease to the queue pre-submit boundary; associate queue/fence completion markers; retire after all relevant queues complete; quarantine after failed signaling/device removal.
- No queue/fence code has been changed by PR #5. No GPU/live-title test, GTA VI compatibility, complete VIctory parity or performance result is claimed.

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
## Current descriptor runtime handoff — 2768f62cd263d9ca481f3dbfe220510fd1a774c9

As of 2026-12-19 (America/Los_Angeles), PR #5 is at [`2768f62cd263d9ca481f3dbfe220510fd1a774c9`](https://github.com/HelaFaye/SixEra/commit/2768f62cd263d9ca481f3dbfe220510fd1a774c9) on `feat/descriptor-mirror-runtime-20261219`, stacked on PR #3 head `3495633fc40acd235141db044571499626d8696d`. PR #3 exact-head workflow #50533414407 passed all four jobs. PR #5 remains draft/open/mergeable.

[Exact-head PR #5 workflow #50564569532](https://github.com/HelaFaye/SixEra/actions/runs/50564569532) completed: **Clang-CL passed; Compatibility docs passed; MSVC + Core Check failed; clang-format/clang-tidy failed.** MSVC reports C26472 at `src/Graphics/ConsoleDevice.cpp:976` for `static_cast<UINT>(offset)` after an explicit range guard. clang-tidy reports one rvalue-reference finding in `DescriptorSubmissionLease::Merge` and eight `ConsoleDevice.cpp` findings; details and line numbers are in the Engineer 1 handoff. This result supersedes the older “active/queued” status above.

Latest source changes include descriptor range-array validation through spans, preservation of the D3D12 null-size-array meaning, checked vector size construction, and separate regression expectations for ordinary copy rejection versus write-watch invalidation of a pinned descriptor. The latter must poison the heap; the ordinary rejected copy must leave the pinned heap usable.

The runtime still does not decode/populate opaque desktop descriptor bytes, enforce root signature `DATA_*` resource-data promises, or retain leases against queue/fence completion. Write-watch is page-granular invalidation, not a write-protection or atomicity barrier. Unwatchable title-provided allocations fail closed. No live title/GPU test has been run.


## Descriptor runtime update — 6a9c89ad3a22b68e8e78898298569cffb7dc68f3

Current draft [PR #5](https://github.com/HelaFaye/SixEra/pull/5) is at [`6a9c89ad3a22b68e8e78898298569cffb7dc68f3`](https://github.com/HelaFaye/SixEra/commit/6a9c89ad3a22b68e8e78898298569cffb7dc68f3) on `feat/descriptor-mirror-runtime-20261219`, still stacked on PR #3. It remains draft; do not merge or mark ready.

### CI correction sequence

The failed exact-head [workflow #50564569532](https://github.com/HelaFaye/SixEra/actions/runs/50564569532) identified:
- MSVC C++ Core Check C26472 for an unchecked-style arithmetic cast when assigning a validated descriptor table offset.
- clang-tidy findings in `DescriptorSubmissionLease::Merge` and `ConsoleDevice.cpp`: rvalue-parameter consumption, explicit arithmetic grouping, qualified-auto/pointer constness, cast-based type duplication and emplacement.

The correction commits on PR #5 are:
- [`cc13b37`](https://github.com/HelaFaye/SixEra/commit/cc13b37abe3fb416ae67ba65016c57ff24cc2d11): checked descriptor offset conversion, ceil-division use, type/constness/emplacement fixes.
- [`3cecf8a`](https://github.com/HelaFaye/SixEra/commit/3cecf8adb17b568e4f33a6f59b58d9728328aab7): consume the source lease only after destination storage has been copied and reserved; allocation failure leaves both leases unchanged.
- [`4219730`](https://github.com/HelaFaye/SixEra/commit/42197302f675eeff86a9a69f14394a844c8ec55c), [`60fe9dd`](https://github.com/HelaFaye/SixEra/commit/60fe9ddb82b30664fe5df87921c059f9fde01d93), [`49a7132`](https://github.com/HelaFaye/SixEra/commit/49a7132a60530ff59ade605a7912a4ae93a36b4a), and [`6a9c89a`](https://github.com/HelaFaye/SixEra/commit/6a9c89ad3a22b68e8e78898298569cffb7dc68f3): require a non-null native callback/context, make native-write completion explicit, poison on a callback-reported failure or exception, and add a regression that prevents metadata publication when no native write occurs.

Exact-head [workflow #50590261816](https://github.com/HelaFaye/SixEra/actions/runs/50590261816) is pending on `6a9c89ad...`; all four jobs were queued at the last inspection. The prior post-fix runs were cancelled because the branch advanced again. Do not infer a pass from the earlier run or from an intermediate commit. Update this entry only from the final exact-head result.

### Descriptor lease and scheduler boundary

The lease currently retains the tracked heap, slot generations and resource references. It does **not** create or retain immutable native descriptor bytes or a populated mirror version for the GPU to read. This distinction remains a blocker to claiming descriptor mirror correctness.

The separate [Engineer 2 scheduler](https://github.com/HelaFaye/SixEra/blob/feat/async-submit-stage1-integration-20261219/src/Graphics/SubmissionScheduler.h) invokes `BeforeSubmit` from its ordered submitter after asynchronous worker preparation. Acquiring the first descriptor lease only in that callback is too late: the title's queue wrapper may already have returned, allowing further title-side descriptor writes before the callback runs.

Required coordination contract before shared queue edits:
1. Acquire and validate the batch's descriptor lease synchronously at queue admission, inside the queue wrapper and before it returns to the title.
2. Move the lease with the owned batch through asynchronous preparation; do not reacquire it for the first time in `BeforeSubmit`.
3. Use the ordered `BeforeSubmit` seam only to revalidate/consume the already-admitted snapshot and to abort before native execution if that snapshot is no longer safe.
4. Keep the lease attached to the batch until the selected queue's fence completion is proven; on uncertain post-execute signal/device-removal failure, quarantine rather than release.
5. Agree on the ownership and error contract between both engineers before editing shared queue/command-list files.

The existing descriptor write-watch remains page-granular invalidation, not a write-protection barrier; it cannot prevent an unsynchronized raw title-memory write racing after a poll. The tracker still does not materialize the opaque descriptor mirror. No live-title or GPU qualification is claimed.

### OpenEra boundary status

OpenEra [PR #25](https://github.com/HelaFaye/OpenEra/pull/25) remains a documentation-only draft on `b4581efed2d709c7cf232f7f0966ca8b1525ef50`. Its exact-head [workflow #50536708366](https://github.com/HelaFaye/OpenEra/actions/runs/50536708366) passed all four required gates: MSVC + Core Check/CTest, Clang-CL/CTest, clang-format/clang-tidy and compatibility docs. Its original `CONTRIBUTING.md` remains unchanged and authoritative.

No PR #5 descriptor implementation is eligible for direct OpenEra backport: the tracker primitives derive from the private VIctory source handoff, and GPL compatibility alone does not satisfy OpenEra's independent clean-room provenance rule. Keep this implementation SixEra-only unless a separate OpenEra implementation can be justified from public D3D12 documentation or eligible OpenEra observations without copying/translating undocumented mappings.


## Native descriptor callback follow-up — 2026-12-19

PR #5 advanced to [`7cb83185e229577c449162af3f5794beba215810`](https://github.com/HelaFaye/SixEra/commit/7cb83185e229577c449162af3f5794beba215810). In addition to the tracked-heap callback checks recorded above, the untracked-handle fallback now checks the callback's explicit success result and records a failed/missing callback or context rather than silently treating a no-op as a native descriptor write.

The latest exact-head [workflow #50590900640](https://github.com/HelaFaye/SixEra/actions/runs/50590900640) is queued on `b85106c7c126dfb59984d053e90996c9e64849d5`. It follows formatting-only corrections after [workflow #50590561149](https://github.com/HelaFaye/SixEra/actions/runs/50590561149) reported violations in the callback guard and regression assertion; workflow #50590687248 was cancelled when the branch advanced again. All prior runs are superseded. Do not mark PR #5 green until all four jobs in #50590900640 complete successfully.


## OpenEra boundary PR synchronization — 2026-12-19

OpenEra [PR #25](https://github.com/HelaFaye/OpenEra/pull/25) has been fast-forward-synchronized with current OpenEra `main` (head `a7af92fc1a9fff46a9f094b205ad03733371be85`) using two-parent merge commit [`994a1ece380890587e91c5660ab1713ec12319a6`](https://github.com/HelaFaye/OpenEra/commit/994a1ece380890587e91c5660ab1713ec12319a6). The merge includes the two main-branch commits, which only add/update `AGENTS.md` tool-cost guidance; comparison from current `main` to the PR branch shows exactly one changed file, `docs/HANDOFF-SIXERA-BOUNDARY-2026-12-19.md`. No OpenEra source or original `CONTRIBUTING.md` was changed.

The previous PR #25 head `b4581efed2d709c7cf232f7f0966ca8b1525ef50` passed all four gates in [workflow #50536708366](https://github.com/HelaFaye/OpenEra/actions/runs/50536708366), but that does not validate the synchronized merge head. Current exact-head [workflow #50591125389](https://github.com/HelaFaye/OpenEra/actions/runs/50591125389) is queued for `994a1ece...`. PR #25 remains draft/open/mergeable; its exact-head CI and maintainer review are still required. No descriptor implementation is backported.


## DirectStorage access telemetry — latest verified checkpoint 2026-12-21

SixEra PR #13 branch head before the handoff docs update: 2cb4dda783daabbab920f364dc3fab2f6ba32843. Exact-head workflow [#50892640503](https://github.com/HelaFaye/SixEra/actions/runs/50892640503) is queued. OpenEra PR #26 is at source head e4b0196b787538d3de67cb2b47d9aa7ba226fb43, with exact-head workflow [#50892534873](https://github.com/HelaFaye/OpenEra/actions/runs/50892534873) queued.

All 16 telemetry implementation and test files were byte-identical between those two exact refs. The feature is generic OpenEra-derived instrumentation, not private VIctory code; OpenEra's original CONTRIBUTING.md remains authoritative. The OpenEra PR is draft/unmerged.

Scope is DirectStorage file-source reads and explicit memory-source requests, source-operation timing, 64 KiB exact file-offset buckets, exact one-to-one provenance, approximate transformed source spans retaining full extent bytes, address-only unknowns, and invalidation on release/decommit/remap. Collection is opt-in/default-off and uses a one-shot next-run flag consumed by StartRunReport; FinishRunReport disables it. access.txt remains a local-only report; no source payload bytes are captured.

It does not count ordinary CPU loads/stores from resident game assets, GPU shader reads, all normal OS file I/O, or physical disk service time. No CPU/GPU profiler, repack rewrite, runtime prefetch, real-title profile or performance claim is included. CI uses synthetic fixtures; real report files stay outside Git and public CI.

## PresentX follow-up

SixEra PR #12 at head 3ae3aca029c393c59d7392efae1939abb160bdc2 passed all four exact-head gates in [#50890157582](https://github.com/HelaFaye/SixEra/actions/runs/50890157582): MSVC/Core Check, Clang-CL, clang-format/clang-tidy, and compatibility docs. It remains draft; no live title or physical GPU qualification is claimed.

## PengVIn inspiration and future memory profiling

PengVIn Radicle revision bd66bedcb0c35edd55cee7e90a3a0a9e207dce47 was reviewed. Its GPL-3.0-or-later license and Linux/AVX2/RDNA2/3/4 target do not fit RK3588 ARM64 + MI50 gfx906 as a direct implementation. Transfer only opt-in boundary probes, separate profile recording, fail-closed lifetime reclamation and host/device residency accounting. No code/assets copied; local clone failed due Radicle host DNS resolution.

For actual loaded-memory access counts, the proposed CPU stage is an opt-in FEX guest-memory IR pass covering scalar, pair, TSO, masked and gather/vector operations, using per-thread bounded sampling and provenance joins. The proposed GPU stage requires shader-side counters and fence-safe readback; descriptor/resource bindings alone are not access counts. Texture tiling/format mapping must be validated before reporting archive offsets. Neither stage is implemented by PR #13.


## DirectStorage access telemetry v1 — source heads 2026-12-21

OpenEra PR #26 source head 7c9ec605a704fcce8e9480bbc053c24925f824bb had exact-head workflow #50901041611 queued. SixEra PR #13 source head fcd3f7041280bbd147194e48226d4055585d0ace had exact-head workflow #50901052178 queued. Both PRs remain draft/open. SixEra remains stacked on integration/victory-full-port-20261219.

Both branches write human-readable access.txt and versioned access.json. JSON exports every stored range and redacts raw process addresses; text is capped at 128 rows and may expose them. Both remain local-only by default. The exporter records dropped-event completeness and retains exact/source-span/address-only distinctions. Unknown build/run/storage/source-fingerprint metadata remains null. No importer, warm-up/prefetch, CPU/GPU profiler or profile-guided archive mutation is in this PR.

The seven shared runtime/report/test files were rechecked byte-identical between the two source heads. Only the build-time producer label intentionally differs in CMake. The original OpenEra CONTRIBUTING.md remains unchanged and contains clean-room/source rules; no private VIctory implementation or proprietary game data entered this feature.

## Access telemetry finalization and vicerpf consumer — 2026-12-21

SixEra PR #13 code head 6a53d6cfa0d228358546c62fed25c886b227069c passed all four gates in [#50912372479](https://github.com/HelaFaye/SixEra/actions/runs/50912372479). Current head 29261df222bf9550df9a5f4c53d666872a750d8e adds a Windows VirtualFree(MEM_RELEASE) test for invalidation of provenance registered inside an allocation; exact-head CI [#50913663239](https://github.com/HelaFaye/SixEra/actions/runs/50913663239) is queued.

The final report lifecycle is now ordered correctly: FinishRunReport disables collection through the collector mutex before writing the final text/JSON snapshot. In-flight recorders complete before the snapshot; late worker events are rejected. A separate per-run flag ensures report files still emit after disable. Regression tests check frozen output and post-disable snapshots.

vicerpf draft PR #6 (branch feat/access-profile-inspect-20261221) implements a read-only profile inspect command. It validates the v1 envelope and provides sanitized source/precision/coverage totals. It intentionally performs no archive opening, mapping, repack planning, prefetch or writes. Since current profile source SHA-256 and size remain null, it reports identity blockers rather than inferring by path.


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
## DirectStorage telemetry exact-head verification — 2026-12-21

- OpenEra [PR #26](https://github.com/HelaFaye/OpenEra/pull/26) is open/draft/mergeable at `b5b3fd92f197a457cc972747ca83081fec4acf14`. Exact-head workflow [#50917607532](https://github.com/HelaFaye/OpenEra/actions/runs/50917607532) completed successfully: MSVC + Core Check/CTest, Clang-CL build/test, clang-format/clang-tidy, and compatibility docs.
- SixEra [PR #13](https://github.com/HelaFaye/SixEra/pull/13) is open/draft/mergeable at `567d0a540b4340bcc705150fd929ae53c6c04aef`, stacked on `integration/victory-full-port-20261219`. Exact-head workflow [#50917611263](https://github.com/HelaFaye/SixEra/actions/runs/50917611263) completed successfully across the same four gates.
- The two telemetry PRs retain the same generic collector, DirectStorage shim and regression-test implementation; the producer identity/build configuration and repository-specific integration records differ. OpenEra's original `CONTRIBUTING.md` remains authoritative; no VIctory-specific implementation is being backported.
- vicerpf [PR #6](https://github.com/HelaFaye/vicerpf/pull/6) is open/draft/mergeable at `86cfe1f6258d30c3eded23d3080bac1debcd9783`. Exact-head workflow [#50920119840](https://github.com/HelaFaye/vicerpf/actions/runs/50920119840) is still active: Windows/Ubuntu tests and several application builds are running, while macOS jobs were queued at the last inspection. Do not treat it as green or superseded; leave it running.
- repack.upload [PR #1](https://github.com/HelaFaye/repack.upload/pull/1) remains the documentation/policy contract. Its rules require complete ranges and independently verified source identity before mapping or layout planning.
- The current OpenEra/SixEra exporter writes null source sizes and SHA-256 values. vicerpf's `profile inspect` is therefore the current implemented consumer; it validates and summarizes without opening archives, mapping entries, or planning changes. This identity blocker is intentional. A future mapper must not bypass it by matching paths or basenames.
- No automatic repack, prefetch, warm-up, profile upload, real-title profile capture, real-game test, or hardware qualification is implemented or claimed. All CI fixtures remain synthetic.


## In-flight DirectStorage operation drain — 2026-12-21

A separate follow-on branch, `fix/access-stats-drain-operations-20261221`, closes a final-snapshot race not covered by the earlier recorder-mutex test. `StorageShims::Execute` now holds a move-only `AccessStats::OperationScope` across the complete source operation and its post-read provenance registration/copy. `SetEnabled(false)` first rejects new operation scopes, waits for all existing scopes to drain, and only then clears provenance. Existing in-flight scopes retain authority to finish their counter and provenance updates after the enabled flag is cleared; a late unscoped call or a newly attempted scope cannot update the frozen collector.

The synthetic concurrency regression pauses an active operation while finalization starts, verifies the finalizer does not return early, then releases the operation and checks that the file read, file-backed memory origin and correlated memory read are all present. It also checks that a post-freeze operation is rejected. The shared implementation, DirectStorage shim and test blobs are byte-identical with OpenEra. The existing PR #13 base/head and its already-passed exact-head CI are untouched; this is a separate stacked draft pending its own CI. No hardware or real-title profile qualification is claimed.


## Crash-safe same-thread access report finalization — 2026-12-21

The drain barrier now handles the native Windows title-crash path as well as normal launcher-thread finalization. OpenEra/SixEra's title-crash callback may call `FinishRunReport` on a thread that is itself inside `StorageShims::Execute`; waiting for all scopes would self-deadlock. `OperationScope` is now thread-affine and non-movable, and the collector tracks active scopes by originating thread. During finalization it rejects new operations, waits for all other threads to drain, revokes any unfinished scope owned by the finalizing thread, increments the dropped-event count for those scopes, freezes the collector, and only then writes the final snapshot. That crash-path report is deliberately marked incomplete rather than deadlocking or accepting late counter/provenance updates.

Synthetic tests cover both ordinary cross-thread draining and finalization from inside the active operation's own thread. The four shared runtime/test files remain byte-identical between OpenEra and SixEra. The separate vicerpf PR #6 workflow is still running and has not been cancelled or restarted. No FEX guest-memory instrumentation or Linux/ARM-specific implementation is part of this follow-on.


## Lazy scope bookkeeping and run-generation revocation — 2026-12-22

The per-thread active-scope map is allocated lazily inside `BeginOperation()`'s guarded path; this avoids introducing a potentially throwing `std::map` constructor into the collector's `noexcept` initialization path. Each thread-affine scope carries the collector generation in which it was acquired. Finalization increments the generation when it freezes the collector, and re-enabling collection starts a new generation. A scope interrupted by the crash callback therefore remains revoked even after a subsequent run enables collection; it cannot record into the new run. Synthetic coverage verifies both stale-scope rejection after re-enable and successful recording through a newly acquired scope.
