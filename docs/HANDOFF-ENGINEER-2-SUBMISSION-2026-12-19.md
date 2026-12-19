# Engineer 2 handoff — submission pipeline and VIctory source validation

Date: 2026-12-19  
Owner: Engineer 2 — command submission/scheduling and pinned-source validation  
Repositories: [HelaFaye/SixEra](https://github.com/HelaFaye/SixEra) and private [HelaFaye/Belobug-HUD-Audit-Handoff](https://github.com/HelaFaye/Belobug-HUD-Audit-Handoff)

## Mission

Own the next independent SixEra GPU runtime workstream: thin command-list recording, bounded parallel preparation and asynchronous D3D12 submission. In parallel, own the source-side validation needed to make the pinned VIctory reference dependable, including diagnosis of the repeated Belobug PR #9 CI failures.

This work runs in parallel with Engineer 1's descriptor heap/mirror integration. The two workstreams must share one explicit pre-submit contract, not duplicate queue or descriptor ownership.

## Exact starting state

### SixEra

- Integration branch `integration/victory-full-port-20261219`, previous PR #1 integration head `f4387dd8b425611125d7dd6171ca29f04f8ec7de`; exact-head run [#50535541057](https://github.com/HelaFaye/SixEra/actions/runs/50535541057) passed all four jobs. Subsequent commits only refreshed handoff/status docs; latest docs-tip validation [#50536443247](https://github.com/HelaFaye/SixEra/actions/runs/50536443247) was in progress.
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
- descriptor pre-submit hook is invoked at the intended boundary and before consuming the descriptor snapshot;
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
- Engineer 1 defines the descriptor synchronization hook; Engineer 2 chooses the precise pre-submit insertion point and owns calling it once per correct submission boundary. Agree on a narrow interface before either side edits common files.
- Do not edit Engineer 1's descriptor implementation files or amend PR #2/#3. Keep scheduler code in a separate branch/PR and avoid overlapping changes in `ConsoleDevice` or queue wrappers; coordinate any unavoidable shared-file adapter.
- Neither workstream authorizes an OpenEra backport. OpenEra's original `CONTRIBUTING.md` remains unchanged and authoritative.

## Deliverables

- A source CI failure report in the Belobug handoff/progress record, containing exact failed job/step/error evidence and any minimal fix PR.
- A focused SixEra command-recording/submission PR, with exact source mapping, tests, and exact-head C++ CI.
- Updated parity matrix/progress with per-feature disposition and evidence. No performance claim until repeatable like-for-like benchmarks exist.


## Engineer 2 execution update — 2026-12-19

### SixEra branch and exact-head baseline

- Created scheduler branch `feat/async-command-submit-20261219` from integration head `1a6170b34add5c65ccaa0e028c467a1f6682b8e7`. It is not based on Engineer 1's descriptor branch.
- The integration head's exact run [#50536613267](https://github.com/HelaFaye/SixEra/actions/runs/50536613267) passed all four jobs: MSVC + Core Check, Clang-CL, clang-format/clang-tidy and compatibility docs.
- Opened draft [PR #4](https://github.com/HelaFaye/SixEra/pull/4), targeting `integration/victory-full-port-20261219`. The PR is deliberately draft and is not eligible for merge yet.
- Design and source crosswalk: [`docs/SUBMISSION-PIPELINE-DESIGN.md`](SUBMISSION-PIPELINE-DESIGN.md), initial design commit `475c7cbc4dfc59520ba13a2c76ca3099bac1badd`.
- The branch now contains `src/Graphics/SubmissionScheduler.h/.cpp`, its Graphics CMake registration, and synthetic tests in `tests/SubmissionSchedulerTests.cpp`. The primitive provides a fixed preparation pool, batch-count and retained-byte bounds, per-instance FIFO submission, the injected pre-submit hook seam, failure/cancellation handling, and drain/cancel shutdown.
- Exact-head Windows CI is pending after the latest documentation/test updates. Do not claim the C++ builds or tests passed until the actual branch-head run completes.

### Native baseline findings

At the integration head, `ConsoleDevice.cpp` still forwards list methods directly to the host `ID3D12GraphicsCommandList` on the title thread. `QueueExecuteCommandLists`, `QueueSignal` and `QueueWait` call the native D3D12 queue immediately. Allocator/list reset is also direct. The generic GDK `TaskQueue` uses a dynamic pending deque and does not provide byte-bounded, per-D3D12-queue ordered submission or GPU fence retirement; it will not be repurposed as the GPU scheduler.

The pinned VIctory paths have been inspected: `list.rs`, `list/thin.rs`, `queue.rs`, `queue/behind.rs`, `host/send.rs`, `host/rec.rs`, `host/place.rs`, `host/spans.rs`, `host/upq.rs`, `host/card_steps.rs` and `cores.rs`. VIctory records list calls into 1,024-word chunks, replays on worker threads and uses an ordered submission lane with a default 64-submission depth. Its ready/chunk queues are dynamically growing; SixEra explicitly imposes both count and byte bounds.

The scheduler primitive is not yet integrated: there is no per-list recording/replay, no D3D12 queue/fence adapter or fence-safe resource retirement. Engineer 1 owns the actual descriptor pre-submit contract; until its signature and lifetime/error rules are agreed, do not edit shared `ConsoleDevice.cpp` or descriptor implementation files.

### Belobug PR #9 source CI diagnosis

- Authenticated GitHub Actions UI inspection of [#50535652005](https://github.com/HelaFaye/Belobug-HUD-Audit-Handoff/actions/runs/50535652005), on PR head `b0ec9b8bbae497db1fb17754c28e98fe907f3cb6`, found all four jobs rejected before runner allocation with the account billing/spending-limit annotation.
- The same inspection of [#50536484484](https://github.com/HelaFaye/Belobug-HUD-Audit-Handoff/actions/runs/50536484484), on head `9e90a12d19593aa3c9e46ec1de3982dc1aa66ca7`, found the identical annotation on Clippy, Default tests, Diagnostics tests and aggregate `check`. None of the four jobs ran a step.
- Exact annotation: `The job was not started because recent account payments have failed or your spending limit needs to be increased. Please check the 'Billing & plans' section in your settings`.
- The configured CI runner is `windows-latest`; the pinned toolchain is Rust `1.98.1` targeting `x86_64-pc-windows-msvc`. Actual runner image and `rustc`/`cargo` versions are unavailable because no runner was allocated. No compiler/test/Clippy diagnostic exists for either inspected run.
- Source handoff report was updated in PR #9 branch at commit `f309097f829155873a8351a66f0ffa06bc0e6630`. That commit's run [#50543790636](https://github.com/HelaFaye/Belobug-HUD-Audit-Handoff/actions/runs/50543790636) failed the same four job names in run metadata; its exact annotation has not been separately inspected. Do not claim the new head's detailed cause beyond the metadata.
- PR #9 remains open/draft/mergeable. Do not edit VIctory source or attempt a guessed source fix for a billing failure. Restore Actions billing eligibility, then run the full Rust gates on the PR head and pinned source commit independently.

### OpenEra backport gate

OpenEra's unchanged original `CONTRIBUTING.md` has been read. SixEra work is not eligible for automatic backport. Every proposed OpenEra backport needs a separate per-change compliance review: compatible licence and attribution, public documentation or observations from titles the contributor owns for every structure/constant/API behaviour, no layouts copied from VIctory/Belobug or other reverse-engineering projects, and all applicable OpenEra compiler/test/clang-tidy/documentation gates. When compliance is not proven, keep the implementation SixEra-only.


## Execution update — scheduler PR #4 CI and source revision follow-up

### SixEra exact-head validation

- Scheduler branch: `feat/async-command-submit-20261219`; PR #4 head `be642e88e144a2a59ac8452c816088c3bfa8a5f2`, based on integration head `1a6170b34add5c65ccaa0e028c467a1f6682b8e7`.
- Exact-head run: [#50544744185](https://github.com/HelaFaye/SixEra/actions/runs/50544744185).
- Formatting job [#155960334724](https://github.com/HelaFaye/SixEra/actions/runs/50544744185/job/155960334724) failed at `clang-format --dry-run --Werror`. The Windows runner was Server 2025 image `windows-2025-vs2026` version `20261213.340.1`; clang-format was `22.1.8`. The log reports 114 violations across `SubmissionScheduler.cpp` (22), `SubmissionScheduler.h` (2) and `SubmissionSchedulerTests.cpp` (90). Clang-tidy was skipped as a consequence.
- Compatibility docs passed. MSVC + Core Check and Clang-CL jobs were still running at the latest metadata check; neither result is claimed as passed.
- Next: run the configured formatter on those three files, commit only the formatted output, then inspect the completed results of this exact-head run and the follow-up run. Keep PR #4 draft.

### Belobug PR #9 newest revision

- Current PR #9 head is `f309097f829155873a8351a66f0ffa06bc0e6630`; its exact-head run is [#50543790636](https://github.com/HelaFaye/Belobug-HUD-Audit-Handoff/actions/runs/50543790636).
- Run #50543790636 reports failure for Default tests, Diagnostics tests, Clippy and aggregate `check` in job metadata. Its check annotation was not individually inspected, so do not claim that this newest run's precise cause was independently established.
- The account billing/spending-limit annotation was directly verified for the two earlier runs #50535652005 and #50536484484. Those runs did not allocate runners or execute Rust steps. The current source head still has no successful source-validation evidence.
- Keep PR #9 draft; no source fix or submodule pin movement is justified by these metadata-only failures. Restore Actions eligibility, then rerun the full source workflow on this exact head and independently validate pinned commit `8f27949d74de1da2caf8aa597fdcd328b85ea906`.

### OpenEra eligibility

No scheduler or VIctory-derived change is authorized for automatic OpenEra backport. Before any proposal, review the change individually against the unchanged original `HelaFaye/OpenEra/CONTRIBUTING.md` and prove every requirement. Licence compatibility alone does not qualify a change; keep it SixEra-only whenever public source grounding, title-ownership observation requirements or any other contribution rule is unmet or uncertain.


## Execution update — compiler diagnostics and fix commit

### Exact failed build diagnostics

The PR #4 run [#50544744185](https://github.com/HelaFaye/SixEra/actions/runs/50544744185), on head `be642e88e144a2a59ac8452c816088c3bfa8a5f2`, did not pass compiler validation:

- **Clang-CL:** `tests/SubmissionSchedulerTests.cpp:120` and `:248` called `.get()` on `const std::future<std::optional<...>>`. The member is non-const.
- **MSVC + Core Check:** `src/Graphics/SubmissionScheduler.cpp:33` failed C26432 on `ActiveSchedulerScope`, because the type declared a destructor and deleted copy operations but left move operations implicit.
- **clang-format:** the same run reported 114 violations (22 in the scheduler .cpp, 2 in .h, 90 in tests). clang-tidy did not run; the compatibility-doc job passed. Build failures prevented the test step from running.

Docs-only commit `da88a76...` was tested in [#50545144978](https://github.com/HelaFaye/SixEra/actions/runs/50545144978); it did not contain the code fixes and again showed the const-future Clang-CL error and formatter failure. Do not mistake that run for validation of the follow-up fix.

### Corrective commit

Commit [`e5d39a6`](https://github.com/HelaFaye/SixEra/commit/e5d39a69463e37a0e0e272227d1af729153fea5e) changes only:
- `src/Graphics/SubmissionScheduler.cpp`: explicitly deletes the guard's move constructor and move assignment to satisfy C26432 without suppression.
- `tests/SubmissionSchedulerTests.cpp`: changes both `secondTicketFuture` declarations from const to non-const so the future can be consumed with `.get()`.

No exact-head Windows CI result for `e5d39a6...` was available when this update was prepared. The 114 formatting violations remain to be corrected with clang-format 22.1.8; that executable was not available in the editing environment and pip installation could not resolve DNS. Keep PR #4 draft until formatting and exact-head MSVC, Clang-CL, tests, clang-tidy and documentation gates are green.

### Current source-side validation

Source PR #9 is still draft at `b44fefd98c97b6106859ba6e0940248aa2680b31`. Exact-head run [#50548849812](https://github.com/HelaFaye/Belobug-HUD-Audit-Handoff/actions/runs/50548849812) has Clippy, Default tests, Diagnostics tests and aggregate `check` marked failed; all four jobs expose `steps: null` and `logs_url: null`. The exact annotation/cause is unknown. Billing/spending-limit annotations were directly verified only on earlier runs #50535652005 and #50536484484; do not attribute those causes to #50548849812. The VIctory pin stays unchanged.



## Current execution handoff — 2026-12-19

### Exact repository state

- Scheduler branch: `feat/async-command-submit-20261219`.
- PR #4 is open and draft: [HelaFaye/SixEra#4](https://github.com/HelaFaye/SixEra/pull/4).
- The pre-refresh branch head checked through GitHub was `57fabf34b35176ee60f834a0ef6ba52d4317b344`; the current code correction remains `e5d39a69463e37a0e0e272227d1af729153fea5e`. The branch is based on integration head `1a6170b34add5c65ccaa0e028c467a1f6682b8e7`, not Engineer 1's descriptor branch.
- The scheduler primitive remains isolated. It is not wired into `ConsoleDevice.cpp`; per-list recording/replay, D3D12 queue/fence submission, cross-queue dependency handling, and fence-safe resource retirement remain unimplemented.

### CI evidence and blockers

- GitHub reports zero check runs, no commit statuses, and no `pull_request` workflow runs for pre-refresh head `57fabf34b35176ee60f834a0ef6ba52d4317b344`. A query for workflow runs on `e5d39a6` also returns none.
- Latest scheduler run [#50545144978](https://github.com/HelaFaye/SixEra/actions/runs/50545144978) tested older head `da88a76febbb8ea1abee1a3c04fb2a804dcdf68c`, before the compiler fixes. MSVC + Core Check and Clang-CL build jobs failed; clang-format failed; compatibility docs passed; tests and clang-tidy were skipped. It is not validation of the current code.
- The exact prior failures remain: const `std::future` use in two tests; MSVC C26432 on `ActiveSchedulerScope`; 114 clang-format 22.1.8 diagnostics across the three scheduler/test files. Commit `e5d39a6` fixes the two compiler issues. No formatter pass has been made on that fix.
- The CI workflow exists on `integration/victory-full-port-20261219`, but the default branch `main` has only `sixera-bootstrap.yml` in `.github/workflows`. Manual `workflow_dispatch` is unavailable until the workflow is present on the default branch. The connected GitHub API actions available in this session do not include workflow dispatch. Do not change `main` without a separately reviewed PR/decision.
- PR #4 stays draft. No claim is made that the scheduler's tests, current compiler fixes, or style gate pass.

### Ordered next actions

1. Run the repository's pinned clang-format 22.1.8 against `src/Graphics/SubmissionScheduler.cpp`, `src/Graphics/SubmissionScheduler.h`, and `tests/SubmissionSchedulerTests.cpp`; commit only the formatter output.
2. Obtain an authorized CI trigger for the resulting branch head. Any proposal to expose `.github/workflows/ci.yml` on `main` must be reviewed as a persistent default-branch workflow change; do not bypass it with an unreviewed direct update.
3. Inspect exact-head MSVC + Core Check, Clang-CL, tests, clang-tidy, and compatibility-doc results. Fix only demonstrated defects and rerun against the resulting SHA.
4. Keep the runtime integration boundary separate from this primitive. Coordinate the descriptor pre-submit hook contract with Engineer 1 before touching shared runtime files.
5. Only after CI is green, proceed to bounded per-list recording/replay, D3D12 queue/fence adaptation, and fence-safe retirement with synthetic ordering/lifetime tests.
6. Keep this work SixEra-only. Any OpenEra backport requires its own per-change review against the unchanged original `CONTRIBUTING.md`.

### Belobug source validation

- Source PR #9 remains open/draft at `b44fefd98c97b6106859ba6e0940248aa2680b31`.
- Exact-head run [#50548849812](https://github.com/HelaFaye/Belobug-HUD-Audit-Handoff/actions/runs/50548849812) marks Clippy, Default tests, Diagnostics tests and aggregate `check` failed. All four jobs expose `steps: null` and `logs_url: null`; the cause is unknown. Earlier billing annotations do not establish the cause of this run.
- The billing/spending-limit annotation was independently observed on earlier source runs [#50535652005](https://github.com/HelaFaye/Belobug-HUD-Audit-Handoff/actions/runs/50535652005) and [#50536484484](https://github.com/HelaFaye/Belobug-HUD-Audit-Handoff/actions/runs/50536484484); those jobs did not allocate runners or execute Rust steps. No current source regression is demonstrated.
- Keep the VIctory source pin `8f27949d74de1da2caf8aa597fdcd328b85ea906` unchanged until source CI can execute and pass, or a concrete source defect is reproduced and approved for correction.








## Integration-base drift — 2026-12-19

- Current integration branch tip: `bc02f766a394d08a279e47da3c08aac66004ee44`. Scheduler branch before this documentation refresh: `9ef2f0d09391d64e3c7cfc4d14b8794ff48ba006`.
- GitHub compare reports integration 9 commits ahead of the original PR base and the scheduler branch diverged 35 ahead / 9 behind; merge base is `1a6170b34add5c65ccaa0e028c467a1f6682b8e7`.
- The nine integration-only commits are `07a92864f54676f79bae5adea4b841101d63ef4d`, `5eb73df235ac671844b6dc9af877a95b5f93ee94`, `abac7551f418684f3cabdb7b4ac4044a3cd15ce6`, `850feb78a28d5797f44b385c60a176d12ee551c8`, `1caf3a2702a70ae07c7ddfec36a89a5fe5fb73b6`, `2925d783d236f62eb0a6ec2b9ee4a84c8a8b8a66`, `dfbfb590f7121fe929900fc4ac396fbc22fdef73`, `dfa17f128d9265b043adab59b623205aa0d86998`, and `bc02f766a394d08a279e47da3c08aac66004ee44`. They contain documentation/policy/handoff updates only; no scheduler implementation/test path appears in the integration-only diff.
- Shared documents include Engineer 2's handoff, porting plan, progress log, parity matrix and decisions. Integration also updates `AGENTS.md`, `docs/ENGINE-INTEGRATION.md`, and Engineer 1's descriptor handoff with root-signature, copy and lease acceptance requirements.
- GitHub reports PR #4 `mergeable_state=dirty`. No merge, rebase, reset, force update or overwrite was performed. Deliberately reconcile these documents before synchronizing. Preserve Engineer 1's descriptor/queue-fence requirements and the scheduler ownership boundary.
- PR #4 remains draft and unvalidated at exact head.


## Engineer 1 descriptor implementation — current interface and exact-head CI

Engineer 1's draft [PR #5](https://github.com/HelaFaye/SixEra/pull/5) is at `ea1534853e042d1406c74c7695b69ffdeffc07a4` on `feat/descriptor-mirror-runtime-20261219`, based on PR #3 head `3495633fc40acd235141db044571499626d8696d`. GitHub reports PR #5 open/draft and clean against its own base.

### Current implementation

- Descriptor heap creation tracks heap state/CPU-handle ranges and retains native heap/title-allocation lifetime.
- Selected RTV, SRV, UAV, DSV, sampler and address-based SRV writes execute the native D3D12 operation inside tracker write transactions and publish retained resource references/generations.
- Commit `2b7158a` replaced per-call templated lambdas with `DescriptorNativeWrite` and `DescriptorWriteContext`; `WriteWithContext` invokes the typed callback while holding the exclusive tracker lock. Commit `ea15348` adds a `TrackDescriptorWrite(DescriptorWriteContext&...)` convenience overload and rewrites the call sites.
- `CopyDescriptorsSimple` uses `CopyFromWith`; general multi-range `DeviceCopyDescriptors` expands ranges into per-slot mappings and uses `CopyBatchWith` for fully tracked copies. It supports differently segmented ranges with equal totals and multiple heaps, validates heap type/source visibility/increment/bounds, rejects overlap, duplicate destinations and partial-tracking cases, locks participating heaps in stable order, performs the native operation, then publishes metadata.
- Commit `3c0cfc3` rejects malformed handles owned by tracked heaps rather than treating them as unrelated external handles. Commit `de7ed94` rejects partially tracked copies and synchronizes heap close. Commit `f49600d` adds allocation-overflow checks and limits `ViewTargets` propagation to RTV/DSV heaps. Commit `7f43b5d` changes batch publication to iterator-based traversal to satisfy span/bounds constraints.
- Microsoft documents equal aggregate source/destination descriptor totals with potentially different range segmentation, matching heap types, non-shader-visible sources, and destinations that may be shader-visible or not: [Copying Descriptors](https://learn.microsoft.com/en-us/windows/win32/direct3d12/copying-descriptors).

### Exact-head CI and current blockers

- Current head `ea1534853e042d1406c74c7695b69ffdeffc07a4` has new workflow [#50550599577](https://github.com/HelaFaye/SixEra/actions/runs/50550599577) queued/pending. No gate result is established yet for this exact SHA.
- Immediate predecessor run [#50550380123](https://github.com/HelaFaye/SixEra/actions/runs/50550380123) on `2b7158a...` was cancelled when the branch advanced. Its MSVC + Core Check job had failed C26415/C26418 in `DescriptorHeapTracker.cpp:396`: the `SameHeap` functor takes `shared_ptr` references but only calls `.get()`. The vector is already sorted by tracker pointer, so default `std::unique(heaps.begin(), heaps.end())` should compare the stored pointers without this custom smart-pointer-only comparator. The current `ea15348` commit changes `ConsoleDevice.cpp` call-site shape only; it does not modify that comparator, so the warnings are a known carry-forward risk until the new exact-head run says otherwise.
- The same predecessor run passed compatibility docs, failed clang-format with eight remaining `ConsoleDevice.cpp` locations (2428–2429, 2464–2466, 3684–3685), skipped clang-tidy, and had Clang-CL still building when cancelled. The current `ea15348` commit specifically shortens the call-site initialization/invocation shape to address formatting; the current formatter job must confirm.
- Prior run [#50549877744](https://github.com/HelaFaye/SixEra/actions/runs/50549877744) on `c2e1ad4...` passed Clang-CL build and tests, passed compatibility docs, but failed MSVC with C26440 (missing `noexcept` on the then-current comparator lambda) and failed clang-format. The new explicit `noexcept` comparator in `2b7158a` resolves that specific C26440 warning, although C26415/C26418 became the next Core Check error.
- Earlier compile errors on `de7ed94` (undeclared D3D12 heap flag in tracker, invalid `std::span::at()`, and const vector passed to mutable-rvalue `Publish`) were corrected by `fb1394a` and iterator publication in `7f43b5d`. Do not conflate those superseded diagnostics with the current C26415/C26418 warning.
- Keep PR #5 draft until MSVC + Core Check, Clang-CL, tests, clang-format, clang-tidy and compatibility docs all pass on one exact SHA.

### Review hardening item

`WriteWithContext` currently publishes metadata if `nativeWrite == nullptr`; `ExecuteDescriptorWrite` also returns without signaling failure when its context/device is null. All current internal tracked call sites pass the executor, but a missing callback/context must not be reported as a successful native descriptor write. Reject a null callback at the tracker boundary or make callback execution return an explicit success value, and add a synthetic test that verifies callback-before-publication plus fail-closed missing-callback behavior.

### Remaining runtime gaps

- Current `ConsoleDevice.cpp` has no `DescriptorHeapTracker::Acquire` call; `DescriptorSubmissionLease` is not attached to command-list submission.
- No `DeviceCreateConstantBufferView` shim was found; CBV write coverage remains a required audit item.
- Public root-signature v1.0/v1.1 descriptor-table range/static/volatile metadata parsing, graphics/compute bound-heap/root-table capture and GPU-handle resolution, complete slot-set derivation, actual mirror population/versioning, direct title-memory descriptor write-watch and queue/fence lease retirement remain unimplemented.
- Extend `CopyBatchWith` tests for invalid bounds/type/source visibility, no partial publication after later invalid mappings, and concurrent opposing multi-heap copies/lock ordering.
- This is partial native heap/write/copy tracking, not complete descriptor mirroring or GPU-safe submission.

### Scheduler / descriptor adapter contract

1. Instantiate one scheduler per native D3D12 queue; FIFO ordering is per queue and cross-queue dependencies require explicit fence coordination.
2. `BeforeSubmit` executes in sequence immediately before `Submit`; it must resolve the complete descriptor slot set and acquire/merge move-only leases.
3. Keep move-only lease state in a copyable shared holder because scheduler callbacks use `std::function<void()>`.
4. `Submit` transfers resource/heap ownership to a per-queue fence-retirement manager before returning. Scheduler `Wait` reports CPU callback completion, not GPU completion.
5. Scheduler admission bytes release on CPU callback return; a separate GPU in-flight count/byte budget remains held until all relevant queue fences complete.
6. Scheduler `Cancel` runs after pre-submit failure and if `Submit` throws. `Submit` may throw only if no queue operation was enqueued; after uncertain enqueue plus failed fence signal, quarantine lease/resources until device removal/teardown proves safe.
7. Agree on lease holder, slot resolver, queue/fence retirement owner, multi-queue lifetime, quarantine and shutdown semantics before shared runtime edits.

## Final acceptance boundary

Do not wire shared `ConsoleDevice.cpp` paths until Engineer 1 and Engineer 2 agree the pre-submit lease contract in writing. A CPU callback return is not fence completion; a failed fence signal after possible GPU enqueue must quarantine, not release, the lease. The descriptor tracker currently exposes explicit-slot acquisition only, so root-table resolution remains a required predecessor to complete descriptor-safe submission.
