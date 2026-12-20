# SixEra submission pipeline design

Last revised: 2026-12-19  
Status: Stage 1 bounded scheduler primitive is staged in draft PR #7 on the current integration base. It is not wired into the D3D12 runtime. Exact-head run #50558964771 on b163450e45eed4c510dcb761994185adc3a992de has passed compatibility docs and clang-format; MSVC/Core Check, Clang-CL builds and clang-tidy are still running, with tests pending. The older PR #4 branch is preserved separately and unchanged.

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
- Stage 1: **implemented as an isolated primitive in draft PR #7** — host-testable bounded batch/worker/coordinator with count and byte limits, FIFO sequence assignment, producer backpressure, cancellation, exception propagation, pre-submit hook seam and deterministic shutdown. The initial Windows run exposed clang-format violations; exact clang-format 22.1 formatting was applied in commit `db29ac667f43b0c7b0281f84b9824632fe03495e`, which changed only the scheduler header/source and scheduler tests. On exact PR head `b163450e45eed4c510dcb761994185adc3a992de`, run #50558964771 has passed clang-format and compatibility docs; MSVC/Core Check and Clang-CL builds plus clang-tidy are still running, and tests have not started. This primitive is not integrated into the console queue yet.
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

The initial formatter run reported 114 violations across the three scheduler/test files. The repository's Windows CI formatter was used to apply the exact clang-format 22.1 output in commit `db29ac667f43b0c7b0281f84b9824632fe03495e`. The subsequent exact-head run #50558964771 reports clang-format passed; clang-tidy remains in progress.


















## Current scheduler PR #4 verification — 2026-12-20

- PR #4 remains draft at `6d670282d381ae838f7d1e261510f7c0eb226be4`; no exact-head C++ checks. Current integration is `cca8c81...`; branch is 46 ahead / 11 behind with merge base `1a6170b...` and dirty merge state.
- Last scheduler implementation run remains #50545144978 on old `da88a76...`; it failed MSVC, Clang-CL and clang-format, and skipped tests/clang-tidy. Compiler-fix `e5d39a6...` has no exact-head run.
- Scheduler remains a host-side bounded worker/FIFO submit primitive, not wired to native queue/fence execution.


## Integration-base drift — 2026-12-20

- Integration tip `cca8c81...` is 11 commits ahead of PR #4's base; PR #4 is 46 ahead / 11 behind, dirty. Integration-only changes are documentation/policy/handoff changes.
- No merge, rebase, reset or force update has been performed.


## Engineer 1 descriptor implementation — current interface and exact-head CI

Engineer 1's draft [PR #5](https://github.com/HelaFaye/SixEra/pull/5) is at `91b4039a70cc3e2a24e237dabbe73681381f0544` on `feat/descriptor-mirror-runtime-20261219`, based on PR #3 head `3495633fc40acd235141db044571499626d8696d`. It remains open/draft and mergeable against its own base.

### Current implementation coverage

- Native descriptor heap lifetime is tracked, and selected RTV, SRV, UAV, DSV and sampler writes execute native D3D12 operations inside tracker transactions before publishing slot generations/resource references.
- `CopyDescriptorsSimple` uses `CopyFromWith`; general segmented `DeviceCopyDescriptors` uses `CopyBatchWith`. It validates heap type, source visibility, increment/alignment/bounds; rejects overlap, duplicate destinations and partially tracked copies; locks heaps in stable order and publishes copied metadata transactionally. `ViewTargets` metadata propagates only for RTV/DSV copies.
- Root-signature versions 1.0, 1.1 and 1.2 are parsed into owned layouts, retaining parameter type/visibility, descriptor range type/count/register/space/flags/offset and `D3D12_ROOT_SIGNATURE_FLAGS`. Graphics/compute command-list state captures root signatures, shader-visible view/sampler heaps and root-table GPU handles.
- `ResolveGpuHandle` validates heap type, required visibility flags, GPU base, increment alignment and usable capacity, then resolves root-table ranges into heap-relative slot ranges. Direct heap-indexing root-signature flags and unparsed non-null signatures fail closed during lease preparation.
- `DescriptorHeapTracker::AcquireRanges` validates all requested ranges, locks participating heaps in stable `shared_ptr::owner_before` order and captures slot generations/resource references as one coherent snapshot. It pins each unique heap/slot with `ActiveLeases`; writes, invalidation/publication and descriptor-copy destinations reject writes to pinned slots.
- `DescriptorSubmissionLease::Merge` preserves duplicate pin tokens from independently acquired leases; `Reset` releases each token. The same-slot duplicate-lease merge regression passes in the latest Clang-CL run.
- Static descriptor ranges now capture initial generations when the root table is recorded and compare them with the coherent pre-submit lease snapshot. Volatile ranges skip the baseline-generation check. Slot pins must remain held through GPU fence completion to enforce the lifetime promise.
- `ListBindings::PrepareDescriptorLease` builds a move-only lease from the resolved graphics/compute root-table state, but it is still not invoked from `QueueExecuteCommandLists`; no lease is transferred to queue-owned in-flight storage or retired against a fence.

