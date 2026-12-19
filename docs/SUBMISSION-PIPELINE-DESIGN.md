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

- PR #4 remains open and draft at branch head `9220821c8a6215aaea37f84764736a0c22a00ff8`, targeting `integration/victory-full-port-20261219`; recorded base SHA `1a6170b34add5c65ccaa0e028c467a1f6682b8e7`.
- Exact-head API checks for `9220821...` show zero check runs and zero commit statuses. The latest PR #4 changes are documentation-only and do not validate scheduler C++.
- Last scheduler workflow with implementation results remains [#50545144978](https://github.com/HelaFaye/SixEra/actions/runs/50545144978) on older `da88a76...`, not compiler-fix `e5d39a6`. MSVC + Core Check, Clang-CL and clang-format failed; compatibility docs passed; tests and clang-tidy were skipped. It reported 114 clang-format 22.1.8 diagnostics.
- Compiler-fix `e5d39a69463e37a0e0e272227d1af729153fea5e` has no exact-head Windows workflow run. No later formatter/build/test pass establishes scheduler code as clean.
- Current integration tip is `cca8c81ebcbc89c31fb208a6bd1113273241bbbd`. PR #4 is 45 commits ahead / 11 behind, merge base `1a6170b34add5c65ccaa0e028c467a1f6682b8e7`; GitHub reports `mergeable_state=dirty`. The base-only commits are documentation/policy/handoff updates overlapping this branch's docs; they do not establish scheduler implementation/test results.
- No merge, rebase, reset, force update or overwrite was performed. Preserve both branches and reconcile shared documentation deliberately.
- The scheduler remains an isolated bounded-preparation/FIFO-submit primitive. It is not wired into `ConsoleDevice.cpp`; per-list record/replay, descriptor lease attachment, native D3D12 queue/fence adaptation and fence-safe retirement remain unimplemented.


## Integration-base drift — 2026-12-19

- Current integration tip: `cca8c81ebcbc89c31fb208a6bd1113273241bbbd`; scheduler branch at this documentation refresh: `9220821c8a6215aaea37f84764736a0c22a00ff8`.
- PR #4 is 45 commits ahead / 11 behind integration; merge base `1a6170b34add5c65ccaa0e028c467a1f6682b8e7`.
- Integration-only commits update docs, policy and engineering handoffs, including the stricter OpenEra backport gate, `ENGINE-INTEGRATION`, both engineer handoffs, plan, progress and parity. They do not establish scheduler implementation/test results.
- PR #4 remains `mergeable_state=dirty`. No merge, rebase, reset, force update or overwrite was performed. Reconcile shared documentation deliberately before any synchronization.
- PR #4 remains draft and has no exact-head C++ CI.


## Engineer 1 descriptor implementation — current interface and exact-head CI

Engineer 1's draft [PR #5](https://github.com/HelaFaye/SixEra/pull/5) is at `69422f52eb9078619127de2faae47d5d862608e2` on `feat/descriptor-mirror-runtime-20261219`, based on PR #3 head `3495633fc40acd235141db044571499626d8696d`. It remains open/draft and mergeable against its own base.

### Current implementation coverage

- Native descriptor heap lifetime is tracked, and selected RTV, SRV, UAV, DSV and sampler writes execute native D3D12 operations inside tracker transactions before publishing slot generations/resource references.
- `CopyDescriptorsSimple` uses `CopyFromWith`; general segmented `DeviceCopyDescriptors` uses `CopyBatchWith`. It validates heap type, source visibility, increment/alignment/bounds, rejects overlap, duplicate destinations and partially tracked copies, locks heaps in stable order, then publishes copied metadata transactionally. `ViewTargets` metadata is propagated only for RTV/DSV copies.
- Root-signature versions 1.0, 1.1 and 1.2 are parsed into owned layouts. The layouts retain parameter type/visibility, descriptor range type/count/register/space/flags/offset, and `D3D12_ROOT_SIGNATURE_FLAGS`.
- Graphics/compute command-list state captures root signatures, shader-visible view/sampler heaps and root-table GPU handles. `ResolveGpuHandle` validates heap type, visibility flags, GPU base, increment alignment and usable capacity, then resolves root-table ranges to heap-relative slot ranges.
- `DescriptorHeapTracker::AcquireRanges` validates all requested ranges, locks unique heaps in stable `shared_ptr::owner_before` order, rechecks closed/poisoned state under those locks and captures slot generations/resource references as one coherent multi-heap snapshot. `ListBindings::PrepareDescriptorLease` builds an optional move-only lease for graphics/compute root-table state.
- Direct `CBV_SRV_UAV_HEAP_DIRECTLY_INDEXED` and `SAMPLER_HEAP_DIRECTLY_INDEXED` signatures are explicitly rejected during lease preparation until a direct-index lifetime policy exists. A non-null root signature whose layout cannot be parsed/represented is also recorded as unavailable and causes lease preparation to fail closed.
- `PrepareDescriptorLease` remains preparatory only: it is not invoked from `QueueExecuteCommandLists`; no lease is moved to queue-owned in-flight storage, paired with a fence value or retired on completion.

### Current exact-head CI

- Exact-head run [#50555242433](https://github.com/HelaFaye/SixEra/actions/runs/50555242433) targets `69422f5...` and is in progress:
  - Compatibility docs: passed.
  - clang-format: passed.
  - clang-tidy: running.
  - MSVC + Core Check: building.
  - Clang-CL: building.
  - No exact-head test result is available yet.
- Superseded run [#50555018145](https://github.com/HelaFaye/SixEra/actions/runs/50555018145) on `150aebe...` was cancelled after the branch advanced. Compatibility docs passed; clang-format failed and skipped clang-tidy; MSVC was still building; Clang-CL build passed but tests were cancelled.
- Exact-head run [#50554433387](https://github.com/HelaFaye/SixEra/actions/runs/50554433387) on `d9886bf...` completed with overall failure: Clang-CL build and all 342 tests passed; clang-format and compatibility docs passed; MSVC failed C26472 on the checked 64-to-32-bit narrowing at `ConsoleDevice.cpp:285`; clang-tidy failed across `DescriptorHeapTracker.h/.cpp`, `ConsoleDevice.cpp` and `DescriptorHeapTrackerTests.cpp`.
- Commit `150aebe` introduced `CheckedDescriptorSlot`, root-flag preservation and fail-closed direct-indexed/unparsed-signature handling. Commit `69422f5` refactors the validation state into `RootTableBindingState`; current exact-head CI must confirm the narrowing and clang-tidy fixes.
- Keep PR #5 draft until MSVC + Core Check, Clang-CL, tests, clang-format, clang-tidy and compatibility docs all pass on one exact SHA.

### Review hardening and remaining gates

- `DescriptorHeapTracker::ResolveGpuHandle` rejects poisoned heaps but does not yet test `m_closed`. `AcquireRanges` rechecks closed/poisoned state while locks are held, but the resolver itself should also reject a closed heap and have a direct closed-heap test.
- `PrepareDescriptorLease` currently validates table parameters in both graphics and compute root-signature state. Confirm whether both states must be complete for every command list, even when no draw/dispatch uses one pipeline mode; otherwise track which state is consumed by recorded commands and preflight only that state.
- `AcquireRanges` uses `SnapshotOne(slot, false)`, so any invalid/untracked slot rejects the entire combined lease. Keep this fail-closed unless a safe policy for unused table entries is established; add mixed-validity and no-partial-lease tests.
- Descriptor range static/volatile flags are retained but not yet applied to snapshot/update semantics. The opaque mirror descriptor storage/population/versioning path is not implemented.
- No `DeviceCreateConstantBufferView` shim was found; CBV write coverage remains an audit item.
- Direct CPU writes into title-owned descriptor heap memory are not yet detected by a write-watch or another proven interception path. API-call hooks alone do not establish coverage.
- Add parser/root-flag/direct-indexing tests, table binding and rebind invalidation tests, graphics/compute lease validation tests, multi-heap snapshot tests, closed/poisoned heap tests, and Windows native descriptor integration coverage.
- This remains partial descriptor heap/write/copy, root-table slot-range and lease-preparation work, not complete descriptor mirroring or GPU-safe submission.


## Descriptor lease and queue-retirement design gate

The descriptor side now exposes `PrepareDescriptorLease` backed by `AcquireRanges`, which captures resolved table slots under a coherent multi-heap shared-lock snapshot. It preserves root-signature flags and fails closed for direct heap-indexing modes and unparsed non-null signatures. That lease is not yet wired into queue execution.

The scheduler's `BeforeSubmit` callback is the ordered pre-submit seam. Before native `ExecuteCommandLists`, prepare every tracked list's lease, merge the batch leases, reserve queue-owned pending-retention capacity and abort the whole native batch if any required preparation fails. After the native queue call, move the lease into pending state and associate it with the next successful same-queue fence point. Retire only after fence completion.

CPU scheduler callback completion is not GPU completion. A queue operation may have been enqueued even if a subsequent signal fails; quarantine the lease/resources until device removal/teardown proves safe. Keep a distinct retirement domain per queue, aggregate all command-list leases in a batch, and do not release un-signalled work by timeout or inferred idleness.

Current ownership split: Engineer 1 owns descriptor validation, root-table resolution, slot snapshots and move-only lease preparation. Engineer 2 owns queue serialization, pre-submit invocation, queue retention, fence association, completion retirement and failed-signal/device-removal quarantine. The current queue wrapper does not yet perform any of these lease actions.
