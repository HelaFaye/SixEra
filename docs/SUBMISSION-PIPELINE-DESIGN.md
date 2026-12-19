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

- PR #4 remains open and draft at branch head `59901dd591ee67c6009f136a1ee61d6de5be4fce`, targeting `integration/victory-full-port-20261219`; its recorded base SHA remains `1a6170b34add5c65ccaa0e028c467a1f6682b8e7`.
- Exact-head checks on the previous docs tip `c0076cea5f30b2b40c56a7ae23d4fa4b7eab5d6b` showed zero check runs and zero commit statuses. This docs-only refresh does not validate scheduler C++.
- Last scheduler workflow with implementation results remains [#50545144978](https://github.com/HelaFaye/SixEra/actions/runs/50545144978) on older `da88a76...`, not compiler-fix `e5d39a6`. MSVC + Core Check, Clang-CL and clang-format failed; compatibility docs passed; tests and clang-tidy were skipped. It reported 114 clang-format 22.1.8 diagnostics.
- Compiler-fix `e5d39a69463e37a0e0e272227d1af729153fea5e` has no exact-head Windows workflow run. No subsequent formatter/build/test pass establishes the scheduler code as clean.
- `.github/workflows/ci.yml` exists on integration but not default `main`, whose workflow directory contains only `sixera-bootstrap.yml`. The connected GitHub API has no workflow-dispatch action; no change was made to `main`.
- Integration tip is `bc02f766a394d08a279e47da3c08aac66004ee44`. PR #4 is diverged 35 commits ahead / 9 behind with merge base `1a6170b34add5c65ccaa0e028c467a1f6682b8e7`; GitHub reports `mergeable_state=dirty`. Nine base-only commits update docs/policy/handoffs and overlap this branch, but contain no scheduler C++ or test paths.
- No merge, rebase, reset, force update or overwrite was performed. Preserve both branches and reconcile overlapping docs deliberately.
- The scheduler remains an isolated bounded-preparation/FIFO-submit primitive. Per-list record/replay, descriptor lease attachment, D3D12 queue/fence adaptation and fence-safe retirement are not implemented.


## Integration-base drift — 2026-12-19

- Integration tip: `bc02f766a394d08a279e47da3c08aac66004ee44`; scheduler branch at this docs refresh: `59901dd591ee67c6009f136a1ee61d6de5be4fce`.
- PR #4 is 35 commits ahead / 9 behind the current integration branch; merge base remains `1a6170b34add5c65ccaa0e028c467a1f6682b8e7`.
- Nine integration-only commits update docs, policy and engineering handoffs. Changed paths include `AGENTS.md`, `docs/ENGINE-INTEGRATION.md`, `docs/PORTING-DECISIONS.md`, `docs/SIXERA-PORTING-PLAN.md`, `docs/SIXERA-PORTING-PROGRESS.md`, `docs/VICTORY-FEATURE-PARITY.md`, and both engineer handoffs. No scheduler C++ or tests appear in the base-only diff.
- GitHub reports PR #4 `mergeable_state=dirty`. No merge, rebase, reset, force update or overwrite was performed. Synchronize only after a deliberate three-way reconciliation of shared documentation.
- PR #4 remains draft and has no exact-head CI.


## Engineer 1 descriptor implementation — current interface and exact-head CI

Engineer 1's draft [PR #5](https://github.com/HelaFaye/SixEra/pull/5) is at `1e46970bef73e1aa91f0ffb9f9de7c73bff79387` on `feat/descriptor-mirror-runtime-20261219`, based on PR #3 head `3495633fc40acd235141db044571499626d8696d`. It remains open/draft and clean against its own base.

### Current implementation coverage

- Descriptor heap creation tracks heap state/CPU-handle ranges and retains native heap/title-allocation lifetime.
- Selected RTV, SRV, UAV, DSV, sampler and address-based SRV writes execute the native D3D12 operation inside tracker write transactions and publish retained resource references/generations. The typed path uses `DescriptorNativeWrite` and `DescriptorWriteContext`; `WriteWithContext` invokes the native operation while holding the tracker exclusive lock.
- `CopyDescriptorsSimple` uses `CopyFromWith`; general multi-range `DeviceCopyDescriptors` expands ranges into per-slot mappings and uses `CopyBatchWith` for fully tracked copies. It validates matching heap type, non-shader-visible source, increment/alignment/bounds, rejects overlap, duplicate destinations and partial tracking, locks participating heaps in stable order, and publishes metadata transactionally.
- Malformed handles inside tracked heaps fail closed; partially tracked copies are rejected; heap close is synchronized with tracker access; `ViewTargets` metadata propagates only for RTV/DSV copies.
- New root-signature metadata parsing handles descriptor table parameters and ranges for D3D12 root-signature versions 1.0, 1.1 and 1.2. It retains range type, descriptor count, base shader register, register space, table offset and v1.1+ range flags. The `RootSignatureLayout` is stored with the root-signature stand-in and selected for graphics/compute root-signature bindings.
- Command-list binding state now records graphics/compute root-table GPU addresses, the bound shader-visible CBV/SRV/UAV heap and sampler heap, and removes descriptor-table root arguments when `SetDescriptorHeaps` rebinds heaps. This is root-layout and binding-state capture only: no descriptor-table GPU-handle-to-slot resolver or lease acquisition is yet implemented.
- `AppendDescriptorRange` is deliberately not `noexcept` because it appends to a vector and can allocate; `b4f86a2` removed the prior termination hazard. Commit `1e46970` removes the now-obsolete tracked-write overload after the context-based helper superseded it.

### Current exact-head CI

- Exact-head run [#50551797692](https://github.com/HelaFaye/SixEra/actions/runs/50551797692) targets `1e46970...` and is in progress. Compatibility docs passed; clang-format failed at two lines in `ConsoleDevice.cpp` (1056 and 1431); clang-tidy was skipped; MSVC + Core Check and Clang-CL are still building. No exact-head test result is available yet.
- Run [#50551487885](https://github.com/HelaFaye/SixEra/actions/runs/50551487885) on prior head `b4f86a2...` passed compatibility docs, failed clang-format at 18 locations in `ConsoleDevice.cpp`, and failed Clang-CL because the obsolete `TrackDescriptorWrite` overload was unused (`-Werror,-Wunused-function`). MSVC was still building when the branch advanced. The overload was removed in `1e46970`.
- Run [#50551378570](https://github.com/HelaFaye/SixEra/actions/runs/50551378570) on `793aecb...` was cancelled as the branch advanced; it had formatter failure and both compiler builds were still running.
- Earlier errors on `de7ed94` (undeclared D3D12 heap flag in tracker, invalid `std::span::at()`, const resource vector passed to mutable `Publish`) were addressed by `fb1394a` and iterator publication in `7f43b5d`. Comparator warnings were targeted by `0e52ca5`; typed callback helper code came in `2b7158a`/`ea15348`.
- Keep PR #5 draft until MSVC + Core Check, Clang-CL, tests, clang-format, clang-tidy and compatibility docs all pass on one exact SHA.

### Review hardening and coverage gaps

- `WriteWithContext` currently publishes metadata if `nativeWrite == nullptr`; `ExecuteDescriptorWrite` also no-ops when its context/device is null. Tracked internal call sites pass the executor, but a missing callback/context must not be reported as a successful native descriptor write. Reject null callbacks or propagate explicit callback success/failure; add callback-before-publication and fail-closed tests.
- `ParseRootSignatureLayout` deserializes the original title blob. `CreateRootSignature` has a fallback that strips console-only root-signature flags before native creation; verify the original blob still deserializes with those private flags, or parse an equivalent sanitized descriptor while preserving range information.
- The root-signature parser and binding-state additions in `793aecb` have no accompanying new tests in that commit. Add synthetic tests for 1.0/1.1/1.2 range parsing, explicit/APPEND offsets, unbounded ranges, sampler vs CBV/SRV/UAV types, flags, malformed arrays, signature changes and heap-rebind invalidation.

### Remaining runtime gates

- Current `ConsoleDevice.cpp` contains no `DescriptorHeapTracker::Acquire` call. `DescriptorSubmissionLease` is still not attached to command-list submission.
- No `DeviceCreateConstantBufferView` shim was found; CBV write coverage remains an audit item.
- GPU descriptor-table handles are recorded as root arguments, but there is no GPU-handle-to-CPU-slot resolver or expansion of table ranges into exact tracked slot sets. Root-signature range flags are stored but not yet used to govern snapshot/lifetime policy.
- Actual descriptor mirror population/versioning, direct title-memory descriptor write-watch, pre-submit lease acquisition and queue/fence lease retirement/quarantine remain unimplemented.
- Extend `CopyBatchWith` tests for invalid bounds/type/source visibility, no partial publication after later invalid mappings, and concurrent opposing multi-heap copies/lock ordering.
- This is partial heap/write/copy plus root-layout/binding-state tracking, not complete descriptor mirroring or GPU-safe submission.

### Scheduler / descriptor adapter contract

1. Instantiate one scheduler per native D3D12 queue; FIFO ordering is per queue and cross-queue dependencies require explicit fence coordination.
2. `BeforeSubmit` executes in sequence immediately before `Submit`; it must resolve the complete descriptor slot set and acquire/merge move-only leases.
3. Keep move-only lease state in a copyable shared holder because scheduler callbacks use `std::function<void()>`.
4. `Submit` transfers resource/heap ownership to a per-queue fence-retirement manager before returning. Scheduler `Wait` reports CPU callback completion, not GPU completion.
5. Scheduler admission bytes release on CPU callback return; a separate GPU in-flight count/byte budget remains held until all relevant queue fences complete.
6. Scheduler `Cancel` runs after pre-submit failure and if `Submit` throws. `Submit` may throw only if no queue operation was enqueued; after uncertain enqueue plus failed fence signal, quarantine lease/resources until device removal/teardown proves safe.
7. Agree on lease holder, slot resolver, queue/fence retirement owner, multi-queue lifetime, quarantine and shutdown semantics before shared runtime edits.

## Descriptor lease and queue-retirement design gate

The scheduler's `BeforeSubmit` callback is the ordered pre-submit seam. Its descriptor lease must be acquired from the exact slot references resolved for each batch, merged across every participating heap, and held through the D3D12 queue completion points. `Submit` must atomically hand the lease to a fence-retirement owner before returning. The current scheduler releases its own byte budget after the CPU callback returns; impose a separate fence-pending count/byte budget to prevent unbounded GPU in-flight ownership. Since scheduler failure handling invokes `Cancel` if `Submit` throws, `Submit` may throw only before any queue enqueue is possible. If the queue may own the work but signalling fails, quarantine the lease and surface device failure separately; never cancel/release it as unsubmitted. The tracker currently exposes explicit-slot `Acquire` only, so root table decoding/range semantics and slot-set derivation must be implemented before this seam can provide complete descriptor coverage.
