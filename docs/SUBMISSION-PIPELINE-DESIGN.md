# SixEra submission pipeline design

Last revised: 2026-12-19  
Status: Stage 1 bounded scheduler primitive is implemented in draft PR #4; it is not wired into the D3D12 runtime. Compiler fixes exist in `e5d39a6`, but neither that commit nor the subsequent documentation tip has an exact-head CI run. A clang-format failure remains unresolved.

## Scope and ownership

Engineer 2 owns native list-call recording, bounded preparation, per-queue submission ordering, D3D12 queue/fence operations, and scheduler shutdown/error handling. Engineer 1 owns descriptor heap/mirror state and defines the descriptor pre-submit synchronization API.

This design is independent of Engineer 1's branch. It does not modify `ConsoleDevice.cpp`, shared queue wrappers, or descriptor implementation until the pre-submit contract is agreed. The branch starts from the current SixEra integration head and does not depend on descriptor PR #2/#3.

## Verified native baseline

At integration commit `1a6170b34add5c65ccaa0e028c467a1f6682b8e7`:

- `src/Graphics/ConsoleDevice.cpp` creates D3D12-backed stand-ins for console objects. `ListStandIn` adds the console list state block; `StandIn` owns the host COM interface and optional `ListCommands` state.
- List methods currently forward to `ID3D12GraphicsCommandList` from the title's call thread. For example `ListDrawInstanced` applies the native pipeline/bindings and invokes `DrawInstanced` immediately.
- `QueueExecuteCommandLists` unwraps the supplied lists and invokes host `ID3D12CommandQueue::ExecuteCommandLists` immediately. It then applies CPU writes associated with those lists. There is no list translation worker or per-queue submission coordinator in this path.
- `QueueSignal` and `QueueWait` call the host queue directly. Queue fence mirrors and `LastSignaled` already exist, and device removal is reported through fence/device checks.
- `AllocatorReset` and `ListReset` reset host allocators/lists directly. Introducing background preparation therefore requires explicit ownership of recorded operations and must prevent reset/release from invalidating anything still being prepared or submitted.
- `src/Kernel/TaskQueue.*` implements the GDK task-queue API. Its pending work is held in a `std::deque` and it does not expose the bounded, per-D3D12-queue ordering and in-flight GPU resource lifetime required here. It must not be repurposed as the GPU submission scheduler.

Relevant native files: `src/Graphics/ConsoleDevice.cpp`, `src/Graphics/ConsoleDevice.h`, `src/Kernel/TaskQueue.cpp`, `src/Kernel/TaskQueue.h`, `src/Kernel/Async.cpp`, and `src/Kernel/Async.h`.

## Pinned VIctory reference and what it establishes

Reference repository: `HelaFaye/Belobug-HUD-Audit-Handoff`, immutable pin `8f27949d74de1da2caf8aa597fdcd328b85ea906`, GPL-3.0-or-later. Do not move the SixEra submodule pin as part of this work.

| Source path | Observed design to adapt |
|---|---|
| `crates/victory-gpu/src/list.rs` | List lifecycle, split points at waits, detach/recycle and resource ownership. |
| `crates/victory-gpu/src/list/thin.rs` | Record title list calls as ordered words/blobs; copy call-time arrays/structures and descriptor view records; replay calls on a host list from worker threads; hand off chunks at 1,024 words. |
| `crates/victory-gpu/src/queue.rs` | Per-queue submission semantics, wait-cut behaviour, fence and present operations. |
| `crates/victory-gpu/src/queue/behind.rs` | One coordinator lane with monotonically numbered operations; respect each queue's head and its waits; keep signals/waits/presents in the same queue order; join only proven-independent runs. |
| `crates/victory-gpu/src/host/upq.rs` | Cross-queue upload dependency: copy queue signals a fence and drawing queue waits before consuming uploaded data. |
| `crates/victory-gpu/src/host/rec.rs`, `place.rs`, `send.rs`, `card_steps.rs` | Deferred barriers, copy placement and data/resource ownership across preparation and execution. |
| `crates/victory-gpu/src/cores.rs` | Optional worker affinity; optimization only, not a correctness dependency. |

