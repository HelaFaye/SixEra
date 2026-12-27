# Engineer 2 handoff — submission pipeline and VIctory source validation

Date: 2026-12-19  
Owner: Engineer 2 — command submission/scheduling and pinned-source validation  
Repositories: [HelaFaye/SixEra](https://github.com/HelaFaye/SixEra) and private [HelaFaye/Belobug-HUD-Audit-Handoff](https://github.com/HelaFaye/Belobug-HUD-Audit-Handoff)

## Mission

Own the next independent SixEra GPU runtime workstream: thin command-list recording, bounded parallel preparation and asynchronous D3D12 submission. In parallel, own the source-side validation needed to make the pinned VIctory reference dependable, including diagnosis of the repeated Belobug PR #9 CI failures.

This work runs in parallel with Engineer 1's descriptor heap/mirror integration. The two workstreams must share one explicit pre-submit contract, not duplicate queue or descriptor ownership.

## Exact starting state

### SixEra

- Integration branch `integration/victory-full-port-20261219`, pre-review docs head `1a6170b34add5c65ccaa0e028c467a1f6682b8e7`; exact-head run [#50536613267](https://github.com/HelaFaye/SixEra/actions/runs/50536613267) passed all four jobs. Older run [#50536443247](https://github.com/HelaFaye/SixEra/actions/runs/50536443247) was cancelled and is superseded. The docs revision containing this handoff needs its own exact-head CI.
- Descriptor primitives are staged separately: [PR #2](https://github.com/HelaFaye/SixEra/pull/2), head `554a9948f2740594c6e01b689a8be1b2d314e88f`, run [#50532841793](https://github.com/HelaFaye/SixEra/actions/runs/50532841793) green; [PR #3](https://github.com/HelaFaye/SixEra/pull/3), head `3495633fc40acd235141db044571499626d8696d`, run [#50533414407](https://github.com/HelaFaye/SixEra/actions/runs/50533414407) green.
- Start a separate scheduler branch from the integration head, not from Engineer 1's descriptor branch. Suggested name: `feat/async-command-submit-20261219`. This avoids an accidental dependency on descriptor implementation before the interface is agreed.

### Belobug / VIctory source

- Private source handoff PR [#9](https://github.com/HelaFaye/Belobug-HUD-Audit-Handoff/pull/9), branch `docs/sixera-source-handoff-20261219`, head `b0ec9b8bbae497db1fb17754c28e98fe907f3cb6`.
- Five observed CI runs fail in the same four jobs: [#50535652005](https://github.com/HelaFaye/Belobug-HUD-Audit-Handoff/actions/runs/50535652005), [#50535555013](https://github.com/HelaFaye/Belobug-HUD-Audit-Handoff/actions/runs/50535555013), [#50530906986](https://github.com/HelaFaye/Belobug-HUD-Audit-Handoff/actions/runs/50530906986), [#50533747359](https://github.com/HelaFaye/Belobug-HUD-Audit-Handoff/actions/runs/50533747359), and [#50534044666](https://github.com/HelaFaye/Belobug-HUD-Audit-Handoff/actions/runs/50534044666). The latest known failed run, #50535652005, was on the then-current source-hand-off head `b0ec9b8...`; the current source docs head is `9e90a12...` with new run [#50536484484](https://github.com/HelaFaye/Belobug-HUD-Audit-Handoff/actions/runs/50536484484) queued. Jobs: Default tests, Diagnostics tests, Clippy and aggregate `check`. Connected log downloads returned `BlobNotFound`; the root cause is unknown. Do not assume the documentation change caused it.
- The exact VIctory source pin consumed by SixEra is `8f27949d74de1da2caf8aa597fdcd328b85ea906` in the private submodule `vendor/VIctory`. Obtain explicit read access before source inspection. Do not change the submodule pin as part of this handoff.

## Authoritative reading

Read SixEra `AGENTS.md`, `docs/SIXERA-PORTING-PLAN.md`, `docs/SIXERA-PORTING-PROGRESS.md`, `docs/ENGINE-INTEGRATION.md`, `docs/VICTORY-FEATURE-PARITY.md`, `docs/PORTING-DECISIONS.md`, and `docs/ASSET-POLICY.md`.

For the source repository, read its `AGENTS.md`, `README.md`, `docs/architecture.md`, `docs/findings.md`, `docs/replay.md`, `docs/asset-policy.md`, `Cargo.toml`, `Cargo.lock`, `rust-toolchain.toml` and `.github/workflows/ci.yml`. Use the source repo's instructions as authoritative for source-side changes.

## Work package A — diagnose Belobug CI on the exact handoff/source revisions

1. With authorized access, open the GitHub Actions UI for the failed run IDs above and capture the actual first compiler/test/lint error from each job. If log retention has expired, reproduce on a clean checkout of current PR #9 head `b0ec9b8...` and separately on the pinned source commit `8f27949...`.
2. Record exact Windows runner/toolchain details: `rustc --version --verbose`, `cargo --version`, the pinned toolchain, target and failing crate/test.
3. Reproduce the workflow's gates independently:
   - `cargo fmt --check`
   - `cargo clippy --workspace --all-targets --locked -- -D warnings`
   - `cargo clippy --workspace --all-targets --all-features --locked -- -D warnings`
   - `cargo test --workspace --locked`
   - `cargo test --workspace --all-features --locked -- --test-threads=1`
4. Inspect the workflow's aggregate `check` job only after identifying the upstream failed jobs; its expected failure is a consequence of those dependencies, not an independent code diagnostic.
5. Classify each failure as source regression, environment/toolchain issue, flaky test, policy check or stale CI. Make the smallest source-side correction only with repository-maintainer approval. Add a regression test for a confirmed defect and rerun all affected gates.
6. Keep PR #9 draft until the failure cause is understood and its required checks pass. Do not mark the source handoff validated based on a docs-only diff or a successful SixEra C++ build.

## Work package B — native command recording and asynchronous submit

Inspect these pinned VIctory areas before implementation:

- `crates/victory-gpu/src/list.rs` and `list/thin.rs`
- `crates/victory-gpu/src/queue.rs` and `queue/behind.rs`
- `crates/victory-gpu/src/host/send.rs`, `host/rec.rs`, `host/place.rs`, `host/spans.rs`, `host/upq.rs`, `host/card_steps.rs`, and `cores.rs`

Compare them with SixEra's existing native command list/queue, `src/Kernel/Async.*`, `src/Kernel/TaskQueue.*`, device/fence wrappers and current shutdown/error handling before deciding what is missing. Keep one native C++ runtime; do not run the Rust implementation as a second runtime.

Implement in these reviewable stages:

1. Record list calls into bounded native command batches rather than doing expensive translation/preparation on title threads.
2. Add bounded worker preparation/translation with explicit backpressure, cancellation, error propagation and clean shutdown. Avoid unbounded task creation or silent task loss.
3. Add a coordinator that preserves title submission order while allowing only independent preparation work to run in parallel.
4. Submit prepared command lists to the correct D3D12 queue, signal/wait fences consistently, and handle queue/device removal errors without losing ownership of in-flight resources.
5. Add join-parts/parallel preparation only where data dependencies prove that operations are independent.
6. Keep descriptor synchronization as an injected pre-submit hook owned by Engineer 1. Engineer 2 owns the scheduling boundary and invocation ordering, not descriptor record/heap implementation. Agree on the hook signature and lifetime rules with Engineer 1 before editing shared integration points.

Suggested native branch: `feat/async-command-submit-20261219`, based on the current integration head. Do not branch from or depend on Engineer 1's descriptor branch.

## Required tests

- command-list recording is bounded and does not silently drop or reorder work;
- worker completion and join semantics under empty, full, cancelled and failed batches;
- stable title submission order across parallel preparation;
- D3D12 queue/fence order and cross-queue dependency handling;
- descriptor lease preparation is invoked once for the complete matching submission batch before queue execution; failed preparation prevents submission;
- queue fence markers are ordered after the submitted batch; leases remain retained until every relevant fence completes;
- failed queue signaling after possible execution quarantines the lease until device-removal/teardown handling proves it safe to release;
- failure/device-removal and shutdown paths release only resources no longer referenced by in-flight GPU work;
- deterministic host tests run without a real game, game assets or private title data.

A synthetic queue/fence model is acceptable for CI only where it accurately captures the tested ordering contract. Use Windows D3D12 integration tests for platform-specific behaviour when the repository's test environment supports it.

## Licence and provenance constraints

- Every VIctory-derived C++ port must record source commit, exact source files, source licence, retained copyright notices, native destination files, semantic changes and regression tests.
- Preserve GPL-3.0-or-later notices and credits. Do not flatten source history or imply original authorship of upstream code.
- `crates/victory-formats/src/bcpack-tables.bin` is expressly outside the Belobug repository licence. Do not copy, redistribute or link it into SixEra without separately verified permission or a lawful replacement.
- No user game executable, asset, shader dump, memory dump, screenshot, proprietary binary, private SDK content, firmware, key or certificate in Git or CI.
- FSR runtime DLLs remain external unless their redistribution rights are verified.

## Coordination and ownership boundary

- Engineer 1 owns `DescriptorDirtySet`/record composition, descriptor heap/mirror lifetime, write/copy detection, generation updates and descriptor-specific tests.
- Engineer 2 owns list recording, bounded worker scheduling, submission order, D3D12 queue/fence integration and source CI/provenance triage.
- Engineer 1 owns descriptor validation, root-table/generation resolution, resource retention and an opaque move-only submission lease. Engineer 2 owns the scheduler insertion point, target queue, `ExecuteCommandLists`, per-queue fence signal and association of the lease with completion points.
- Before common-file edits, agree on a single API and error contract: prepare/validate the full batch before execution; if preparation fails, do not submit; after `ExecuteCommandLists`, signal a monotonically increasing fence on that same queue and attach the lease to `(queue identity, fence, value)`; retire only after all relevant queue fence points complete.
- If execution may have reached a queue but the fence signal fails or device removal occurs, hand the lease to Engineer 1's quarantine/error path. Do not release it on the assumption that the GPU did not accept the batch.
- For shared descriptor/resource versions accessed by more than one queue, ensure every relevant queue completion is represented or use a documented aggregate fence. Do not assume a single queue's completion retires cross-queue use.
- Do not edit Engineer 1's descriptor implementation files or amend PR #2/#3. Keep scheduler code in a separate branch/PR and avoid overlapping changes in `ConsoleDevice` or queue wrappers; coordinate any unavoidable shared-file adapter.
- Neither workstream authorizes an OpenEra backport. OpenEra's original `CONTRIBUTING.md` remains unchanged and authoritative.

## Deliverables

- A source CI failure report in the Belobug handoff/progress record, containing exact failed job/step/error evidence and any minimal fix PR.
- A focused SixEra command-recording/submission PR, with exact source mapping, tests, and exact-head C++ CI.
- Updated parity matrix/progress with per-feature disposition and evidence. No performance claim until repeatable like-for-like benchmarks exist.

## Descriptor integration status — c2e1ad44caf905369a2b8c62f16a362b5fbfec33

Engineer 1's descriptor successor is draft [PR #5](https://github.com/HelaFaye/SixEra/pull/5), current head [`c2e1ad44caf905369a2b8c62f16a362b5fbfec33`](https://github.com/HelaFaye/SixEra/commit/c2e1ad44caf905369a2b8c62f16a362b5fbfec33), based on PR #3. It now has a native heap tracker connected to mapped API writes and CPU simple/segmented copies, with transactional publication and synthetic tests. Exact-head [workflow #50549877744](https://github.com/HelaFaye/SixEra/actions/runs/50549877744) is in progress; Compatibility docs passed, while both compiler/test jobs and clang-format/clang-tidy remain pending.

The root-signature/table binding capture and a descriptor-side `PrepareSubmission` API have not yet been completed. Engineer 1 owns resolving table layouts/generations and returning the move-only lease. Engineer 2 remains owner of the actual scheduler insertion point, selected queue, `ExecuteCommandLists`, queue-ordered fence signal and retention until all relevant queue completions. Do not modify shared queue/command-list integration files until the concrete lease API and error/quarantine path are agreed in writing.

## Descriptor lease handoff — d9886bf293185f0857719cf09bbd8e827bc1833b

Engineer 1's current draft [PR #5](https://github.com/HelaFaye/SixEra/pull/5) is at [`d9886bf293185f0857719cf09bbd8e827bc1833b`](https://github.com/HelaFaye/SixEra/commit/d9886bf293185f0857719cf09bbd8e827bc1833b). Exact-head [workflow #50554433387](https://github.com/HelaFaye/SixEra/actions/runs/50554433387) is in progress: Compatibility docs passed; MSVC/Core Check, Clang-CL and format/tidy remain pending.

The descriptor-side API now exists:
- `ListBindings::PrepareDescriptorLease() const noexcept` returns `std::optional<DescriptorSubmissionLease>`. It validates every parsed graphics/compute descriptor-table parameter against the tracked table mapping and prepares its snapshot lease.
- `DescriptorHeapTracker::AcquireRanges(std::span<const DescriptorHeapRange>)` captures multiple table ranges under shared locks acquired in stable heap-owner order. It rejects null/empty/out-of-range/invalid ranges and returns snapshots with heap and resource lifetime references.
- `DescriptorSubmissionLease` is move-only and supports `Merge(DescriptorSubmissionLease&&)` for combining per-list leases. No heap locks remain held after preparation returns.

The exact insertion points in current `src/Graphics/ConsoleDevice.cpp` are:
- `QueueExecuteCommandLists(StandIn*, UINT, void* const*)` around lines 6058–6096. It currently builds the unwrapped list vector, calls `queue->ExecuteCommandLists`, then applies each stand-in list's queued `CpuWrites`.
- `QueueExecuteCommandListsConsole(...)` around lines 6100–6105 delegates to `QueueExecuteCommandLists`; integrate only once in the common wrapper, not twice.
- `QueueSignal(const StandIn*, void* fence, UINT64 value)` around line 6108 calls `queue->Signal` and updates the stand-in fence's `LastSignaled`/event state. It currently retains no descriptor leases.

Required scheduler sequence:
1. Before calling the native `ExecuteCommandLists`, prepare every tracked stand-in list's lease and merge the batch leases. If any required descriptor table cannot be prepared, log the reason and skip the entire native batch. Do not run the post-submit `CpuWrites` loop for a batch that was skipped.
2. Allocate/reserve the queue's pending-retention storage before native execution. Once the native queue call has occurred, move the batch lease into queue-owned pending state without a further allocation that could destroy the only lifetime reference.
3. Serialize the wrapper's execute and subsequent signal bookkeeping per queue so pending leases are associated with the correct queue-order boundary. After a successful `QueueSignal` on that same queue, attach all pending leases to the signaled fence/value.
4. Retire a lease only after that fence reports completion (or an explicit aggregate completion point proves all relevant queues are done). Keep leases with no following signal pending; do not time out or infer idleness.
5. If a signal fails or device removal occurs after execution may have reached the queue, quarantine the pending leases/resources. A later teardown path may release them only after it proves outstanding GPU work can no longer reference them.
6. Keep one independent retirement domain per queue. If a batch spans several command lists, merge all prepared leases before execution; do not release a lease when only one of those lists or one unrelated queue has completed.

`ExecuteCommandLists` returns `void`; there is no HRESULT to treat as completion. Preflight must happen before that call. The current CPU-write mirror loop is after execution and must be skipped with any rejected batch. Engineer 1 owns descriptor validation/snapshots; Engineer 2 owns queue serialization, retention, fence association, retirement, and failure quarantine.

Do not claim this is implemented until the queue wrapper actually retains the lease and exact-head CI/tests cover normal completion, failed signal, multi-list batches, multiple queues and teardown.

## Descriptor lease API update — 69422f52eb9078619127de2faae47d5d862608e2

Engineer 1's draft [PR #5](https://github.com/HelaFaye/SixEra/pull/5) is at [69422f52eb9078619127de2faae47d5d862608e2](https://github.com/HelaFaye/SixEra/commit/69422f52eb9078619127de2faae47d5d862608e2). It now includes the descriptor-side PrepareDescriptorLease and AcquireRanges APIs. Exact-head [workflow #50555242433](https://github.com/HelaFaye/SixEra/actions/runs/50555242433) is in progress; Compatibility docs passed while both compiler/test jobs and format/tidy are running.

The API returns one move-only lease per list. It validates resolved graphics/compute descriptor tables, rejects unparsed root signatures and direct heap-indexing flags, and captures all referenced slots in a coherent snapshot. The multi-heap acquire uses the same shared_ptr::owner_before ordering as the copy-batch path; no heap locks remain held when preparation returns.

Your owned source boundary remains unchanged:
- QueueExecuteCommandLists around src/Graphics/ConsoleDevice.cpp:6058–6096.
- QueueExecuteCommandListsConsole around 6100–6105 delegates to the common wrapper; do not integrate twice.
- QueueSignal around 6108 issues the same-queue fence signal and updates the stand-in fence state.

Required sequence remains preflight all list leases and merge them before native execution; reserve queue retention before executing; skip the native batch and post-submit CPU-write loop if preparation fails; after execute retain the lease pending; attach pending leases to the next successful same-queue fence value; retire only after completion; quarantine after failed signal/device removal. Serialize execute/signal bookkeeping per queue and retain independently for every queue. ExecuteCommandLists returns void, so it is not a completion signal.

Directly indexed heap signatures are rejected on the descriptor side until a safe retention policy is available. Engineer 2 must not assume direct heap indexing is covered by the current lease.

## Descriptor lease contract update — d0aa3d21cfc7ff0738981e93f038d201e3383d20

Engineer 1's draft [PR #5](https://github.com/HelaFaye/SixEra/pull/5), head [`d0aa3d21cfc7ff0738981e93f038d201e3383d20`](https://github.com/HelaFaye/SixEra/commit/d0aa3d21cfc7ff0738981e93f038d201e3383d20), now returns a move-only list lease from `ListBindings::PrepareDescriptorLease()`. It preserves root-signature flags; rejects direct heap indexing and unparsed signatures; captures static descriptor generations at root-table set time; snapshots volatile descriptor ranges at pre-submit; and pins all leased slots against mutation until retirement. Exact-head [workflow #50558047728](https://github.com/HelaFaye/SixEra/actions/runs/50558047728) is running: Compatibility docs passed; compiler/test and format/tidy jobs are pending.

Engineer 2's integration boundary remains:
- Inspect each submitted list and prepare its descriptor lease before native execution.
- Merge all prepared list leases into one batch lease before `ExecuteCommandLists`; if any preparation/merge fails, skip native execution and the post-execute CPU-write mirror loop.
- Reserve queue-retention capacity before execution, then retain the batch lease for the submitting queue.
- Bind the lease to a successful same-queue completion marker; do not infer completion from `ExecuteCommandLists` (it returns `void`).
- Retire only after that queue's completion value is observed. Track every queue that may reference the version; all relevant completion points must pass.
- If native execution may have happened but the signal fails, or device removal makes completion uncertain, quarantine the lease until teardown proves it safe to release.

The common wrapper is `QueueExecuteCommandLists`; `QueueExecuteCommandListsConsole` delegates to it and must not duplicate the work. No queue/fence integration has been committed. Engineer 1 still owns `DATA_*` resource-data semantics, opaque mirror population/versioning and title-memory write observation.


## Current Engineer 2 implementation checkpoint — Stage 1 on PR #7 (2026-12-19)

The current review branch is [PR #7](https://github.com/HelaFaye/SixEra/pull/7), `feat/async-submit-stage1-integration-20261219`. It was created from integration head `cca8c81ebcbc89c31fb208a6bd1113273241bbbd`; integration has since advanced one docs-only commit to `1c4bb5c9bc3d035dd047fadbdfee55e3caa66f72`, and GitHub reports the PR mergeable. The older PR #4 branch is intentionally preserved unchanged because it diverged and became dirty; no history rewrite or force operation was used.

The new branch carries only the isolated Stage 1 scheduler primitive, its synthetic tests, CMake registration and the design document. It does not change `ConsoleDevice.cpp`, command-list/allocator wrappers, queue/fence wrappers or Engineer 1 descriptor files. It is an integration-based continuation of the existing scheduler work, not a duplicate full implementation.

The primitive's per-instance contract is one ordered submit lane with bounded preparation workers and bounded outstanding-batch/byte accounting. Use one instance for every operation on a given native D3D12 queue: Execute, Wait, Signal and queue-local Present must share admission sequence. Cross-queue dependencies remain explicit D3D12 fence dependencies. The `BeforeSubmit` callback is an injected pre-submit seam, not yet connected to `ListBindings::PrepareDescriptorLease()`.

The tests cover FIFO submission after out-of-order preparation, count and byte backpressure, active/queued/prepared cancellation, preparation and pre-submit failures, empty Drain, idempotent shutdown and Drain of accepted work. Exact-head Windows CI for PR #7 is pending.

Important limits: `Wait()` reports CPU-side callback disposition only. It does not imply GPU completion. No title command recorder, D3D12 adapter, queue/fence marker association, resource retirement, or device-removal quarantine is implemented here. Once the adapter can have enqueued a batch, uncertain fence-signal failure must quarantine its leases/resources and must not route them through a cancellation callback that releases references.

### Alternate VIctory source CI status

Public-runner source validation is staged in SixEra PR #6. The workflow has started on Windows and resolved the pinned gitlink. Latest run [#50558014440](https://github.com/HelaFaye/SixEra/actions/runs/50558014440) failed at the credential preflight; private source checkout, pinned Rust toolchain and all five source gates were skipped. Configure SixEra Actions secret `VICTORY_SOURCE_READ_TOKEN` as a fine-grained token restricted to `HelaFaye/Belobug-HUD-Audit-Handoff` with Contents: Read, then rerun the failed job. Do not post the token into chat or commit it. Belobug PR #9 remains draft; no Rust source defect has yet been established.


## Engineer 2 current verification checkpoint — 2026-12-20

Active scheduler review is [SixEra PR #7](https://github.com/HelaFaye/SixEra/pull/7), head `b163450e45eed4c510dcb761994185adc3a992de`, based on current integration tip `1c4bb5c9bc3d035dd047fadbdfee55e3caa66f72`; GitHub reports the PR mergeable. The earlier PR #4 branch remains open/draft and untouched.

The exact Windows clang-format 22.1 output was applied by commit `db29ac667f43b0c7b0281f84b9824632fe03495e` to only the scheduler header/source/tests. The temporary write-enabled formatter helper was then removed and the standard `.github/workflows/ci.yml` restored from integration.

Exact-head run [#50558964771](https://github.com/HelaFaye/SixEra/actions/runs/50558964771) currently reports Compatibility docs passed and clang-format passed. clang-tidy, MSVC + Core Check build, and Clang-CL build remain in progress; their test steps have not started yet. Keep PR #7 draft until all checks pass on one exact head.

No title command recorder/replay, native queue adapter, queue/fence lifetime retirement, descriptor pre-submit hookup or device-removal quarantine exists in this Stage 1 PR.


## Latest Engineer 2 handoff — 2026-12-20

This section supersedes the earlier pending-CI and credential-blocked checkpoints above.

### Active scheduler branch

Review remains on [SixEra PR #7](https://github.com/HelaFaye/SixEra/pull/7), branch `feat/async-submit-stage1-integration-20261219`. The current code head before this documentation update is `4df677ffddcb3c90c344288806a4e2877f2ff6aa`; PR remains draft.

Recent work:
- Fixed the prepared-behind-an-earlier-sequence cancellation test's race by using full admission capacity and a third enqueue as a state-transition barrier.
- Replaced the ready list with preallocated optional slots bounded by `MaxOutstandingBatches`; cancellation/failure paths release accounting and invoke cancellation callbacks outside the scheduler lock.
- Resolved prior clang-tidy findings and applied exact Windows clang-format output. Submitter-side condition-variable wait exceptions now enter a failure/cancellation path.
- Corrected the MSVC Core Check findings for range bounds, reference constness, and non-throwing callbacks. Commit `4df677f` adds a narrow documented C26455 suppression on the default constructor: its PImpl allocation is allowed to propagate `std::bad_alloc`; do not mark that constructor `noexcept`.

Verification on the immediately preceding code head `5cefefd5f96e8d015e6510c411bca54680ab9b99` is recorded in run [#50563789599](https://github.com/HelaFaye/SixEra/actions/runs/50563789599):
- clang-format: pass
- clang-tidy: pass
- compatibility docs: pass
- Clang-CL configure/build/tests: pass
- MSVC + Core Check: failed only on C26455 described above

The C26455 suppression on `4df677f` has not yet been verified on its exact head. Keep PR #7 draft until all jobs, including MSVC build and tests, pass on one exact head.

### Pinned VIctory source result

SixEra PR #6's alternate Windows source-validation run [#50562587524](https://github.com/HelaFaye/SixEra/actions/runs/50562587524) successfully checked out the pinned VIctory commit `8f27949d74de1da2caf8aa597fdcd328b85ea906`. Both Clippy variants and both test suites passed. The only failed source gate was `cargo fmt --check`, which reported workspace-wide formatting differences. No source formatting edits or submodule update were made. The private-source token works for read-only checkout; never place its value in chat, logs or repository files.

### Stage boundary remains unchanged

Stage 1 does not implement command-list recording/replay, queue Execute/Wait/Signal/Present adapters, queue/fence resource retirement, descriptor lease preparation/injection, GPU completion tracking, or device-removal quarantine. `Wait()` remains CPU-side callback disposition, not GPU completion. All later integration must preserve queue order, retain allocator/list/upload/descriptor resources until same-queue fence completion, and quarantine uncertain submissions after signal/device failure.

## Direct title descriptor write-watch update — 32bf77c5fd64b5e2f551f525527d33463c9f06dd

Current source: draft [SixEra PR #5](https://github.com/HelaFaye/SixEra/pull/5), head [`32bf77c5fd64b5e2f551f525527d33463c9f06dd`](https://github.com/HelaFaye/SixEra/commit/32bf77c5fd64b5e2f551f525527d33463c9f06dd), stacked on PR #3. Native heap tracking covers mapped API descriptor writes/copies, root-signature 1.0/1.1/1.2 parsing, graphics/compute table binding, static/volatile descriptor generations and move-only multi-heap leases.

Translated title descriptor allocations are probed for Windows write-watch when registered. `ListBindings::PrepareDescriptorLease()` polls/resets the tracked allocation before taking a lease; `XMemGetWriteWatch` and `XMemResetWriteWatch` also report dirty pages. Dirty OS pages invalidate intersecting descriptor slots; if any slot is pinned by a lease, invalidation poisons the heap. Unwatchable translated allocations fail closed.

Limitations: write-watch detects and invalidates but does not decode/populate opaque desktop descriptor bytes; OS page granularity may invalidate adjacent slots; it cannot prevent a raw CPU write racing after poll. Root-signature `DATA_*` resource-data promises remain open. The queue execute/signal wrappers have not yet been connected to call/retain the prepared leases. Exact-head [workflow #50563798306](https://github.com/HelaFaye/SixEra/actions/runs/50563798306) is queued; no green CI or live title/GPU validation is claimed.

### E2 next steps — queue and fence integration

- Inspect each submitted command-list stand-in and call `ListBindings::PrepareDescriptorLease()` before native execution. That method now also polls write-watch for the bound translated descriptor heaps.
- Merge prepared per-list leases into one batch lease before `ExecuteCommandLists`. If prepare or merge fails, do not execute native lists and do not run the post-execute CPU-write mirror loop.
- Reserve per-queue retention capacity before native execution. `ExecuteCommandLists` returns void and does not establish completion.
- Attach the batch lease to a successful same-queue fence completion marker; serialize execute/signal bookkeeping per queue.
- Retain independently for every queue that may reference a descriptor version. Retire only when all relevant completion values pass.
- Quarantine leases if native execution may have happened but signaling fails, or device removal leaves completion uncertain.
- The common `QueueExecuteCommandLists` is the one insertion point; `QueueExecuteCommandListsConsole` delegates to it and must not duplicate the work.

Write-watch is conservative invalidation, not native mirror population or a write-protection barrier; it cannot stop raw title writes after polling. Coordinate with E1 before claiming descriptor-byte mirror semantics.

## Descriptor copy-span and lease regression follow-up — 2768f62cd263d9ca481f3dbfe220510fd1a774c9

The next exact source head is [`2768f62cd263d9ca481f3dbfe220510fd1a774c9`](https://github.com/HelaFaye/SixEra/commit/2768f62cd263d9ca481f3dbfe220510fd1a774c9), draft PR #5. It converts `DeviceCopyDescriptors` range arrays to validated spans, preserves the null-size-array meaning of one descriptor per range, and uses checked brace initialization for vector reserve sizes. The lease/copy regression test now distinguishes an ordinary rejected copy (which must leave the pinned heap usable) from a write-watch invalidation reported against a pinned slot (which intentionally poisons the heap and is covered separately).

Exact-head [workflow #50564569532](https://github.com/HelaFaye/SixEra/actions/runs/50564569532) completed: Clang-CL=success; Compatibility docs=success; MSVC + Core Check=failure; clang-format/clang-tidy=failure. See the current handoff checkpoint below for diagnostics and ordered next steps. PR #5 remains draft; queue/fence attachment and descriptor-byte mirror population remain open.

<!-- current-descriptor-handoff:2768f62cd263d9ca481f3dbfe220510fd1a774c9 -->
## Queue/fence engineer handoff — exact source checkpoint 2768f62cd263d9ca481f3dbfe220510fd1a774c9

Source contract: [PR #5](https://github.com/HelaFaye/SixEra/pull/5) at [`2768f62cd263d9ca481f3dbfe220510fd1a774c9`](https://github.com/HelaFaye/SixEra/commit/2768f62cd263d9ca481f3dbfe220510fd1a774c9), stacked on PR #3 head `3495633fc40acd235141db044571499626d8696d`. The current exact-head [workflow #50564569532](https://github.com/HelaFaye/SixEra/actions/runs/50564569532) has Clang-CL and compatibility docs passing; MSVC/Core Check and clang-tidy failing. Fix those source-gate findings before treating the lease contract as stable. PR #5 remains draft/open/mergeable.

### Your integration point and required behavior

1. Work in the common `QueueExecuteCommandLists` path. `QueueExecuteCommandListsConsole` delegates to it; do not duplicate work in the console wrapper.
2. For each submitted stand-in list, call `ListBindings::PrepareDescriptorLease()` immediately before native execution. The method gathers graphics/compute descriptor ranges, validates generations and polls write-watch.
3. Merge every prepared list lease into one batch lease using `DescriptorSubmissionLease::Merge`. If preparation or merge fails, do not call native `ExecuteCommandLists` and do not run the post-execute CPU-write mirror loop.
4. Reserve queue-retention storage before native execution. Native `ExecuteCommandLists` returns `void`; it does not signal completion.
5. Associate the batch lease with a successful fence marker on the same queue. Serialize execute/signal bookkeeping for each queue. If multiple queues may reference the same descriptor version, retain for each and retire only after all relevant completion values pass.
6. If native execution may have happened but signaling fails, or device removal makes completion uncertain, quarantine the lease. Do not release the resource/descriptor versions while the GPU may still reference them.

### Contract caveat

Write-watch polls are not an atomic write barrier. They detect dirty pages before/around lease preparation and copy operations, but a raw title CPU write can race after the last poll. Do not claim that queue retention alone solves that race. Coordinate with Engineer 1 on the synchronization rule and on how direct title writes become valid native mirror descriptors; the current observer invalidates them rather than decoding/populating them.

The latest CI status is not green: PR #5 run #50564569532 has MSVC/Core Check and clang-tidy failures, with Clang-CL and compatibility docs passing. Queue/fence integration has not yet been committed or qualified.

## Engineer 2 Stage 1 — merge-forward and exact-head verification (2026-12-20)
### Active branch and integration state
- Review: [SixEra PR #7](https://github.com/HelaFaye/SixEra/pull/7), branch `feat/async-submit-stage1-integration-20261219`.
- Exact current head: `206692a93bd2a41f0c715a0085be5eb9e6813b38`, a normal merge-forward commit with scheduler head `7362ac70ddaed172c905c67c52c5a4f298cd6018` as first parent and integration tip `18526081d4600b3cce4c10b0a47a6e5fccb02d6a` as second parent.
- PR base and current integration tip are both `18526081d4600b3cce4c10b0a47a6e5fccb02d6a`. The branch is 33 commits ahead and zero behind; compare identifies the integration tip as merge base. GitHub reports the PR open, draft and mergeable.
- The earlier scheduler PR #4 remains a separate historical review branch and was not rewritten or overwritten. PR #7 carries the scheduler history forward without rebasing or force-updating it.
### Exact-head CI
[Workflow #50568516149](https://github.com/HelaFaye/SixEra/actions/runs/50568516149) completed successfully on exact head `206692a93bd2a41f0c715a0085be5eb9e6813b38`. All four required jobs passed:
- MSVC + Core Check build and CTest.
- Clang-CL build and CTest.
- Compatibility documentation checks.
- clang-format and clang-tidy.
The preceding unsynchronized scheduler head also passed run #50564822689, but it is not used as evidence for the merge-forward commit; #50568516149 is the authoritative exact-head result.
### Stage 1 boundary and next steps
The implementation remains the isolated bounded preparation/FIFO submission primitive in `SubmissionScheduler.h/.cpp` with synthetic tests and CMake registration. It has one ordered submitter per scheduler instance, so every operation sharing a native D3D12 queue must eventually use that same admission sequence. Count and retained-byte limits include queued, preparing and prepared-but-not-submitted work.
No title command-list recorder/replayer, native D3D12 queue adapter, Execute/Wait/Signal/Present serialization, descriptor lease invocation, GPU fence completion/retirement or device-removal quarantine is implemented. `Wait()` is CPU callback disposition only. Do not infer native runtime integration or GPU completion from this green host CI.
Next planned work is Stage 2 per-list owned operation recording/replay with pointer-backed argument copies and host tests. Stage 3 adds queue operation sequencing and fence-retained resource lifetime; Engineer 1's descriptor lease must be integrated at the agreed pre-submit boundary. Keep PR #7 draft until the next stage has a separately reviewed scope and the project deliberately elects to promote this Stage 1 PR.
## Engineer 2 — Stage 2A bounded per-list recorder (2026-12-20)
- Work branch: `feat/command-recording-stage2-20261220`, based on Stage 1 PR #7 exact green documentation head `c97b3c926ffa138079fb0e2acd55fb67cbc0c73e`. Current implementation commit before this status update: `5fc3a6836009382ca121b86eaa5ee94a7c40a3da`.
- Added `CommandRecordingBudget` and `CommandRecorder` in `src/Graphics/CommandRecorder.h/.cpp`. The budget is shared across recorders, uses an atomic reservation limit, and remains charged for the lifetime of each recorder. Each recorder accepts move-only command callables, seals once, and replays in original order.
- A command node's storage size is charged automatically. Call sites must supply `additionalOwnedBytes` for dynamic capture allocations (for example, vector capacity in bytes). Captures must own call-time copies of pointer-backed arrays/structures and retain COM references through `ComPtr` or equivalent owners. Budget exhaustion or allocation failure moves the stream to a failed state; a partial stream cannot be sealed or replayed.
- Added synthetic tests for FIFO replay, call-time array-copy behavior, shared-budget exhaustion/release, captured-object lifetime, fail-closed behavior, and empty streams. The design is recorded in `docs/COMMAND-RECORDING-DESIGN.md`.
- Stage 2A is a recorder primitive only. It is not attached to `ListStandIn`/ `ListCommands`, does not change a `ConsoleDevice.cpp` shim, does not replay D3D12 commands, and is not connected to `SubmissionScheduler`. Do not describe it as native asynchronous recording.
- Next Stage 2B: attach a recorder to each list with a queue-shared budget, map the command-list vtable methods to owned captures and replay, and preserve all current bookkeeping. Do not defer only a subset of methods while others execute immediately, because that would reorder commands. Stage 2B must explicitly handle allocator association and reset constraints; Stage 3 will connect replay preparation to queue scheduling and fence retirement.
## Engineer 2 — current Stage 3 queue-retirement checkpoint (2026-12-20)
The current queue work is isolated on `feat/queue-fence-retirement-stage3-20261220`, branched from PR #9's verified Stage 2B head `b7f8b5e616c033c28c3beffe456264f5fa420219`. The latest code head recorded here is `137aa3e175e0596a9701c255de94fee0eb900103`. No PR has been opened and no exact-head CI run exists for this branch.
The provisional adapter snapshots each closed list's retained `CommandRecorder` segments before native queue execution, reserves retirement storage before submission, marks the ticket submitted immediately after `ExecuteCommandLists`, then signals a per-queue internal fence. Captures are released only after that fence value completes; uncertain post-submit paths are quarantined. Synthetic tests were added for reset/fence lifetime, pre-submit cancellation, failed-signal quarantine and device removal. These tests have not yet run in CI.
### Ownership boundary — still mandatory
- Engineer 1 owns descriptor tracking, root-table resolution, descriptor/resource snapshot semantics and the move-only `DescriptorSubmissionLease` API.
- Engineer 2 owns queue selection/submission, queue-local fence points, retention/retirement and failure quarantine.
- The current Stage 3 branch retains `CommandRecorder` segments only. It does not consume or retain PR #5's descriptor lease and is not yet a unified batch-retirement implementation.
- PR #5 and Stage 3 both modify `src/Graphics/ConsoleDevice.cpp` on separate branches. Before combining them, agree on a single move-only batch-lease abstraction, the pre-submit validation/error path, queue identity, multi-queue completion semantics, device-removal quarantine and shutdown ownership. Until then, preserve the branches separately.
- PR #7's scheduler is not connected to this queue adapter; queue-local Present ordering and complete cross-queue coordination remain open.
- No OpenEra files are changed. Any later OpenEra contribution needs a separate review against the original OpenEra `CONTRIBUTING.md`; neither this branch nor the VIctory-derived Stage 2 recorder is blanket-approved for backport.
## Shared submission-batch contract proposal — 2026-12-20
A proposed Engineer 1 / Engineer 2 boundary is recorded in [docs/SUBMISSION-BATCH-LIFETIME-CONTRACT.md](SUBMISSION-BATCH-LIFETIME-CONTRACT.md). This is not yet approved by either owner and does not authorize edits to Engineer 1's descriptor implementation.
The key rule is to acquire each descriptor lease synchronously at queue admission, before scheduler preparation; combine all per-list leases and recorder captures atomically; revalidate the admitted snapshot at the ordered pre-submit seam; and retain the complete batch against each relevant queue's own fence completion. If the same descriptor/resource version is referenced by multiple queues, each queue must retain independently. Any uncertain post-execute path must quarantine ownership beyond queue teardown.
A synthetic multi-queue regression has been added to `tests/CommandRecorderTests.cpp`. It proves only that two independent `CommandRecordingRetirement` instances retain a shared modeled owner until both independent fence values complete. It does not instantiate or validate PR #5's real `DescriptorSubmissionLease`.
### Current verification and blockers
- PR #5 exact-head run [#50593040412](https://github.com/HelaFaye/SixEra/actions/runs/50593040412): MSVC + Core Check/CTest, Clang-CL/CTest and compatibility docs passed; clang-format passed; clang-tidy failed `bugprone-exception-escape` in Engineer 1's `DescriptorSubmissionLease::Merge(DescriptorSubmissionLease&&) noexcept`, because vector growth may throw. Engineer 1 owns the repair; Engineer 2 must not edit that implementation file.
- Stage 3 proposal/test branch head at the time of this update is `793ad46436601ec2680504d20335e04bdc64e4f2`; no exact-head CI run exists yet. Run all four CI jobs on the exact head before opening a PR or making runtime claims.
- PR #7 scheduler remains a separately tested primitive, not yet wired into the native queue coordinator. Stage 3 still lacks actual descriptor-lease integration, Execute/Wait/Signal/Present unified sequencing, Windows D3D12 runtime validation and GTA VI title validation.
## Current parallel submission/descriptor checkpoint — 2026-12-21
This checkpoint supersedes the earlier PR #5 failing-CI and Stage 3 no-CI notes above.
### Exact-head component CI
- PR #7 scheduler: `c97b3c926ffa138079fb0e2acd55fb67cbc0c73e`, [run #50569614307](https://github.com/HelaFaye/SixEra/actions/runs/50569614307), all four jobs passed.
- PR #8 recorder foundation: `83c28156b19b5fb6c81fe5d10f7b1d6543015f5f`, [run #50573052399](https://github.com/HelaFaye/SixEra/actions/runs/50573052399), all four jobs passed.
- PR #9 native list recording: `b7f8b5e616c033c28c3beffe456264f5fa420219`, [run #50592155702](https://github.com/HelaFaye/SixEra/actions/runs/50592155702), all four jobs passed.
- PR #10 Stage 3 queue retirement: `5239df20e002dd7868e19b0c66d9b079f466a401`, [run #50645125869](https://github.com/HelaFaye/SixEra/actions/runs/50645125869), all four jobs passed.
- Engineer 1 PR #5 descriptor lease: `561c7ff996442c37143977c787a02530fd010fd6`, [run #50845026937](https://github.com/HelaFaye/SixEra/actions/runs/50845026937), all four jobs passed.
All five PRs remain draft/open. These are separate exact-head host/synthetic CI results, not a combined descriptor-to-queue runtime.
### Actual integration gap
- PR #10's `QueueExecuteCommandLists` path retains only `CommandRecorder` segments in `CommandRecordingRetirement`. It prepares a retirement ticket before native execution, marks the ticket submitted immediately after ExecuteCommandLists, and commits to a same-queue internal fence or quarantines on uncertain signaling. The synthetic tests cover recorder retention and modeled multi-queue shared-owner references.
- PR #5's `ListBindings::PrepareDescriptorLease()` collects descriptor-table ranges, checks expected generations, polls write-watch around `DescriptorHeapTracker::AcquireRanges()`, and returns an actual move-only `DescriptorSubmissionLease`. The helper currently is not called by the queue wrapper.
- The current lease API has `Merge`, `Slots` and RAII release, but no public `ValidateForSubmit()` operation. It must be extended or wrapped by an agreed contract so the same admitted lease is validated after async preparation, not replaced by a newer acquisition.
- The PR #5 and PR #10 diffs both modify `src/Graphics/ConsoleDevice.cpp`. This is the only shared file in those branch diffs and requires deliberate joint reconciliation; do not merge one branch over the other.
- PR #10 is not currently wired to PR #7's `SubmissionScheduler`. Stage 1 scheduler, Stage 2 recording and Stage 3 queue-retirement are still separate native integration increments.
### Engineer 2 next actions
1. Keep the batch-lifetime contract marked proposed until Engineer 1 approves the concrete lease type, pre-submit validation result, raw-write failure behavior and ownership split.
2. Add the actual move-only descriptor lease to the queue retirement entry alongside recorder segments, with all-lists-or-none admission and strong merge/allocation failure semantics.
3. Acquire synchronously at queue admission before returning to the title or scheduling worker preparation; preserve the same lease through the ordered pre-submit seam.
4. Integrate the queue scheduler/adapter so Execute, Wait, Signal and Present share one per-queue order domain. Retire every queue's lease reference only on that queue's completed fence; quarantine after possibly executed batches with uncertain completion.
5. Jointly resolve `ConsoleDevice.cpp`, add the contract acceptance matrix (including atomic multi-list admission and same-lease invalidation during preparation), and run all four CI gates on one combined exact head.
No Windows D3D12 runtime, GPU, live-title, GTA VI, Orange Pi/MI50 or performance qualification is claimed. No OpenEra backport is implied.
## Descriptor validation API now available — 2026-12-21
Engineer 1 has added the missing same-lease validation seam on PR #5:
- Descriptor branch head including the handoff update: `4f75b27bfea59c222b3d790ce3f7c8edb4bbf0aa`.
- `DescriptorSubmissionLease::SlotPin` retains the admitted slot generation; `ValidateForSubmit()` checks heap state, slot generation, validity and active-pin accounting under canonical shared-lock order.
- `DescriptorSubmissionLease::Heaps()` exposes the exact retained tracker set.
- `ValidateDescriptorSubmissionLease(const DescriptorSubmissionLease&)` is declared in `ConsoleDevice.h` and implemented in `ConsoleDevice.cpp`. It polls write-watch for each heap retained by that lease, then validates that same lease. It returns false on any unobservable/changed heap, closed/poisoned tracker, generation mismatch or invalid pin.
- Focused tests cover invalidation while pinned, heap closure, multiple heaps and merged duplicate pins.
- PR #5 exact-current-head [run #50852851923](https://github.com/HelaFaye/SixEra/actions/runs/50852851923) is queued at `4f75b27...`; code implementation is at `8c61ad9...`. Do not treat the earlier cancelled runs as evidence.
### Concrete E2 integration instructions
1. In the shared queue wrapper, before native execution and before any async preparation can begin, collect `PrepareDescriptorLease()` from every closed list with a bound layout. Treat acquisition failure as whole-batch rejection.
2. Merge the per-list leases into one move-only batch lease before `ExecuteCommandLists`. Keep the existing all-lists-or-none and allocation-failure guarantees.
3. In the ordered pre-submit callback, call `ValidateDescriptorSubmissionLease(batch.Lease)` on the exact lease admitted earlier. Do not call `PrepareDescriptorLease()` again or replace it with a new snapshot.
4. Reserve descriptor-retirement storage before native execution. Transfer the actual lease together with recorder captures into the same queue-local ticket/owner before any operation can throw after native execution.
5. On successful internal same-queue signal, retain the lease until that queue's fence reaches the recorded value. On failed signal/device removal/uncertain completion, quarantine the owner, including the descriptor lease, beyond queue-wrapper destruction.
6. Extend the two-queue test to use actual `DescriptorSubmissionLease` instances: completion on queue A must not release queue B's active pin; only completion of both independent fence points releases the corresponding leases.
The API does not make write-watch a write-protection barrier. A raw title CPU write can still race after a poll; this limitation and its failure policy must remain explicit. Native descriptor-byte mirror population and root-signature `DATA_*` enforcement are still separate blockers.
PR #10's queue code has not yet been changed to use this API. The proposed batch-lifetime contract is still awaiting explicit joint approval; no shared `ConsoleDevice.cpp` integration is made by this handoff-only update.