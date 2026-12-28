# SixEra porting progress

Last updated: 2026-12-28 (PortWatch crosswalk and current branch reconciliation)

## Current refresh — 2026-12-28

- The SixEra gitlink is correct at its frozen VIctory pin `7048b758c18635fecec685ab2fcfcc0c5d68fd41`, but upstream VIctory `main` is now `6b8344a20e40b6cbb53bdd469077f1485da80a3e`, 39 commits ahead. This is upstream drift, not a broken submodule. Keep the pin fixed until a separate source/license/test review is complete. The delta contains BC7/BCPack fixes, an XMA2 decoder, a report-only f16 probe/census and a mesh-fallback design. SixEra PR #25 already records the BCPack source floor and unlicensed-table exclusion.
- The history-preserving import PR #1 is merged into current `main`. The prior integration branch is now 11 commits behind main with no unique commits.
- PR #28's independent DescriptorDirtySet oracle passed all four required jobs on exact head `c67d24747b225f543f60ced003ccc4d3b3ead22f`. PR #29 is stacked on #28; exact-head CI #52253820726 passed all four compiler/docs checks, and portable run #52253820728 passed Linux/FEX and Windows/Proton build/smoke, publishing both executables. No paired local timing dataset exists.
- PR #32's main CI is green. The pinned VIctory source matrix and depth-bias variant passed; the Wave32 variant failed four SM 6.6 compute tests on hosted WARP. This is not a qualification pass for Wave32, nor proof of a GPU regression. It validates only the frozen `7048b758` source, not the newer VIctory `main` delta.
- The most important newly confirmed target-hardware gap is mesh-shader fallback for MI50 GFX906. The current SixEra `ConsoleDevice.cpp` already has a mesh PSO-stream adapter and `DispatchMesh` forwarder, but `Rdna2Translator`/`ShaderTranslator` support only Vertex, Pixel and Compute stages; there is no MeshShaderTier query or compute/classic-graphics fallback. Draft design PR [#36](https://github.com/HelaFaye/SixEra/pull/36) documents a public-API-only capability gate and candidate compute → stable compaction → generated VS/GS path. It remains design-only; all title-specific program identifiers and metadata remain out of scope. BCPack and XMA are further real capability gaps: assess lawful BCPack table provenance before a decoder port, and preserve the XMA decoder's FFmpeg LGPL lineage if a native port is selected. SixEra already has its own f16 lowering, so do not duplicate it.
- Legacy PR #20 and PR #17 still target the old integration branch and are dirty; PR #13 is also dirty against current main. Fresh current-main PR [#34](https://github.com/HelaFaye/SixEra/pull/34) reapplies the queue budget/completion-token contract without modifying #20. Its exact-head CI #52256145534 passed all four gates; it is ready for review but remains unmerged and has no review submission. Documentation-only PR [#35](https://github.com/HelaFaye/SixEra/pull/35) refreshes the streamed-texture design on top of #34 and passed all four exact-head gates (#52257767756). Independent design-only PR [#36](https://github.com/HelaFaye/SixEra/pull/36) records the GFX906 mesh fallback; all four CI gates passed (#52258791391); the PR remains draft pending design review. After #34 is reviewed and merged, refresh #35 against main; reconcile #13 separately. No force-push or blind retarget.
- The PortWatch VI candidate crosswalk is in [`docs/PORTWATCH-VI-CANDIDATE-CROSSWALK-2026-12-28.md`](PORTWATCH-VI-CANDIDATE-CROSSWALK-2026-12-28.md). The immediate findings are: typed null SRV/UAV forwarding already exists in SixEra's native wrapper; Darner's persistent write-combined shadow diff is not the descriptor dirty-set; recorder fast paths are premature until native call sites are integrated; texture-policy concepts belong behind the #34/#17 queue/lifetime gates.
- OpenEra PR #30's generic frame-time percentile change passed CI but remains open; consume it only after merge and a deliberate OpenEra-base sync.

## Current execution order

1. Review PR #34's queue budget/completion-token ownership path; all four exact-head CI gates passed, but it remains unmerged pending review. Keep legacy PR #20 untouched.
2. After #34 merges, retarget/rebase documentation-only PR #35 through a reviewed current-main update, then use its pure generation/coverage model as the basis for a separate implementation/test branch.
3. Keep the GFX906 mesh fallback design PR #36 independent. After its docs CI passes, review the public semantic subset and blockers before adding a feature query or native translator code.
4. Reconcile #13 independently, preserving default-off structured DirectStorage telemetry and provenance precision.
5. Refresh descriptor PR #5 → #28 → #29 against current main; use the portable benchmark artifacts for local paired FEX/Proton runs, not as GPU-performance evidence.
6. Integrate recorder call sites as a complete ordered boundary before adopting fast paths, frame replay or render-pass timing.
7. Keep all structured runtime telemetry configurable, opt-in/default-off and explicitly disableable.

---

Last updated: 2026-12-26 (integration review and main-branch policy reconciliation)

## Mission and architecture

SixEra is the GTA VI-focused native C++ implementation of the VIctory feature set on the OpenEra C++20 / Windows x64 / D3D12 foundation. The target is one native C++ runtime; the private Rust submodule is a pinned source reference, not a second runtime. Full parity remains an engineering objective subject to the source-admissibility requirements in `AGENTS.md`, `docs/PORTING-DECISIONS.md` and `docs/ASSET-POLICY.md`.

## Source and repository state

- OpenEra baseline: `4512c123b1c4330e91daa361ebd2cc5c04b63573`, preserved through the history-aware SixEra import.
- VIctory reference: private submodule `vendor/VIctory`, pinned to HelaFaye/Belobug-VIctory `7048b758c18635fecec685ab2fcfcc0c5d68fd41`.
- Integration branch before this reconciliation: `integration/victory-full-port-20261219` at `c4f42d013fecbfad20481ab10ea2b577c095ebb4`; it was 609 commits ahead and 6 behind `main` at `79bae5ad9fed48d3afb89787962cce0b2d071bb4`, with merge base `a83810f9ef736629687f7ec74dcf0fa93549808d`.
- The six intervening `main` commits update repository guidance and add/remove a one-time import workflow; the only lasting tree change is `AGENTS.md`. The stricter current `main` source-admissibility rules are retained and incorporated into the integration documentation in this reconciliation.
- The private submodule requires separately authorized read access. No source pin update is made here.

## Current integration state

- PR [#1](https://github.com/HelaFaye/SixEra/pull/1) is the 609-commit import/integration PR targeting `main`; before reconciliation it remained open and draft, with no review submissions and no checks recorded for its exact head.
- PR [#11](https://github.com/HelaFaye/SixEra/pull/11) is merged into this integration branch. It combines descriptor leases, command recording and queue/fence retirement. Queue admission acquires and retains descriptor leases before native execution; same-queue fence tickets govern retirement, with quarantine on uncertain signaling/teardown.
- PRs [#15](https://github.com/HelaFaye/SixEra/pull/15), [#18](https://github.com/HelaFaye/SixEra/pull/18), and [#24](https://github.com/HelaFaye/SixEra/pull/24) carry RDNA2 translator fixes. PRs [#23](https://github.com/HelaFaye/SixEra/pull/23) and [#25](https://github.com/HelaFaye/SixEra/pull/25) update the VIctory pin and document future BCPack work, respectively.
- The PR #11 combined integration head `bef71a60c63e2c0957de52f45ecb3cc1b1236742` passed all four jobs in [run #51038716094](https://github.com/HelaFaye/SixEra/actions/runs/51038716094).
- PR #24 code head `27442713a142278c5eec167f4a9885963246239e` passed all four jobs in [run #51218615295](https://github.com/HelaFaye/SixEra/actions/runs/51218615295). PR #15, #18 and #23 also have successful exact-head runs #51049059840, #51047426678 and #51167001480.
- The current pre-reconciliation branch tip `c4f42d013fecbfad20481ab10ea2b577c095ebb4` has no workflow run or combined status recorded. The green runs above qualify their exact tested commits only, not the full branch tip or every historical commit.

## Remaining runtime gates and non-claims

- The descriptor/queue lifetime path is integrated, but the bounded `SubmissionScheduler` is not wired into the synchronous native queue adapter; do not claim parallel queue preparation.
- Native opaque descriptor-byte mirror population/versioning remains incomplete; root-signature `DATA_*` resource-data lifetime promises are not fully enforced. Account retained descriptor snapshot storage against an explicit bounded-memory budget.
- Windows D3D12 device tests are still needed for actual write-watch allocations/races, real queue/fence completion, signal failure, device removal, and teardown. Host/synthetic CI does not establish those hardware properties.
- Texture streaming/residency, broader GPU memory coherence, many HLE/API families, complete shader parity, ray tracing, replay, FSR and GTA VI-specific behavior remain incomplete or unqualified. Use public algorithms/API/ISA semantics and independent synthetic tests; do not copy undocumented reverse-engineering observations or title-derived BVH/layout/mapping data from VIctory/Belobug.
- No GTA VI boot, rendering, visual correctness, frame-rate, real-GPU, or Orange Pi 5 Plus / MI50 qualification is claimed.
- Belobug's `bcpack-tables.bin` remains excluded absent separately verified permission or a lawful replacement. FSR/runtime SDK DLLs remain external unless redistribution rights are verified.

## Open work not included in this integration

- [PR #12](https://github.com/HelaFaye/SixEra/pull/12) (PresentX plane ABI/resource retirement) remains separate and must not be imported until its evidence/source-policy review is resolved; its source package includes a Microsoft GDK sample and a reverse-engineering parity harness.
- [PR #13](https://github.com/HelaFaye/SixEra/pull/13) (DirectStorage access telemetry), [PR #17](https://github.com/HelaFaye/SixEra/pull/17) (streamed-texture lifetime design), and [PR #20](https://github.com/HelaFaye/SixEra/pull/20) (queue-capture memory budget/completion tokens) remain independent open drafts. They are not included by merging PR #1.

## Immediate sequence

1. Complete the history-preserving merge of current `main` into the integration branch, retaining the source-admissibility protections and updating the docs/handoff.
2. Merge PR #1 with a merge commit only after confirming GitHub reports it mergeable and the expected integration head is unchanged.
3. Run the new `main` CI workflow on the merged head; report each job separately and do not treat queued/skipped jobs as passes.
4. Keep PR #12 blocked pending source-policy review. Review #13, #17 and #20 independently; do not fold their work into this integration.
5. Stabilize the descriptor/queue ownership path, add missing bounded-memory accounting and Windows D3D12 tests, then revisit streamed-texture state-machine implementation.
6. Keep the parity matrix and actual-title claims evidence-driven; no title compatibility claim without a reproducible user-owned title run.

## Historical checkpoints

The dated checkpoints below are retained as an audit trail. Their PR states, source pins and CI statuses describe the revisions at the time each entry was written; the current state is summarized above.

## Historical checkpoints

The detailed dated implementation and CI checkpoints below are retained as an audit trail. Their statuses describe the head named in each entry, not necessarily the current branch.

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


## Engineer 2 — bounded scheduler Stage 1 staged on fresh integration branch (2026-12-19)

- Draft [PR #7](https://github.com/HelaFaye/SixEra/pull/7) is on `feat/async-submit-stage1-integration-20261219`, created from integration head `cca8c81ebcbc89c31fb208a6bd1113273241bbbd`. The integration branch subsequently advanced by one docs-only commit to `1c4bb5c9bc3d035dd047fadbdfee55e3caa66f72`; GitHub currently reports PR #7 mergeable.
- The previous Engineer 2 [PR #4](https://github.com/HelaFaye/SixEra/pull/4), branch `feat/async-command-submit-20261219`, remains open/draft and untouched. It is dirty/diverged from the newer integration head; no reset, rebase, force update or overwrite was performed. PR #7 carries only the reviewed scheduler source, tests, CMake registration and design document onto a fresh base.
- Added `src/Graphics/SubmissionScheduler.h/.cpp`, `tests/SubmissionSchedulerTests.cpp`, and CMake registration. The scheduler provides a fixed preparation worker pool, bounded outstanding-batch and retained-byte admission, monotonic per-instance sequence numbers, one ordered submitter, injected `BeforeSubmit` callback, failure/cancel dispositions and joined Drain/CancelPending shutdown.
- Tests now cover out-of-order preparation with FIFO submit, count/byte backpressure, active and queued cancellation, prepared-but-blocked cancellation, preparation failure, pre-submit failure, empty drain, idempotent shutdown and full drain.
- The scheduler instance is intended to be per native D3D12 queue. Every operation that shares that queue must use the same sequence: Execute, Wait, Signal and queue-local Present. Independent queue operations still require explicit D3D12 fence dependencies.
- `Wait()` reports CPU callback disposition only; it is not GPU completion. The current primitive has no native queue adapter, no list-call recorder/replayer, no descriptor lease invocation, and no fence-retirement owner. It is Stage 1, not a complete async GPU path. An adapter that may have enqueued work must quarantine resources on uncertain signal/device failure rather than throw into the pre-enqueue cancellation path.
- No `ConsoleDevice.cpp`, queue/fence wrappers, or Engineer 1 descriptor implementation files were changed. The `BeforeSubmit` callback remains an interface seam only.
- Exact-head C++ CI for PR #7 is pending; no compile/test/format result is claimed until its workflow completes. The older PR #4's pre-fix run #50545144978 is not evidence for this fresh head.

### Alternate pinned-source CI — latest configuration result

The private-source Rust checks are staged in [PR #6](https://github.com/HelaFaye/SixEra/pull/6) via `.github/workflows/victory-source-validation.yml` on the public SixEra repository. The workflow resolves the exact `vendor/VIctory` gitlink and uses a Windows runner. The first workflow run [#50557904510](https://github.com/HelaFaye/SixEra/actions/runs/50557904510) and subsequent run [#50558014440](https://github.com/HelaFaye/SixEra/actions/runs/50558014440) fail at the credential preflight because the SixEra Actions secret `VICTORY_SOURCE_READ_TOKEN` is not configured/available. The source checkout and Rust gates are skipped; no source test result exists. The one-time secret must be restricted to the private `HelaFaye/Belobug-HUD-Audit-Handoff` repository with Contents: Read. Belobug PR #9 remains draft, and its zero-step failures remain undiagnosed independently.


## Engineer 2 Stage 1 CI checkpoint — 2026-12-20

- Active draft: [PR #7](https://github.com/HelaFaye/SixEra/pull/7), branch `feat/async-submit-stage1-integration-20261219`, exact head `b163450e45eed4c510dcb761994185adc3a992de`. It is based directly on current integration tip `1c4bb5c9bc3d035dd047fadbdfee55e3caa66f72`; GitHub reports it mergeable with zero base commits missing.
- Formatter findings from the initial run were resolved using the repository's exact Windows clang-format 22.1 tool. Formatting commit `db29ac667f43b0c7b0281f84b9824632fe03495e` changes only `SubmissionScheduler.h`, `SubmissionScheduler.cpp` and `SubmissionSchedulerTests.cpp`.
- The temporary formatter automation was removed immediately afterward; `.github/workflows/ci.yml` was restored byte-for-byte from the current integration branch, including the normal read-only job permissions. No generated formatter artifact or helper step remains in the final PR.
- Exact-head run [#50558964771](https://github.com/HelaFaye/SixEra/actions/runs/50558964771) on `b163450...`: Compatibility docs passed; clang-format passed; clang-tidy still running; MSVC + Core Check and Clang-CL builds still running; tests had not yet started at this checkpoint. Do not call Stage 1 CI green until all four jobs pass on one final exact head.
- Run #50558872782 on the intermediate temporary-workflow head was cancelled when the workflow was restored. It provided no completed compiler/test verdict. The formatter push itself used `GITHUB_TOKEN` and GitHub reported its run as `action_required`; a normal branch update restored the workflow and triggered #50558964771.
- This remains an isolated scheduler primitive. No `ConsoleDevice.cpp` adapter, thin list recorder/replay, queue Execute/Wait/Signal/Present sequencing, D3D12 fence retirement or descriptor lease integration is implemented.


## Latest Engineer 2 and pinned-source validation checkpoint — 2026-12-20

This checkpoint supersedes the earlier pending-CI and missing-credential notes in this file.

### Engineer 2 scheduler — SixEra PR #7

- Active draft: [PR #7](https://github.com/HelaFaye/SixEra/pull/7), branch `feat/async-submit-stage1-integration-20261219`, code head before this docs update: `4df677ffddcb3c90c344288806a4e2877f2ff6aa`.
- The cancellation race test was made deterministic using the scheduler's count-limit backpressure; the previously failing Clang-CL cancellation test then passed.
- Subsequent cleanup resolved clang-tidy findings, replaced indexed access to ready slots with range iteration for Core Check, contained submitter wait exceptions, and applied the Windows clang-format 22.1.8 output.
- Exact-head run [#50563789599](https://github.com/HelaFaye/SixEra/actions/runs/50563789599) on prior head `5cefefd5f96e8d015e6510c411bca54680ab9b99`: clang-format passed; clang-tidy passed; compatibility docs passed; Clang-CL build and full test suite passed. MSVC + Core Check failed only on C26455 for the default constructor's PImpl allocation.
- Commit `4df677ffddcb3c90c344288806a4e2877f2ff6aa` adds a one-line, documented suppression for C26455 so allocation failure can still propagate. No exact-head Actions run is visible for this head yet. Keep PR #7 draft and do not claim the MSVC gate fixed until the new head passes.

The current implementation is still an isolated scheduler primitive. There is no title command recorder/replayer, native D3D12 queue adapter, Execute/Wait/Signal/Present sequencing, GPU fence retirement, descriptor lease invocation or device-removal quarantine. `Wait()` reports CPU callback disposition only. Do not infer GPU completion, runtime integration, GTA VI compatibility or performance from host CI.

### Pinned VIctory source validation — SixEra PR #6

- The fine-grained `VICTORY_SOURCE_READ_TOKEN` secret is present in SixEra Actions and has been validated by a successful private checkout; no secret value is recorded here.
- Source validation run [#50562587524](https://github.com/HelaFaye/SixEra/actions/runs/50562587524), workflow head `b1244706c5b890e7d4b18781540f0ff335c44c7b`, checked out the exact `vendor/VIctory` pin `8f27949d74de1da2caf8aa597fdcd328b85ea906`.
- Both Clippy configurations and both workspace test suites passed. `cargo fmt --check` failed with formatting differences distributed across the workspace; the aggregate gate correctly remains failed.
- No broad formatter-only source rewrite was made and the submodule pin remains unchanged. PR #9 in the private source repository is a separate documentation handoff and is not being used to hide or rewrite the source-validation result.

Keep both SixEra PRs draft until their respective exact-head gates are green. Preserve the source pin and keep VIctory formatting remediation separate from the native C++ scheduler changes.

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

## Engineer 2 — current Stage 1 scheduler status (2026-12-20)
This is the authoritative scheduler checkpoint. Earlier Engineer 2 entries below this point in the file are historical snapshots and should not be used as the current branch or CI status.
- Active review: [SixEra PR #7](https://github.com/HelaFaye/SixEra/pull/7), branch `feat/async-submit-stage1-integration-20261219`, current head `206692a93bd2a41f0c715a0085be5eb9e6813b38`.
- The head is a normal two-parent merge-forward commit. Parent 1 is scheduler implementation head `7362ac70ddaed172c905c67c52c5a4f298cd6018`; parent 2 is integration tip `18526081d4600b3cce4c10b0a47a6e5fccb02d6a`. The PR base is also `18526081d4600b3cce4c10b0a47a6e5fccb02d6a`. GitHub comparison reports 33 commits ahead, zero behind, and the integration tip itself as merge base.
- GitHub currently reports PR #7 open, draft and mergeable. No PR merge has been performed.
- Exact-head Actions run [#50568516149](https://github.com/HelaFaye/SixEra/actions/runs/50568516149) completed successfully on `206692a93bd2a41f0c715a0085be5eb9e6813b38`. All four jobs passed: MSVC + Core Check build/tests; Clang-CL build/tests; compatibility documentation; clang-format/clang-tidy.
- Stage 1 source consists of `src/Graphics/SubmissionScheduler.h/.cpp`, `tests/SubmissionSchedulerTests.cpp`, and CMake registration. It provides fixed preparation workers, bounded outstanding-batch and retained-byte admission, monotonic per-instance sequence numbers, FIFO submission despite out-of-order preparation, a `BeforeSubmit` seam, explicit failure/cancellation dispositions, and Drain/CancelPending shutdown. Tests cover ordering, count/byte backpressure, cancellation races, preparation/pre-submit failure and shutdown.
- This remains an isolated host-testable primitive. It does not record/replay title command-list methods, modify `ConsoleDevice.cpp`, serialize native D3D12 Execute/Wait/Signal/Present, invoke `ListBindings::PrepareDescriptorLease()`, retain resources through GPU fence completion, retire leases, or quarantine uncertain work after signal/device failure. `Wait()` reports CPU callback disposition only, not GPU completion. No GTA VI compatibility, hardware, runtime or performance claim is made.
- Next planned step is Stage 2: define owned per-list operation records and call-time copies of pointer-backed arguments, then replay onto runtime-owned host command lists with deterministic synthetic tests. Stage 3 remains the native per-queue Execute/Wait/Signal/Present coordinator and fence/resource-retirement path; descriptor lease injection remains coordinated with Engineer 1. Keep these as separate gates and do not widen this PR's Stage 1 claim.
## Engineer 2 — Stage 2A bounded per-list recorder (2026-12-20)
- Work branch: `feat/command-recording-stage2-20261220`, based on Stage 1 PR #7 exact green documentation head `c97b3c926ffa138079fb0e2acd55fb67cbc0c73e`. Current implementation commit before this status update: `5fc3a6836009382ca121b86eaa5ee94a7c40a3da`.
- Added `CommandRecordingBudget` and `CommandRecorder` in `src/Graphics/CommandRecorder.h/.cpp`. The budget is shared across recorders, uses an atomic reservation limit, and remains charged for the lifetime of each recorder. Each recorder accepts move-only command callables, seals once, and replays in original order.
- A command node's storage size is charged automatically. Call sites must supply `additionalOwnedBytes` for dynamic capture allocations (for example, vector capacity in bytes). Captures must own call-time copies of pointer-backed arrays/structures and retain COM references through `ComPtr` or equivalent owners. Budget exhaustion or allocation failure moves the stream to a failed state; a partial stream cannot be sealed or replayed.
- Added synthetic tests for FIFO replay, call-time array-copy behavior, shared-budget exhaustion/release, captured-object lifetime, fail-closed behavior, and empty streams. The design is recorded in `docs/COMMAND-RECORDING-DESIGN.md`.
- Stage 2A is a recorder primitive only. It is not attached to `ListStandIn`/ `ListCommands`, does not change a `ConsoleDevice.cpp` shim, does not replay D3D12 commands, and is not connected to `SubmissionScheduler`. Do not describe it as native asynchronous recording.
- Next Stage 2B: attach a recorder to each list with a queue-shared budget, map the command-list vtable methods to owned captures and replay, and preserve all current bookkeeping. Do not defer only a subset of methods while others execute immediately, because that would reorder commands. Stage 2B must explicitly handle allocator association and reset constraints; Stage 3 will connect replay preparation to queue scheduling and fence retirement.
## Engineer 2 — provisional Stage 3 queue capture-retirement branch (2026-12-20)
This checkpoint supersedes the earlier plan that described Stage 3 queue/fence retirement as not yet started. It does **not** mark the stage complete.
- Separate child branch: `feat/queue-fence-retirement-stage3-20261220`, created from Stage 2B PR #9's exact-green head `b7f8b5e616c033c28c3beffe456264f5fa420219`. Current branch head at this update: `137aa3e175e0596a9701c255de94fee0eb900103`.
- PR #9 remains the Stage 2B review: current head `b7f8b5e616c033c28c3beffe456264f5fa420219`, exact-head workflow [#50592155702](https://github.com/HelaFaye/SixEra/actions/runs/50592155702) passed all four jobs (MSVC + Core Check/CTest, Clang-CL/CTest, clang-format/clang-tidy, compatibility docs). PR #9 remains draft and is not merged.
- PR #5 remains Engineer 1's separate descriptor branch. The two temporary Engineer 2 edits to `DescriptorHeapTracker.cpp` were reverted at PR #5 head `836f9ff0b753a1b6da1a8cdd5d619392fcdb6448`; the file was restored to its pre-edit contents. Earlier lint result [#50592069086](https://github.com/HelaFaye/SixEra/actions/runs/50592069086) targeted superseded head `954b8530c7ae7034100a45834cc6b51708ea7a7d` and is not validation of the restored head. Current exact-head workflow [#50593040412](https://github.com/HelaFaye/SixEra/actions/runs/50593040412) is running: compatibility docs passed; compiler/test and format/tidy jobs remain in progress. Engineer 2 will not modify descriptor implementation files further.
- Stage 3 adds `CommandRecordingRetirement`: reserve the retirement entry before queue submission; after `ExecuteCommandLists`, mark the ticket submitted immediately; signal an internal fence on the same queue; retain the submitted `CommandRecorder` segments until that fence completes. An abandoned pre-submit ticket may release its captures; an abandoned post-submit ticket is quarantined. Failed internal signaling, the D3D12 device-removed sentinel, and queue teardown with incomplete entries fail closed.
- The list wrapper now distinguishes successful native `Reset` from GPU completion: `ResetAfterNativeReset()` starts the next CPU recording epoch, while the queue ticket independently retains copies of previously submitted segments.
- Synthetic tests cover capture survival across list reset, retirement only after the matching fence value, safe pre-submit cancellation, quarantine after possible submission, and device-removal quarantine.
**Ownership and integration limits**
- This increment retains only command-recorder segments. It does **not** prepare, merge, retain or retire Engineer 1's `DescriptorSubmissionLease` from PR #5.
- It is not wired through PR #7's `SubmissionScheduler`; the native wrapper still submits synchronously. Queue-local Present ordering, cross-queue dependencies and a unified resource/descriptor retirement record are not yet implemented.
- Engineer 1 continues to own descriptor heap/table validation, snapshot/version semantics and the opaque move-only descriptor lease. Engineer 2 owns the queue submission boundary, queue-local fence marker, retirement and quarantine. Do not merge PR #5's `ConsoleDevice.cpp` changes with this branch until the two sides agree on a common batch lease type, failure contract and all-queue completion model. The branches currently modify the same source file independently.
- Stage 3 remains on its own SixEra branch, has no PR yet, and has no exact-head CI run. The tests are authored but not executed in CI. Do not claim native D3D12 integration, GPU lifetime qualification, performance, title compatibility or completion of Stage 3.
- No OpenEra file or branch was changed. This implementation remains SixEra-only pending a separate file-level review against OpenEra's original clean-room policy. Its current dependency on the VIctory-derived Stage 2 recorder is not a blanket backport authorization.
## Engineer 1 / Engineer 2 submission-batch contract proposal — 2026-12-20
- Added [SUBMISSION-BATCH-LIFETIME-CONTRACT.md](SUBMISSION-BATCH-LIFETIME-CONTRACT.md), a proposed shared API boundary and acceptance matrix. It is a proposal only; neither owner has approved the concrete interface yet.
- The proposal makes descriptor-lease acquisition synchronous at queue admission, before asynchronous scheduler preparation; requires pre-submit revalidation of that same snapshot rather than silent reacquisition; and defines all-lists-or-none batch admission.
- It distinguishes queue-local fence domains, independent retention when a descriptor/resource version is used by multiple queues, the post-Execute uncertainty boundary, and quarantine ownership that survives queue teardown. Execute/Wait/Signal/Present must share one per-queue ordering domain.
- Added a synthetic two-queue regression in tests/CommandRecorderTests.cpp: two independent retirement managers retain the same modeled descriptor-snapshot owner; completion on queue A does not release queue B's reference; queue B retires only at its own fence value. This models shared-owner lifetime, **not** actual PR #5 lease integration.
- Exact Stage 3 branch head after these additions: 793ad46436601ec2680504d20335e04bdc64e4f2 (test commit; proposal doc is its parent 71580e5162976db1422495cfd927b4142052e539). No exact-head CI run exists yet.
- Rechecked PR #5 exact-head workflow [#50593040412](https://github.com/HelaFaye/SixEra/actions/runs/50593040412): MSVC + Core Check/CTest, Clang-CL/CTest and compatibility docs passed; clang-format passed but clang-tidy failed `bugprone-exception-escape` in Engineer 1's `DescriptorSubmissionLease::Merge(DescriptorSubmissionLease&&)`. The `noexcept` function can allocate while growing its vector. Engineer 1 owns this repair; Engineer 2 did not modify descriptor implementation files.
- PR #7's exact-head workflow [#50569614307](https://github.com/HelaFaye/SixEra/actions/runs/50569614307) passed all four jobs. PR #8 and #9 remain green at their recorded exact heads. These are component-level CI results, not evidence of a unified queue/descriptor runtime.
- No change to `ConsoleDevice.cpp` was made in this step. No Windows D3D12 runtime test, GPU test, GTA VI compatibility result, performance result or OpenEra backport is claimed.
## Descriptor/queue parallel CI and integration checkpoint — 2026-12-21
Exact-head component CI is now green on the current review heads:
| Stage | PR | Head | Exact-head CI | Result |
|---|---:|---|---|---|
| Bounded scheduler | #7 | `c97b3c9` | [#50569614307](https://github.com/HelaFaye/SixEra/actions/runs/50569614307) | 4/4 passed |
| Bounded recorder | #8 | `83c2815` | [#50573052399](https://github.com/HelaFaye/SixEra/actions/runs/50573052399) | 4/4 passed |
| Native list recording | #9 | `b7f8b5e` | [#50592155702](https://github.com/HelaFaye/SixEra/actions/runs/50592155702) | 4/4 passed |
| Queue capture retirement | #10 | `5239df2` | [#50645125869](https://github.com/HelaFaye/SixEra/actions/runs/50645125869) | 4/4 passed |
| Descriptor tracking/lease | #5 | `561c7ff` | [#50845026937](https://github.com/HelaFaye/SixEra/actions/runs/50845026937) | 4/4 passed |
All five PRs remain draft/open. CI validates each isolated component but does not prove a combined descriptor/queue implementation.
### Integration is still a blocking engineering task
- Descriptor PR #5 has `ListBindings::PrepareDescriptorLease()` in `src/Graphics/ConsoleDevice.cpp`. It builds table ranges, checks expected generations and polls write-watch around `DescriptorHeapTracker::AcquireRanges()`. The helper is not yet invoked by the native queue submission path.
- The move-only `DescriptorSubmissionLease` supports merge, read-only slot snapshots and RAII release, but has no public pre-submit validation method for the same admitted snapshot.
- Queue PR #10 retains `CommandRecorder` segments only. Its ticket is reserved before execution, marked as possibly submitted immediately after ExecuteCommandLists, and committed against a same-queue internal fence or quarantined if signaling is uncertain. It does not yet retain the actual descriptor lease.
- Stage 3 remains separate from PR #7's tested `SubmissionScheduler`; the scheduler is not yet wired into the native queue adapter.
- PR #5 and PR #10 both modify `src/Graphics/ConsoleDevice.cpp`. Their shared-file integration must be coordinated explicitly; do not merge one branch over the other.
- The shared batch-lifetime document remains a proposal until both owners approve the concrete API, failure contract, validation semantics and queue/fence ownership.
Write-watch remains page-granular detection/invalidation, not a CPU write-protection barrier. It cannot prevent a raw CPU write racing after the final poll. A real Windows write-watch allocation test, same-lease pre-submit invalidation tests, atomic multi-list admission, multi-queue lease retirement and uncertain-submission quarantine tests remain gates.
No Windows D3D12 runtime, GPU, live-title, GTA VI, Orange Pi/MI50 qualification or performance result is established by these host CI runs. No OpenEra backport is proposed.
 
## Descriptor-to-queue integration candidate — 2026-12-21
A dedicated integration branch, `integration/descriptor-queue-batch-20261221`, is being assembled from the latest independent Engineer 1 and Engineer 2 heads on top of integration tip `18526081d4600b3cce4c10b0a47a6e5fccb02d6a`. Both original draft PR branches remain untouched.
- Engineer 1 descriptor PR #5 head: `6c57ef6099a156b5f1913c80af0e006e6fc0c021`. Its new exact-head run [#50877718353](https://github.com/HelaFaye/SixEra/actions/runs/50877718353) is pending. The two previous runs exposed formatting violations in the slot-pin initializer; the current change replaces that initializer with positional aggregate initialization and needs its own complete CI result.
- Engineer 2 Stage 3 PR #10 head: `936065703ddaec6b3edacb6bd1e7ea101e48efd1`; exact-head [run #50853220862](https://github.com/HelaFaye/SixEra/actions/runs/50853220862) passed all four jobs.
- Belobug PR #10 source-only validation passed exact private source SHA `48bac6e6623726f166e65289749262c20de6e720` on public runner [run #50851850800](https://github.com/HelaFaye/vicerpf/actions/runs/50851850800): private-source preflight, Clippy, diagnostics tests, default tests, PowerShell parse, publisher self-tests all passed. Private asset smoke was intentionally skipped with blank bundle tag.
### Merge analysis
The common source ancestor for the descriptor and queue branches is `31f2e3d2ff592c2aa7f908fce230319b1fdadfe1`. The descriptor and queue modifications to `src/Graphics/ConsoleDevice.cpp` were combined by a three-way line merge against that ancestor: 71 descriptor hunks and 84 queue hunks, with zero overlapping hunks. The CMake target and test-registration additions were combined rather than choosing either side. The integration branch is a candidate for review and CI, not a merged PR.
### Remaining implementation gate
The candidate presently brings both independent implementations into one source tree, but it does **not** yet make the queue-retirement owner retain the actual `DescriptorSubmissionLease`. The next integration change must acquire each per-list lease synchronously before queue-wrapper return, merge all leases atomically into a move-only batch owner, revalidate that same lease with `ValidateDescriptorSubmissionLease()` at the ordered pre-submit boundary, and transfer it to the same queue-local retirement ticket as recorder captures before native execution. Same-queue fence completion must release the queue's lease reference; failed signaling, device removal or uncertain completion must quarantine both recorder and descriptor captures.
Required combined tests include failed second-list admission (no partial execution), invalidation while preparation is paused (same lease rejected), duplicate lease merge/accounting, two independent queue fences retaining one resource independently, failed-signal quarantine, and device-removal/queue-teardown paths.
No Windows D3D12 runtime, live-title, GTA VI, Orange Pi/MI50, performance, or OpenEra compliance claim is made by the isolated component runs or the candidate source merge.

## Combined descriptor lease retirement — 2026-12-21

PR #11's integration branch now has an implementation commit that transfers actual `DescriptorSubmissionLease` owners into the queue-retirement ticket alongside recorder captures. Queue admission acquires and merges the list leases synchronously; pre-submit validates the same lease; success retires against the same queue's marker fence; cancellation releases before submission; failed/uncertain post-execute paths quarantine.

The internal `QueuePresent` direct-native path now shares the per-queue submission mutex with Execute/Wait/Signal. New synthetic tests use real `DescriptorHeapTracker` leases to cover independent queue fence retirement, pre-submit invalidation cancellation, second-list admission failure, ordinary cancellation and uncertainty quarantine.

The latest source head is being validated by exact-head PR #11 CI. This is still host/synthetic evidence only. Scheduler wiring, full queue-wide ordering beyond the serialized wrappers, root-signature DATA_* semantics, opaque native descriptor-byte mirror population, write-watch race limitations and Windows runtime qualification remain separate gates.

## Shader translator fix — 2026-12-22 (v_mov_b32)

- `fix/rdna2-vmov-abs-neg-bits-20261222` (PR #18, merged into PR #1's branch): VOP3 `v_mov_b32` now applies `abs`/`neg` to the sign bit; they were dropped. Port record in `docs/PORTING-DECISIONS.md`; the same change is OpenEra PR #31. The hardware behaviour is unverified on RDNA. CI passed on Windows, both WARP tests included (runs 51047426678 and 51049059840); nothing has run on a Radeon card.

## Shader translator fix — 2026-12-22

- `fix/rdna2-cvt-rpi-exact-half-20261222` (PR #15, merged into PR #1's branch after #18): `v_cvt_rpi_i32_f32` now rounds the exact value half up. Port record in `docs/PORTING-DECISIONS.md`; the same change is OpenEra PR #28. CI passed on Windows, both WARP tests included (runs 51047426678 and 51049059840); nothing has run on a Radeon card.

## VIctory pin moved — 2026-12-22

- `vendor/VIctory` now points at Belobug `7048b75` (was `8f27949`): 48 commits, recorded in `docs/PORTING-DECISIONS.md`. A reference update only; no SixEra code changes. Checking out the submodule needs read access to the private Belobug repository, as before.

## Shader translator fix — 2026-12-23 (16-bit float rounding)

- `fix/rdna2-f16-rounding-20261223` (based on PR #1's head `eca41a1`): 16-bit float results round to nearest even as the ISA's default MODE does, and `v_cvt_pkrtz_f16_f32` truncates, on every host (WARP's `f32tof16` truncates). The translation folder moves to `Dxil4`. Port record in `docs/PORTING-DECISIONS.md`; the same change is OpenEra PR #33.

## Repository status refresh — 2026-12-27

The default-branch status is now summarized in [REPOSITORY-STATUS.md](REPOSITORY-STATUS.md). The key distinction is between merged baseline code and open proposal branches:

- Comparative protocol PR #26 is open; exact-head CI run #52072933060 passed.
- Versioned experiment schema/offline comparator PR #27 is open and stacked on #26; exact-head CI run #52073881293 passed.
- DescriptorDirtySet independent-oracle PR #28 is open and stacked on descriptor PR #5. Runs #52080560580 and #52081561383 both failed only clang-format; the other three checks passed or completed successfully on #52081561383. The test declaration was adjusted again at exact head `602e0f100795b6b759145efea2c0466a602ea5e1`. The replacement exact-head workflow [#52081692243](https://github.com/HelaFaye/SixEra/actions/runs/52081692243) is in progress, so the oracle is not yet CI-qualified.
- These PRs do not mean the comparative benchmark pipeline is complete. No candidate adapter, deterministic benchmark driver, local performance dataset, or actual-title A/B qualification exists yet.
- The descriptor oracle is test-only and uses synthetic slot IDs. It does not change production synchronization and does not introduce title-derived data into CI.

Other active PR chains (DirectStorage telemetry, queue capture, streamed-texture lifetime, submission scheduling and descriptor integration) remain independent. Check each PR's base and exact-head CI before integrating; do not infer that an open branch is part of main.

