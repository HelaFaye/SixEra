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

- PR #4 remains open and draft on `cffdb975e57427c15536cae1a7668ba3c32e0066`, targeting `integration/victory-full-port-20261219`. GitHub's recorded base SHA is still `1a6170b34add5c65ccaa0e028c467a1f6682b8e7`.
- Exact-head checks on the pre-refresh tip `9ef2f0d09391d64e3c7cfc4d14b8794ff48ba006` showed zero check runs, zero commit statuses and no `pull_request` workflow runs. The following docs-only commits do not validate scheduler C++.
- The last scheduler workflow with actual implementation results remains [#50545144978](https://github.com/HelaFaye/SixEra/actions/runs/50545144978) on older head `da88a76febbb8ea1abee1a3c04fb2a804dcdf68c`, not compiler-fix `e5d39a6`. MSVC + Core Check, Clang-CL and clang-format failed; compatibility docs passed; tests and clang-tidy were skipped. It reported 114 clang-format 22.1.8 diagnostics across `SubmissionScheduler.cpp`, `SubmissionScheduler.h` and `SubmissionSchedulerTests.cpp`.
- Compiler-fix `e5d39a69463e37a0e0e272227d1af729153fea5e` still has no exact-head CI run. No later formatter/build/test pass establishes the scheduler code as clean.
- The workflow `.github/workflows/ci.yml` exists on integration but not default `main`, whose workflow directory contains only `sixera-bootstrap.yml`. The available GitHub integration has no workflow-dispatch action. No changes were made to `main`.
- Current integration tip is `bc02f766a394d08a279e47da3c08aac66004ee44`. Compared with the PR branch's recorded merge base `1a6170b34add5c65ccaa0e028c467a1f6682b8e7`, PR #4 is diverged **35 commits ahead / 9 behind**; GitHub reports `mergeable_state=dirty`. The nine base-side commits are documentation/handoff/policy changes overlapping the docs in this branch.
- No merge, rebase, reset, force update, or overwrite was performed. Preserve both engineering branches and reconcile shared documentation deliberately before synchronization.
- The scheduler remains an isolated bounded-preparation/FIFO-submit primitive. It is not wired into `ConsoleDevice.cpp`; per-list record/replay, descriptor lease attachment, a D3D12 queue/fence adapter and fence-safe resource retirement are not implemented.


## Integration-base drift — 2026-12-19

- Current integration tip: `bc02f766a394d08a279e47da3c08aac66004ee44`. Scheduler branch parent for this documentation refresh: `cffdb975e57427c15536cae1a7668ba3c32e0066`.
- Compare against merge base `1a6170b34add5c65ccaa0e028c467a1f6682b8e7`: PR #4 is **35 commits ahead / 9 behind**, diverged, and GitHub reports a dirty merge state.
- The nine integration-only commits are documentation, engineering handoff, and policy updates. Changed paths include `AGENTS.md`, `docs/ENGINE-INTEGRATION.md`, `docs/PORTING-DECISIONS.md`, `docs/SIXERA-PORTING-PLAN.md`, `docs/SIXERA-PORTING-PROGRESS.md`, `docs/VICTORY-FEATURE-PARITY.md`, and the two engineer handoffs; no scheduler C++ or scheduler test source path appears in the integration-only diff.
- Shared documents overlap heavily. Do not resolve the dirty state by dropping either engineer's updates. No merge, rebase, reset, force update or overwrite was performed.
- Keep PR #4 draft and synchronize only after a deliberate three-way documentation reconciliation.


## Engineer 1 descriptor implementation — current interface and exact-head CI

Engineer 1's draft [PR #5](https://github.com/HelaFaye/SixEra/pull/5) is currently at `ea1534853e042d1406c74c7695b69ffdeffc07a4` on `feat/descriptor-mirror-runtime-20261219`, based on PR #3 head `3495633fc40acd235141db044571499626d8696d`. The PR remains draft; exact-head validation for `ea15348` is not established in this update.

### Current implementation coverage

- Descriptor heap creation tracks heap state and CPU-handle ranges, retaining native heap/title-allocation lifetime.
- Selected RTV, SRV, UAV, DSV, sampler and address-based SRV writes run their native operation inside `WriteWith` before publishing slot/resource metadata.
- `CopyDescriptorsSimple` uses `CopyFromWith`; general multi-range `DeviceCopyDescriptors` expands independently segmented source/destination ranges into per-slot mappings and uses `CopyBatchWith` for fully tracked copies. The adapter validates matching descriptor type, source visibility, alignment and bounds; it rejects overlap, duplicate destinations and partially tracked copies; the tracker locks participating heaps in stable order and publishes metadata transactionally.
- Fail-closed handling rejects malformed handles inside tracked heaps rather than forwarding them as external handles. Heap close is serialized with tracker access.
- Current coverage is native heap/write/copy tracking, not full GPU command-list descriptor lifetime.

### Exact-head CI evidence

- Run [#50549877744](https://github.com/HelaFaye/SixEra/actions/runs/50549877744) on `c2e1ad44caf905369a2b8c62f16a362b5fbfec33` completed: compatibility docs passed; Clang-CL build and tests passed; MSVC + Core Check failed with C26440 on the local `sameHeap` comparator lambda in `DescriptorHeapTracker.cpp:365`; clang-format failed with 12 diagnostics in `ConsoleDevice.cpp` around lines 2371–2394, 3616–3617 and 4368–4372; clang-tidy was skipped. MSVC tests were skipped.
- Run [#50550380123](https://github.com/HelaFaye/SixEra/actions/runs/50550380123) targeted successor `2b7158adde36ffdd2572306e4b78a1dcd1dab950`. At the last inspection MSVC failed with C26415/C26418 in the shared-heap comparator area and clang-format failed; Clang-CL was still running when the branch advanced. Do not transfer either result to the newer `ea15348` head.
- The new `ea15348` commit is a follow-up after `2b7158a`; its exact-head check result was not confirmed at the time of this update. Treat it as unvalidated until its own run is inspected.

### Remaining runtime gates

- No `DescriptorHeapTracker::Acquire` call attaches a `DescriptorSubmissionLease` to command-list submission.
- No `DeviceCreateConstantBufferView` shim was found; CBV write coverage remains a separate audit item.
- GPU descriptor handle/root-table resolution, root-signature range/volatility interpretation, command-list binding snapshots, draw/dispatch lease acquisition and queue/fence retirement remain unimplemented.
- Explicit-slot `Acquire(span<const uint32_t>)` needs a resolver that derives the complete referenced slot set from recorded command lists and root-signature semantics.
- Extend `CopyBatchWith` tests for bounds/type/source-visibility failures, no partial publication when a later slot is invalid, and opposing concurrent multi-heap copies.
- One scheduler per native D3D12 queue; cross-queue dependencies require explicit fence coordination. Scheduler `Wait` is CPU callback completion, not GPU completion. Maintain a separate GPU in-flight count/byte budget until every relevant queue fence completes. If enqueue may have happened but signal fails, quarantine resources until device-removal/teardown proves safe.

## Descriptor lease and queue-retirement design gate

The scheduler's `BeforeSubmit` callback is the ordered pre-submit seam. Its descriptor lease must be acquired from the exact slot references resolved for each batch, merged across every participating heap, and held through the D3D12 queue completion points. `Submit` must atomically hand the lease to a fence-retirement owner before returning. The current scheduler releases its own byte budget after the CPU callback returns; impose a separate fence-pending count/byte budget to prevent unbounded GPU in-flight ownership. Since scheduler failure handling invokes `Cancel` if `Submit` throws, `Submit` may throw only before any queue enqueue is possible. If the queue may own the work but signalling fails, quarantine the lease and surface device failure separately; never cancel/release it as unsubmitted. The tracker currently exposes explicit-slot `Acquire` only, so root table decoding/range semantics and slot-set derivation must be implemented before this seam can provide complete descriptor coverage.
