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