Important adaptation: the source's `READY` and per-recording chunk queues are dynamically growing queues. Its submission lane applies backpressure through `VICTORY_SUBMIT_DEPTH` (default 64 submissions), but that is not a sufficient byte-level cap for a native implementation. SixEra must bound both queued batch count and retained recording/argument bytes, with producer backpressure and explicit cancellation/failure results.

The source's performance observations in `docs/findings.md` are Belobug measurements on its RX 7900 XTX system, not SixEra benchmarks. They are motivation, not acceptance criteria or claims.

## Required native architecture

1. **Per-list recorder.** Each title list has one recording owner at a time. Calls append compact operation IDs, scalar arguments and owned copies of pointer-backed arrays/structures. The recorder never stores borrowed pointers whose memory the title can mutate after the call. A fixed maximum chunk size and a byte-accounted bounded handoff prevent unbounded accumulation.
2. **Bounded preparation pool.** A fixed worker set replays independent list recordings onto runtime-owned host command lists. The number of outstanding batches and total retained bytes are bounded. Reaching either limit blocks the producer or returns an explicit stop/failure result; it never silently drops a command. Each list's operations replay strictly in their recorded order.
3. **Per-queue ordered coordinator.** Every operation for a given native D3D12 queue—execute, wait, signal, and any present/queue-local operation—receives a sequence while the queue admission lock is held. Preparation may finish out of order; the coordinator consumes prepared operations in sequence order. Use one lane per native queue so independent queues can make progress independently.
4. **Cross-queue dependencies.** Preserve D3D12 fence semantics: a signal remains behind all earlier operations on its queue; a wait remains ahead of all later operations on its queue. A copy/upload queue can overlap graphics preparation only when the consuming queue waits on the corresponding fence before use. Do not replace GPU-side dependencies with CPU waits unless the documented fallback is required.
5. **Descriptor pre-submit boundary.** Engineer 1 owns descriptor record/heap/mirror implementation and the hook contract. Engineer 2 owns calling that hook exactly once after the matching submission has finished preparation and immediately before the relevant execute is enqueued. The hook must expose the descriptor snapshot's required lifetime and thread-safety rules, and propagate failure so a stale/partial descriptor snapshot is never submitted. Its exact signature is intentionally unresolved pending the Engineer 1 agreement.
6. **In-flight lifetime.** A successful CPU-side `ExecuteCommandLists` call does not mean the GPU has finished. Keep command allocators, command lists, uploads, descriptor snapshots, resources and callbacks alive until the queue fence proves retirement. Do not allow allocator/list reset or COM release while preparation or GPU use can still reference them.
7. **Failure and shutdown.** Capture worker exceptions and HRESULT failures; stop admission on fatal device/queue failure; cancel only work not yet submitted; retain already-submitted resources until their fences complete or the device is confirmed removed. Graceful shutdown drains accepted operations in order. Abort shutdown cancels queued/prepared work, joins workers, and releases only resources that are not in flight.

## Initial implementation sequence

- Stage 0: source-to-native crosswalk, ordering/lifetime contract and tests plan (this document).
- Stage 1: **implemented as an isolated primitive in draft PR #4; exact-head validation pending** — host-testable bounded batch/worker/coordinator with count and byte limits, FIFO sequence assignment, producer backpressure, cancellation, exception propagation, pre-submit hook seam and deterministic shutdown. Run #50544744185 found 114 clang-format diagnostics, two Clang-CL errors from const futures, and MSVC C26432 on the scope guard. Commit `e5d39a6` corrects the two compiler defects; no run on that commit was available yet, and clang-format remains uncorrected. It is not integrated into the console queue yet.
- Stage 2: add per-list operation encoding and host-list replay, with command-call coverage tests and call-time argument ownership.
- Stage 3: connect a per-D3D12-queue lane; sequence execute/wait/signal/present consistently and hold resource ownership through fence retirement.
- Stage 4: integrate Engineer 1's agreed pre-submit hook, then test the combined descriptor/scheduler boundary. Avoid shared `ConsoleDevice.cpp` edits before that agreement.
- Stage 5: Windows D3D12 integration tests for device removal, queue waits/signals, allocator/list reuse and shutdown.

