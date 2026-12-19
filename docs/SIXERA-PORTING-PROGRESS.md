# SixEra porting progress

Last updated: 2026-12-19 (descriptor wiring and exact-head CI refresh)

## Mission and architecture

SixEra is the GTA VI-focused VIctory implementation on the OpenEra C++20 / Windows x64 / D3D12 foundation. The objective is full viable VIctory feature parity, including GTA VI-specific renderer/runtime behaviour. The intended product is one native C++ runtime, not a Rust runtime launched alongside OpenEra.

OpenEra remains a separate general GameCore project governed by its original `CONTRIBUTING.md`. SixEra-only VIctory-derived work is not automatically eligible for OpenEra.

## Source and repository state

- OpenEra base: `4512c123b1c4330e91daa361ebd2cc5c04b63573`.
- History-preserving SixEra import commit: `99f2075ceb2d66d86c1924bacd3a960df9c348de`; its second parent is the exact OpenEra base.
- VIctory reference: private submodule `vendor/VIctory`, pinned to `8f27949d74de1da2caf8aa597fdcd328b85ea906`.
- Engineers and CI require explicit read access to the private source repository. The submodule pin stays fixed during the current ports.
- Preserve one native C++ product. The Rust tree remains a pinned, immutable implementation/reference and provenance source while ports are under review.

## Current exact-head pull requests