### Current exact-head CI

- Exact-head run [#50556805587](https://github.com/HelaFaye/SixEra/actions/runs/50556805587) on `91b4039...` completed with overall failure:
  - Compatibility docs: passed.
  - clang-format: failed on three using-directive lines in `tests/DescriptorHeapTrackerTests.cpp:12–14`; clang-tidy was skipped.
  - MSVC + Core Check: failed build with six C26446 bounds-safety warnings in `DescriptorHeapTracker.cpp` at lines 63, 73, 75–76, 82 and 91; C2220 promoted them to errors. Replace the flagged `m_pins`/`m_slots` indexed accesses in lease reset with `gsl::at()`.
  - Clang-CL build: passed; test suite: 342/343 passed. The single failed test was `Descriptor heap tracker advances generations and leases old resource versions`: it expects `heap->Write(2)` to succeed while a lease is alive, but active slot pins correctly reject that write. Update the test to assert write rejection, verify the old generation/resource remains, release the lease, then write successfully and verify generation/resource release.
- The predecessor [#50556520627](https://github.com/HelaFaye/SixEra/actions/runs/50556520627) on `b654d75...` was cancelled as the branch advanced. Compatibility docs passed; clang-format failed at three locations; MSVC and Clang-CL did not provide completed exact-head results.
- The earlier `6240cd6...` run [#50555994130](https://github.com/HelaFaye/SixEra/actions/runs/50555994130) passed Clang-CL build/tests, clang-format and compatibility docs, but MSVC failed C26447 in `ConsoleDevice.cpp:337`: `TrackDescriptorWrite` is `noexcept` yet calls mutex-backed `DescriptorRanges::Owner()` outside a catch. That Owner lookup remains a known follow-up; do not forward the handle as external if lookup throws.
- Keep PR #5 draft until MSVC + Core Check, Clang-CL, tests, clang-format, clang-tidy and compatibility docs pass on one exact SHA.

### Review hardening and remaining gates

- `DescriptorHeapTracker::ResolveGpuHandle` rejects poisoned heaps but does not yet test `m_closed`. `AcquireRanges` rechecks closed/poisoned state under locks, but the resolver itself should also reject a closed heap and have a direct closed-heap test.
- `PrepareDescriptorLease` validates both graphics and compute root-table state. Confirm whether both modes must be complete for every command list even when no draw/dispatch uses one pipeline mode; otherwise track which table state is consumed by recorded commands.
- `AcquireRanges` uses `SnapshotOne(slot, false)`, so one invalid/untracked slot rejects the entire table lease. Keep this fail-closed unless safe semantics for unused descriptors are established; add mixed-validity/no-partial-lease tests.
- Descriptor range static/volatile flags are retained and static descriptor generations are checked at pre-submit. `DATA_VOLATILE`, `DATA_STATIC_WHILE_SET_AT_EXECUTE` and `DATA_STATIC` describe referenced data lifetime and are not yet enforced by a separate resource-data policy.
- No `DeviceCreateConstantBufferView` shim was found; CBV write coverage remains an audit item.
- Opaque mirror descriptor storage/population/versioning and direct CPU title-memory write-watch are not implemented.
- The lease is not queued yet. Engineer 2 owns preflight, batch merge, queue-owned retention, same-queue fence association, completion retirement and quarantine after uncertain enqueue/signal failure/device removal.
- This remains partial descriptor heap/write/copy, root-table range resolution, static-generation validation and slot-pin preparation, not complete descriptor mirroring or GPU-safe submission.

## Descriptor lease and queue-retirement design gate

The descriptor side now exposes `PrepareDescriptorLease` backed by `AcquireRanges`, which captures resolved table slots under a coherent multi-heap shared-lock snapshot. It preserves root-signature flags and fails closed for direct heap-indexing modes and unparsed non-null signatures. That lease is not yet wired into queue execution.

The scheduler's `BeforeSubmit` callback is the ordered pre-submit seam. Before native `ExecuteCommandLists`, prepare every tracked list's lease, merge the batch leases, reserve queue-owned pending-retention capacity and abort the whole native batch if any required preparation fails. After the native queue call, move the lease into pending state and associate it with the next successful same-queue fence point. Retire only after fence completion.

CPU scheduler callback completion is not GPU completion. A queue operation may have been enqueued even if a subsequent signal fails; quarantine the lease/resources until device removal/teardown proves safe. Keep a distinct retirement domain per queue, aggregate all command-list leases in a batch, and do not release un-signalled work by timeout or inferred idleness.

Current ownership split: Engineer 1 owns descriptor validation, root-table resolution, slot snapshots and move-only lease preparation. Engineer 2 owns queue serialization, pre-submit invocation, queue retention, fence association, completion retirement and failed-signal/device-removal quarantine. The current queue wrapper does not yet perform any of these lease actions.


## Fresh integration-based checkpoint — 2026-12-19

- Branch: `feat/async-submit-stage1-integration-20261219`, created directly from integration head `cca8c81ebcbc89c31fb208a6bd1113273241bbbd`.
- The scheduler header/source and deterministic host tests are carried forward from Engineer 2's prior PR #4 branch without merging, rebasing, resetting or force-updating that branch. The existing PR #4 remains an untouched historical review branch.
- This branch intentionally carries only the isolated scheduler primitive and its host tests at this stage; it does not yet change `ConsoleDevice.cpp`, list/allocator wrappers, queue/fence wrappers or Engineer 1's descriptor implementation.
- The scheduler runs one FIFO submitter per instance while preparation can run concurrently. Callers must use one instance for every operation that shares one native D3D12 queue; Execute, Wait, Signal and queue-local Present operations must all use that same ordered lane. Different queues require explicit D3D12 fence dependencies.
- `Wait()` reports CPU-side callback disposition only. It never reports GPU completion. A later D3D12 adapter must retain allocators, command lists, uploads and descriptor leases in a separate queue/fence retirement owner. If submission may have been enqueued and a fence signal fails, the adapter must quarantine those resources and must not throw into the scheduler's pre-enqueue cancellation path.
- Stage 2 (thin per-list recording/replay), Stage 3 (ordered native queue operations and fences), and Stage 4 (Engineer 1 pre-submit lease injection) remain separate implementation gates. No descriptor hook is invoked by this primitive yet.
- Exact-head CI has not run on this fresh branch. Keep the PR draft until Windows MSVC/Core Check, Clang-CL, unit tests, clang-format/tidy and compatibility-doc gates pass on one exact head.


## Scheduler Stage 1 implementation checkpoint — 2026-12-20

The active implementation is [SixEra PR #7](https://github.com/HelaFaye/SixEra/pull/7), branch `feat/async-submit-stage1-integration-20261219`, current code head before this documentation update `4df677ffddcb3c90c344288806a4e2877f2ff6aa`.

The isolated scheduler now has bounded outstanding-batch and retained-byte admission, a fixed set of preallocated optional ready slots, concurrent preparation workers, one monotonic FIFO submitter, a pre-submit callback seam, and explicit failure/cancellation dispositions. Ready slots are preallocated to the configured batch limit so publishing a prepared item does not grow the ready container. Work remains bounded by the same outstanding-count/byte accounting.

The prepared-work cancellation regression is deterministic: the test fills the configured outstanding-batch limit, begins `CancelPending`, and uses a third enqueue's rejection as evidence that the cancelling state has been published before releasing the blocked preparation. This tests the documented contract that a submission already claimed by the submitter may finish, while unclaimed accepted work is cancelled.

The submitter wait path records a condition-variable wait exception, transitions the scheduler to failure, requests stop, releases pending accounting and cancels unsubmitted prepared work. `Fail` now takes a const reference because it does not mutate the failed batch. The default PImpl constructor intentionally retains the ability to propagate allocation failure; commit `4df677f` applies a one-line C++ Core Check suppression with an adjacent explanation rather than marking an allocating constructor `noexcept` and converting `std::bad_alloc` into termination.

### Exact-head verification

- Run [#50563789599](https://github.com/HelaFaye/SixEra/actions/runs/50563789599), head `5cefefd5f96e8d015e6510c411bca54680ab9b99): clang-format, clang-tidy and compatibility docs passed; Clang-CL build and all tests passed. MSVC + Core Check failed only on C26455 for the allocating default PImpl constructor.
- Commit `4df677ffddcb3c90c344288806a4e2877f2ff6aa` adds the narrow, documented C26455 suppression. No exact-head Actions run for this commit is visible yet; its verification remains pending.
- Keep PR #7 draft until MSVC + Core Check build/tests and every other gate pass together on one exact head.

This remains Stage 1 only. It is not wired into `ConsoleDevice.cpp`, does not record/replay native command lists, does not sequence D3D12 Execute/Wait/Signal/Present calls, and does not own queue/fence resource retirement or descriptor-lease lifetime. CPU callback completion is not GPU completion. No runtime, GTA VI compatibility, hardware or performance claim is implied.