## Acceptance tests

- Every recorded call is replayed exactly once and in per-list order; bounded chunk/batch limits never overflow or drop commands.
- Producers block or receive an explicit stopping/error outcome at capacity; count and byte limits include work that is queued, preparing and prepared but not yet submitted.
- Independent lists may prepare in parallel, while the coordinator submits all operations in each queue's assigned sequence.
- Queue wait/signal ordering and copy-to-draw fence dependencies match D3D12 semantics.
- The descriptor hook runs at the agreed boundary before the associated command list reaches `ExecuteCommandLists`; its failure prevents submission and reaches the queue error path.
- Cancelled, failed and abandoned list recordings release their owned blobs and COM references exactly once.
- Allocators, lists and other resources remain alive until their GPU fences complete; after device removal, retirement follows a documented safe teardown path.
- Empty/full queues, worker preparation failures, submit failures, cancellation racing with preparation, graceful drain, abort shutdown and repeated shutdown are deterministic under host tests.
- Host tests use synthetic command records and do not require a game, game assets or private title data.

## Provenance and OpenEra boundary

Record the exact VIctory source files, commit, GPL-3.0-or-later notices, native destination files, semantic differences and regression tests in the PR. Keep the submodule pin fixed.

SixEra-only implementation is not automatically eligible for OpenEra. A backport to `HelaFaye/OpenEra` is permitted only after a separate, per-change review proves compliance with the unchanged original OpenEra `CONTRIBUTING.md`. A compatible source licence is necessary but not sufficient: every structure, constant and API behaviour must be grounded in public documentation or observations from titles the contributor owns; no undocumented console layout may be copied from VIctory/Belobug or another reverse-engineering project. The OpenEra-specific compiler, test, clang-tidy and documentation gates must also pass. Until then, keep this work SixEra-only.


## Exact CI failure/fix record