| PR | Branch / exact head | Scope | Exact-head CI |
|---|---|---|---|
| [#1](https://github.com/HelaFaye/SixEra/pull/1) | `integration/victory-full-port-20261219` / `1a6170b34add5c65ccaa0e028c467a1f6682b8e7` | OpenEra ancestry, policies, VIctory pin, parity inventory and engineer handoffs | Exact-head run [#50536613267](https://github.com/HelaFaye/SixEra/actions/runs/50536613267): all four jobs passed (MSVC + Core Check, Clang-CL, clang-format/clang-tidy, compatibility docs). |
| [#2](https://github.com/HelaFaye/SixEra/pull/2) | `feat/descriptor-dirty-set-20261219` / `554a9948f2740594c6e01b689a8be1b2d314e88f` | Atomic dirty-slot bitmap and synthetic concurrency/bounds tests | [#50532841793](https://github.com/HelaFaye/SixEra/actions/runs/50532841793): all four jobs passed. |
| [#3](https://github.com/HelaFaye/SixEra/pull/3) | `feat/descriptor-record-table-20261219` / `3495633fc40acd235141db044571499626d8696d` | Generation-keyed descriptor records and 16,384 striped locks | [#50533414407](https://github.com/HelaFaye/SixEra/actions/runs/50533414407): all four jobs passed. |
| [#4](https://github.com/HelaFaye/SixEra/pull/4) | `feat/async-command-submit-20261219` / code-fix commit `e5d39a6`; pre-refresh docs tip `57fabf3` | Bounded parallel-preparation and ordered-submit primitive | No exact-head CI exists for `e5d39a6` or pre-refresh tip `57fabf3`. Latest available run [#50545144978](https://github.com/HelaFaye/SixEra/actions/runs/50545144978) tested older head `da88a76` and failed both build jobs and clang-format; compatibility docs passed, tests and clang-tidy were skipped. Keep draft. |

SixEra PRs #1–#4 are open drafts. Keep the integration sequence #1 → #2 → #3; PR #4 is an independent scheduler branch based on the PR #1 integration head, not on Engineer 1's descriptor branch. PR #2/#3 are host-CI-verified data structures only. PR #4 adds an isolated scheduling primitive, not a wired descriptor mirror, D3D12 queue adapter, GPU-retirement implementation or demonstrated optimization.

## Cross-repository handoff state

- OpenEra boundary handoff: [PR #25](https://github.com/HelaFaye/OpenEra/pull/25), currently open/draft/mergeable. Its latest update has CI run [#50535088710](https://github.com/HelaFaye/OpenEra/actions/runs/50535088710); at the last inspection clang-format/clang-tidy and compatibility-doc jobs were green, while MSVC and Clang-CL were still running. OpenEra's original contribution policy remains unchanged.
- Belobug source handoff: [PR #9](https://github.com/HelaFaye/Belobug-HUD-Audit-Handoff/pull/9), draft at exact head `2354994d6976a9d70dd30321ea2c22ef25e57a76`. The two runs directly inspected in the authenticated Actions UI, [#50535652005](https://github.com/HelaFaye/Belobug-HUD-Audit-Handoff/actions/runs/50535652005) and [#50536484484](https://github.com/HelaFaye/Belobug-HUD-Audit-Handoff/actions/runs/50536484484), carried the account billing/spending-limit annotation and were blocked before runner allocation. The latest run [#50545221255](https://github.com/HelaFaye/Belobug-HUD-Audit-Handoff/actions/runs/50545221255) on `2354994...` reports all four jobs failed in metadata, with no step summaries or logs; its annotation was not individually verified. Do not assert its exact cause. No source regression has been demonstrated. Keep PR #9 draft until source gates actually execute.

## Engineer 2 active workstream

- Scheduler branch: `feat/async-command-submit-20261219`, created from integration head `1a6170b34add5c65ccaa0e028c467a1f6682b8e7` (not Engineer 1's descriptor branch). Draft [PR #4](https://github.com/HelaFaye/SixEra/pull/4) targets the integration branch.
- Design/source map: `docs/SUBMISSION-PIPELINE-DESIGN.md`, commit `475c7cbc4dfc59520ba13a2c76ca3099bac1badd`. The native baseline is synchronous at list methods and queue Execute/Signal/Wait; the GDK `TaskQueue` is not suitable as a GPU scheduler.
- Initial native primitive now exists in `src/Graphics/SubmissionScheduler.h/.cpp`, registered in Graphics CMake. It bounds outstanding batches and retained bytes, provides parallel preparation, per-instance FIFO sequence submission, an injected pre-submit hook, explicit cancel/failure outcomes, and drain/cancel shutdown. Synthetic tests are registered in `tests/SubmissionSchedulerTests.cpp`.
- Exact VIctory source mapping and GPL-3.0-or-later notices are in the scheduler header/implementation. SixEra requires both batch-count and retained-byte limits rather than transplanting VIctory's dynamically growing chunk/ready queues.
- Scope remains partial: no list method recording/replay yet; no `ConsoleDevice.cpp` changes; no D3D12 queue/fence adapter or fence-safe retirement; Engineer 1's actual descriptor hook signature/lifetime contract is still pending. This is a scheduling primitive, not a finished GPU submit pipeline.
- Earlier exact-head run [#50544744185](https://github.com/HelaFaye/SixEra/actions/runs/50544744185) on pre-fix `be642e...` completed with a clang-format failure (114 diagnostics: 22 in `SubmissionScheduler.cpp`, 2 in `.h`, 90 in `SubmissionSchedulerTests.cpp`), a Clang-CL build failure on two `const std::future::get()` calls, and an MSVC C26432 Core Check failure on `ActiveSchedulerScope`. Compatibility docs passed; tests were skipped after build failures. Corrective commit `e5d39a6` makes the futures non-const and explicitly deletes the scope guard's move operations. It is not yet validated on an exact-head run. Formatter 22.1.8 is not installed in this editing environment and pip installation was blocked by unavailable DNS; do not claim style compliance. Keep PR #4 draft.

## Delegated ownership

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
- SixEra's title-specific work does not relax OpenEra's original clean-room rules. A backport to `HelaFaye/OpenEra` is allowed only after a separate per-change review against its unchanged original `CONTRIBUTING.md`; a compatible licence alone is insufficient. Facts/API behaviour must be grounded in public documentation or observations from titles the contributor owns, and undocumented console layouts must not be copied from VIctory/Belobug or another reverse-engineering project. Until proven compliant, keep SixEra work SixEra-only.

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
3. Engineer 2 develops the submission pipeline on `feat/async-command-submit-20261219`, based on the integration head; synchronize its pre-submit contract with Engineer 1 before common runtime edits.
4. Merge the two new runtime paths only after individual exact-head CI is green and combined descriptor/queue/fence/lifetime tests pass.
5. Keep Belobug PR #9 draft until the GitHub Actions billing/spending-limit block is resolved and source maintainers can run and pass all required source checks.
6. Update the parity matrix for every port. Never equate host CI with GTA VI verification or measured performance.

## Next milestones after these two work packages

1. Unified/physical-memory write guards, alias tracking, shader-write relay/landing and GPU-side copy/fill steps.
2. Texture upload/readback, delayed resource publication, sparse streaming, residency and CPU-visible coherence.
3. Shader SSA/IR, resource tracing, DXIL emission, pipeline and shader cache parity, scan/warm and replay.
4. GTA VI profiles, renderer patches, keyboard/mouse/controller mapping, ray tracing/ambient and external FSR bridge.
5. CLI census/inspect/translate/warm/replay and diagnostics parity.



## Engineer 2 CI follow-up — exact-head evidence

- SixEra PR #4 head: `be642e88e144a2a59ac8452c816088c3bfa8a5f2`; exact-head run [#50544744185](https://github.com/HelaFaye/SixEra/actions/runs/50544744185).
- Formatting job runner: Windows Server 2025, image `windows-2025-vs2026` version `20261213.340.1`; clang-format/clang-tidy package version `22.1.8`.
- `clang-format --dry-run --Werror` returned 114 diagnostics: 22 in `src/Graphics/SubmissionScheduler.cpp`, 2 in `src/Graphics/SubmissionScheduler.h`, and 90 in `tests/SubmissionSchedulerTests.cpp`. The formatting step failed; clang-tidy was skipped.
- Compatibility documentation check passed. MSVC + Core Check and Clang-CL build/test jobs had configured and were building but had not completed at this update.
- The formatter executable is not available in the current editing environment. Do not hand-edit a large style-only diff; run the repository's configured clang-format 22.1.8 on the three files, commit its output, and rerun exact-head CI.

## OpenEra backport gate

The unchanged original `HelaFaye/OpenEra/CONTRIBUTING.md` is authoritative. SixEra changes remain SixEra-only unless a separate, per-change review proves full compliance with that document. A compatible licence alone is insufficient; public documentation or runtime observations from titles the contributor owns must ground every structure, constant and API behaviour; undocumented console layouts learned from VIctory/Belobug or other reverse-engineering projects are ineligible. All applicable OpenEra compiler, test, clang-tidy and documentation gates must pass before proposing any backport. If compliance is uncertain, do not backport.


## Compiler diagnostic and corrective-fix record

The previous PR #4 head `be642e88e144a2a59ac8452c816088c3bfa8a5f2` produced exact diagnostics in run [#50544744185](https://github.com/HelaFaye/SixEra/actions/runs/50544744185):

- Clang-CL build failed in `tests/SubmissionSchedulerTests.cpp` at lines 120 and 248. Both declarations made `secondTicketFuture` const, but `std::future::get()` is non-const.
- MSVC + Core Check failed in `src/Graphics/SubmissionScheduler.cpp` at `ActiveSchedulerScope`: C26432 requires the remaining default special-member operations to be explicitly defined or deleted when copy/destructor operations are user-declared.
- The same pre-fix code was still under test in docs-only head `da88a76...`, run [#50545144978](https://github.com/HelaFaye/SixEra/actions/runs/50545144978); it again failed clang-format and Clang-CL on the const futures. That run was not a validation of the subsequent fix.
- Corrective implementation commit [`e5d39a6`](https://github.com/HelaFaye/SixEra/commit/e5d39a69463e37a0e0e272227d1af729153fea5e) adds deleted move constructor/assignment declarations to `ActiveSchedulerScope` and changes both `secondTicketFuture` declarations to non-const `auto`. It changes no scheduler design or descriptor code.
- No exact-head Windows CI result for `e5d39a6...` was available at this update. The formatter diagnostics remain unresolved. The formatter executable is unavailable locally; the format-only correction must use clang-format 22.1.8 on the affected files, then rerun exact-head CI before PR #4 can be considered validated.





## Current scheduler PR #4 verification — 2026-12-19

- PR #4 is open and draft at `5e70db35c12c6463ae8ec613c0e1366499e8eb5f`, targeting `integration/victory-full-port-20261219`; GitHub's PR base SHA remains `1a6170b34add5c65ccaa0e028c467a1f6682b8e7`.
- The current scheduler head has zero GitHub check runs, zero commit statuses and zero `pull_request` workflow runs. Compiler-fix commit `e5d39a69463e37a0e0e272227d1af729153fea5e` also has no workflow run. Latest scheduler run [#50545144978](https://github.com/HelaFaye/SixEra/actions/runs/50545144978) tested older pre-fix `da88a76...`, not the compiler fix; both build jobs and clang-format failed, compatibility docs passed, and tests/clang-tidy were skipped.
- The earlier 114 clang-format 22.1.8 diagnostics across `SubmissionScheduler.cpp`, `SubmissionScheduler.h` and `SubmissionSchedulerTests.cpp` remain unresolved on an exact code-fix head. The compiler fix in `e5d39a6` remains unverified.
- The CI workflow exists on the integration branch but not default `main` (which contains only `sixera-bootstrap.yml` under `.github/workflows`); no workflow-dispatch API operation is available. No changes were made to `main`.
- The scheduler branch is diverged 30 ahead / 4 behind current integration and PR merge state is dirty because of overlapping documentation. No merge/rebase occurred.
- Keep PR #4 draft. Do not claim code validation, descriptor lease integration, D3D12 queue/fence completion, or runtime qualification.



## Integration-base drift — 2026-12-19

- Current integration branch tip at verification: `850feb78a28d5797f44b385c60a176d12ee551c8`. Scheduler branch head at verification: `6a2bdc5aaa29704bc3eb007f0646ad114d5385cb`.
- GitHub compare reports the scheduler branch as 31 commits ahead and 4 behind, diverged from the integration branch; merge base remains `1a6170b34add5c65ccaa0e028c467a1f6682b8e7`.
- The four integration-only commits are `07a92864f54676f79bae5adea4b841101d63ef4d`, `5eb73df235ac671844b6dc9af877a95b5f93ee94`, `abac7551f418684f3cabdb7b4ac4044a3cd15ce6`, and `850feb78a28d5797f44b385c60a176d12ee551c8`. Their changes are docs/policy/handoff updates; no scheduler C++ or scheduler test source file appears in those integration-only commits.
- Overlapping docs include Engineer 2's handoff, porting plan, progress, parity matrix and porting decisions. The integration branch also updates Engineer 1's handoff, `AGENTS.md`, and `docs/ENGINE-INTEGRATION.md`. The exact dirty/conflict hunks have not been individually reconciled.
- GitHub reports PR #4 `mergeable_state=dirty`. No merge, rebase, reset, force update or overwrite was performed. Keep both engineering branches intact and explicitly reconcile shared docs before integrating; do not overwrite the newer descriptor lease/fence requirements.
- PR #4 stays draft and has no exact-head CI. Base synchronization and documentation work do not validate the scheduler implementation.


## Engineer 1 descriptor implementation — current interface and exact-head CI

Engineer 1's draft [PR #5](https://github.com/HelaFaye/SixEra/pull/5) currently points to `79a7aea715012f7a8f457c52d6bcab4150ddc906` on `feat/descriptor-mirror-runtime-20261219`, based on PR #3 head `3495633fc40acd235141db044571499626d8696d`. GitHub reports the PR mergeable/clean at the latest check, but it remains draft.

### What the current PR now wires

The current PR adds `DescriptorHeapTracker` and native integration in `src/Graphics/ConsoleDevice.cpp`:
- descriptor heap creation registers tracker state and CPU-handle ranges; a shared lifetime owner retains the native descriptor heap and translated title allocation;
- `DescriptorRanges::Locate` maps recognized CPU descriptor handles to heap/slot identities, checking increment alignment and backed range;
- `TrackDescriptorWrite` now accepts a native-operation callback and routes tracked descriptor writes through `DescriptorHeapTracker::WriteWith`, so the native D3D12 write and tracker publication occur under the same exclusive access transaction;
- selected writes are hooked for RTV, SRV, UAV, DSV, sampler and address-based SRV; the RTV/DSV native write and `ViewTargets::Set` are performed inside that callback;
- `CopyDescriptorsSimple` now validates source/destination heap type, increment, visibility and bounds, executes native copy through `CopyFromWith`, and copies `ViewTargets` metadata through `ViewTargets::CopyRange`;
- heap teardown closes tracker writes and removes the CPU-handle range; leases retain heap and resource references.

### Remaining integration gaps / review points

- A source scan of current `ConsoleDevice.cpp` finds no call to `DescriptorHeapTracker::Acquire`. The move-only `DescriptorSubmissionLease` exists but is not yet attached to command-list submission.
- `DeviceCopyDescriptors` (the general multi-range API) still has no tracker call. Only `DeviceCopyDescriptorsSimple` is wired to `CopyFromWith`.
- There is no `DeviceCreateConstantBufferView` shim mapping; CBV coverage remains unimplemented and must be audited rather than guessed.
- The current map resolves CPU handles only. GPU handle/root-table range capture, root-signature range/volatility interpretation, command-list binding snapshots, draw/dispatch lease acquisition and queue/fence retirement are not implemented.
- `Acquire(std::span<const uint32_t>)` accepts explicit slot indices. Complete batch coverage requires a resolver that derives every referenced slot from recorded command lists and root-signature semantics.
- `Locate` returns `nullopt` both for handles outside tracked ranges and for unaligned/unbacked handles within a tracked title range. `DesktopHandle` currently logs an off-increment handle but still returns a computed native handle; `TrackDescriptorWrite` forwards the native callback when `Locate` returns `nullopt`. Confirm that malformed handles inside tracked ranges cannot be mistaken for legitimate external handles and forwarded; this is an open fail-closed review item.
- This is meaningful partial native heap/write/simple-copy tracking, not complete descriptor mirroring or fence-safe runtime integration.

### Current PR #5 CI

Exact-head run [#50547745952](https://github.com/HelaFaye/SixEra/actions/runs/50547745952) is running on `79a7aea...`:
- Compatibility docs: passed.
- MSVC + Core Check: in progress.
- Clang-CL: in progress.
- clang-format / clang-tidy: in progress; no result yet.

Predecessor run [#50547672770](https://github.com/HelaFaye/SixEra/actions/runs/50547672770) on `1ef5aba...` passed compatibility docs but failed clang-format; Clang-CL was cancelled after the branch advanced and MSVC was still running. Run [#50547525489](https://github.com/HelaFaye/SixEra/actions/runs/50547525489) on `67e82fc...` passed clang-format and compatibility docs, but clang-tidy and Clang-CL were cancelled after another branch update. The newer `79a7aea` simple-copy integration is the current validation target; do not reuse predecessor status as current-head evidence.

The superseded run [#50546912493](https://github.com/HelaFaye/SixEra/actions/runs/50546912493) on `0a89918...` failed MSVC C26446 on unchecked `prepared[offset]` indexing in `DescriptorHeapTracker.cpp`. The current branch subsequently replaced that indexed publication loop with iterator-based access, but the new exact-head MSVC result must pass before calling the warning resolved.

### Scheduler / descriptor adapter contract

1. The scheduler is instantiated per native D3D12 queue; its sequence orders batches on that queue only. Cross-queue dependencies require explicit external fence coordination.
2. `BeforeSubmit` runs once on the ordered submitter immediately before `Submit`. Use it to resolve/validate the exact descriptor slot set for the batch and acquire/merge required move-only leases. Until root-table/slot resolution is implemented, explicit slot acquisition does not cover every GPU descriptor reference.
3. Because callbacks are stored as `std::function<void()>`, keep move-only lease state in a copyable shared holder. `BeforeSubmit` fills that state; `Submit` consumes/transfers the lease.
4. `Submit` must transfer heap/resource ownership to a queue/fence retirement manager before it returns. `SubmissionScheduler::Wait` reports CPU callback completion, not GPU completion.
5. Scheduler admission bytes are released as soon as the CPU submit callback returns. They do not bound fence-pending GPU resources. The retirement manager needs its own count/byte budget and backpressure until every associated queue fence completes.
6. The scheduler invokes `Cancel` after preparation/pre-submit failure and also when `Submit` throws. Therefore `Submit` may throw only when it is certain no queue operation was enqueued. If execution may have reached the queue but a subsequent fence signal fails, quarantine the lease/resources until device-removal/teardown proves safety; do not let `Cancel` release them.
7. On pre-submit acquisition failure, throw before queue execution so `Cancel` may release an unsubmitted lease. After successful execution, associate the lease with its queue's signalled fence value and retire only after completion.
8. Before shared runtime edits, agree on the lease holder, slot resolver, queue/fence retirement owner, multi-queue lifetime policy, failure/quarantine state and shutdown behavior. Keep the scheduler and descriptor branches separate; do not edit Engineer 1's branch.