Run [#50544744185](https://github.com/HelaFaye/SixEra/actions/runs/50544744185) tested pre-fix code head `be642e88...`. MSVC Core Check failed on C26432 for `ActiveSchedulerScope`; Clang-CL failed at `SubmissionSchedulerTests.cpp:120` and `:248` because `std::future::get()` was called on const futures. Run [#50545144978](https://github.com/HelaFaye/SixEra/actions/runs/50545144978) tested the docs-only `da88a76...` head, not the code fix, and reproduced the Clang-CL future errors. Code commit `e5d39a6...` deletes the guard's move operations explicitly and makes both test futures mutable. Exact-head validation is still required.

Clang-format 22.1.8 reports 114 violations across the three scheduler/test files. The formatting executable was not available locally, so no style-only manual approximation or lint suppression was applied. Run the repository's formatter on those files before treating Stage 1 as CI-clean.






## Current scheduler PR #4 verification — 2026-12-19

- PR #4 remains open and draft at branch head `1dcddd82875c3c7aba4437d9291e028d0cebd4b4`, targeting `integration/victory-full-port-20261219`; its recorded PR base SHA remains `1a6170b34add5c65ccaa0e028c467a1f6682b8e7`.
- Exact-head API checks for `1dcddd82875c3c7aba4437d9291e028d0cebd4b4` show zero check runs, zero commit statuses and zero `pull_request` workflow runs. This documentation refresh is not scheduler validation.
- The last available scheduler workflow is [#50545144978](https://github.com/HelaFaye/SixEra/actions/runs/50545144978) on older pre-fix head `da88a76febbb8ea1abee1a3c04fb2a804dcdf68c`, not compiler-fix commit `e5d39a6`. It failed MSVC + Core Check, Clang-CL and clang-format; compatibility docs passed; tests and clang-tidy were skipped. The 114 clang-format 22.1.8 violations and original compiler diagnostics remain recorded above.
- Compiler-fix commit `e5d39a69463e37a0e0e272227d1af729153fea5e` has no exact-head CI run, and no later formatter/build/test pass has established the scheduler implementation as clean.
- `.github/workflows/ci.yml` exists on integration but not default `main`, whose workflow directory contains only `sixera-bootstrap.yml`. The connected GitHub API has no workflow-dispatch action; no changes were made to `main`.
- The integration tip at verification is `1caf3a2702a70ae07c7ddfec36a89a5fe5fb73b6`. The scheduler branch is diverged **34 commits ahead / 5 behind**, merge base `1a6170b34add5c65ccaa0e028c467a1f6682b8e7`; GitHub reports `mergeable_state=dirty`. The five integration-only commits update docs/policy/handoffs and overlap Engineer 2's tracking docs.
- No merge, rebase, reset, force update or overwrite was performed. The newly advanced integration docs should be reconciled deliberately while preserving both engineers' updates.
- Keep PR #4 draft. The scheduler remains an isolated bounded-preparation/FIFO-submit primitive, with no descriptor lease attachment, D3D12 queue/fence retirement, per-list record/replay or runtime qualification.


## Integration-base drift — 2026-12-19

- Integration branch tip at this update: `1caf3a2702a70ae07c7ddfec36a89a5fe5fb73b6`. Scheduler branch prior to this docs refresh: `1dcddd82875c3c7aba4437d9291e028d0cebd4b4`.
- GitHub compare reports the scheduler branch diverged 34 commits ahead and 5 behind, merge base `1a6170b34add5c65ccaa0e028c467a1f6682b8e7`.
- The five integration-only commits are `07a92864f54676f79bae5adea4b841101d63ef4d`, `5eb73df235ac671844b6dc9af877a95b5f93ee94`, `abac7551f418684f3cabdb7b4ac4044a3cd15ce6`, `850feb78a28d5797f44b385c60a176d12ee551c8`, and `1caf3a2702a70ae07c7ddfec36a89a5fe5fb73b6`. The latest commit documents native descriptor heap write/copy integration; the full integration-only diff is docs/handoff/policy only, with no scheduler C++ or test path.
- Shared docs include Engineer 2's handoff, porting plan, progress log, parity matrix and porting decisions. The integration side also updates `AGENTS.md`, `docs/ENGINE-INTEGRATION.md` and Engineer 1's descriptor handoff.
- GitHub reports PR #4 `mergeable_state=dirty`. No merge, rebase, reset, force update or overwrite was performed. Reconcile the overlapping documentation deliberately; preserve the new Engineer 1 descriptor status and queue/fence requirements.
- PR #4 remains draft and has no exact-head CI.


## Engineer 1 descriptor implementation — current interface and exact-head CI

Engineer 1's draft [PR #5](https://github.com/HelaFaye/SixEra/pull/5) is at `b4fb617c3586d78b19f661a7f8830af18f6770f2` on `feat/descriptor-mirror-runtime-20261219`, based on PR #3 head `3495633fc40acd235141db044571499626d8696d`. It remains open/draft and GitHub reports it mergeable with state `unstable`.

### Current implementation

- Descriptor heap creation tracks heap state/CPU-handle ranges and retains native heap/title-allocation lifetime.
- Selected RTV, SRV, UAV, DSV, sampler and address-based SRV writes run the native operation inside `WriteWith`, then publish slot/resource metadata.
- `CopyDescriptorsSimple` uses `CopyFromWith`; general multi-range `DeviceCopyDescriptors` expands source/destination ranges into per-slot mappings and uses `CopyBatchWith` for fully tracked copies. It supports differently segmented ranges with equal totals and multiple heaps, validates matching descriptor type, non-shader-visible source heaps, bounds and alignment in the native adapter, rejects overlap and repeated destinations, locks participating heaps in stable order, and publishes metadata transactionally.
- Commit `3c0cfc3` rejects malformed handles owned by tracked heaps rather than treating them as unrelated external handles; commit `de7ed94` rejects partially tracked copy operations and serializes heap close with tracker access.
- Microsoft documents equal aggregate source/destination descriptor counts with potentially different range segmentation, matching heap types, non-shader-visible source heaps and shader-visible or non-shader-visible destinations: [Copying Descriptors](https://learn.microsoft.com/en-us/windows/win32/direct3d12/copying-descriptors).

### Latest corrective changes and current CI

- Commit `fb1394adc811791609bba925ad766385e3c9081f` addresses the three compiler errors observed on head `de7ed94`: removes the D3D12 heap-flag constant from the tracker compilation unit (the `ConsoleDevice.cpp` adapter performs the source-visibility check), replaces `.at()` on `std::span` with indexed access, and copies resource references into mutable prepared vectors before `Publish`.
- Formatting-only follow-up is `b4fb617c3586d78b19f661a7f8830af18f6770f2`.
- Exact-head run [#50548904528](https://github.com/HelaFaye/SixEra/actions/runs/50548904528) targets `b4fb617...` and remains in progress at this update:
  - Compatibility docs: passed.
  - clang-format: failed; clang-tidy was skipped.
  - MSVC + Core Check: build in progress.
  - Clang-CL: build in progress.
- Current clang-format diagnostics are in `ConsoleDevice.cpp` lines 2346, 2351, 2370–2374, 3580, 3585, 4337–4342, and `DescriptorHeapTracker.cpp` lines 320, 362–364.
- The previous exact-head run [#50548387591](https://github.com/HelaFaye/SixEra/actions/runs/50548387591) on `de7ed94...` failed both compilers on the three source errors now changed by `fb1394a`, and failed clang-format. The current exact-head compiler run is the proof required for those fixes.
- Tests have not run on the current head yet. Keep PR #5 draft until both builds, tests, clang-format, clang-tidy and compatibility docs pass on one exact SHA.

### Remaining runtime gaps

- Current `ConsoleDevice.cpp` still has no `DescriptorHeapTracker::Acquire` call. The move-only `DescriptorSubmissionLease` is not attached to command-list submission.
- No `DeviceCreateConstantBufferView` shim was found; CBV write coverage remains unimplemented.
- GPU descriptor handle/root-table resolution, root-signature range/volatility interpretation, command-list binding snapshots, draw/dispatch lease acquisition and queue/fence retirement remain unimplemented.
- Explicit-slot `Acquire(span<const uint32_t>)` requires a resolver that derives every referenced descriptor from recorded command lists/root-signature semantics.
- Extend `CopyBatchWith` tests for invalid bounds/type/source visibility, no partial metadata publication after a later invalid mapping, and opposing concurrent multi-heap copies to exercise lock ordering.

### Scheduler / descriptor adapter contract

1. Instantiate one scheduler per native D3D12 queue; FIFO ordering is per queue and cross-queue dependencies require explicit fence coordination.
2. `BeforeSubmit` executes in sequence immediately before `Submit`; it must resolve the complete slot set and acquire/merge move-only leases.
3. Keep move-only lease state in a copyable shared holder because scheduler callbacks use `std::function<void()>`.
4. `Submit` transfers resource/heap ownership to a per-queue fence-retirement manager before returning. Scheduler `Wait` indicates CPU callback completion, not GPU completion.
5. Scheduler admission bytes release on CPU callback return; a separate GPU in-flight count/byte budget must remain held until all queue fences complete.
6. Scheduler `Cancel` runs after pre-submit failure and if `Submit` throws. `Submit` may throw only if no queue operation was enqueued. If enqueue may have occurred but fence signalling fails, quarantine lease/resources until device removal/teardown proves safety.
7. Agree on lease holder, slot resolver, queue/fence retirement owner, multi-queue lifetime, quarantine and shutdown semantics before shared runtime edits.

## Descriptor lease and queue-retirement design gate

The scheduler's `BeforeSubmit` callback is the ordered pre-submit seam. Its descriptor lease must be acquired from the exact slot references resolved for each batch, merged across every participating heap, and held through the D3D12 queue completion points. `Submit` must atomically hand the lease to a fence-retirement owner before returning. The current scheduler releases its own byte budget after the CPU callback returns; impose a separate fence-pending count/byte budget to prevent unbounded GPU in-flight ownership. Since scheduler failure handling invokes `Cancel` if `Submit` throws, `Submit` may throw only before any queue enqueue is possible. If the queue may own the work but signalling fails, quarantine the lease and surface device failure separately; never cancel/release it as unsubmitted. The tracker currently exposes explicit-slot `Acquire` only, so root table decoding/range semantics and slot-set derivation must be implemented before this seam can provide complete descriptor coverage.
