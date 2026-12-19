# SixEra porting progress

Last updated: 2026-12-19 (segmented descriptor-copy review and exact-head CI)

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

- PR #4 remains open and draft at branch head `b6503893d8a970abf6758eef35775af42ab96963`, targeting `integration/victory-full-port-20261219`; GitHub's recorded PR base SHA is `1a6170b34add5c65ccaa0e028c467a1f6682b8e7`.
- Exact-head API checks for `b6503893d8a970abf6758eef35775af42ab96963` show zero check runs, zero commit statuses and zero `pull_request` workflow runs. The documentation commits do not validate the scheduler implementation.
- The latest available scheduler workflow remains [#50545144978](https://github.com/HelaFaye/SixEra/actions/runs/50545144978) on older pre-fix head `da88a76febbb8ea1abee1a3c04fb2a804dcdf68c`, not the compiler fix `e5d39a6`. That run failed MSVC + Core Check, Clang-CL and clang-format; compatibility documentation passed; tests and clang-tidy were skipped. The exact original build defects and 114 clang-format diagnostics are recorded above.
- Compiler-fix commit `e5d39a69463e37a0e0e272227d1af729153fea5e` remains without an exact-head workflow run. No clang-format 22.1.8 pass has been recorded for the scheduler files.
- The workflow `.github/workflows/ci.yml` exists on the integration branch but not default `main`, whose workflow directory contains only `sixera-bootstrap.yml`. The available GitHub integration exposes no workflow-dispatch action. No change was made to `main`.
- The current integration tip is `850feb78a28d5797f44b385c60a176d12ee551c8`. The scheduler branch is diverged 32 commits ahead / 4 behind, with merge base `1a6170b34add5c65ccaa0e028c467a1f6682b8e7`; GitHub reports `mergeable_state=dirty`. The four integration-side commits are documentation/policy/handoff changes that overlap Engineer 2 docs; no scheduler implementation file appears in that integration-only change set.
- No merge, rebase, reset, force update or overwrite was performed. Preserve both engineer branches and reconcile the overlapping documents deliberately before integration.
- Keep PR #4 draft. The scheduler remains an isolated bounded-preparation/FIFO-submit primitive; no descriptor lease wiring, D3D12 queue/fence retirement, per-list record/replay or runtime qualification is claimed.


## Integration-base drift — 2026-12-19

- Integration branch tip at verification: `850feb78a28d5797f44b385c60a176d12ee551c8`. Scheduler branch tip: `b6503893d8a970abf6758eef35775af42ab96963`.
- GitHub compare reports the scheduler branch diverged 32 commits ahead and 4 behind; merge base remains `1a6170b34add5c65ccaa0e028c467a1f6682b8e7`.
- The four integration-only commits are `07a92864f54676f79bae5adea4b841101d63ef4d`, `5eb73df235ac671844b6dc9af877a95b5f93ee94`, `abac7551f418684f3cabdb7b4ac4044a3cd15ce6`, and `850feb78a28d5797f44b385c60a176d12ee551c8`. They update docs/policy/handoffs; no scheduler C++ or scheduler test source file is in their integration-only diff.
- Overlapping documents include the Engineer 2 handoff, porting plan, progress log, parity matrix and porting decisions. The integration branch also updates `AGENTS.md`, `docs/ENGINE-INTEGRATION.md` and Engineer 1's descriptor handoff.
- GitHub reports PR #4 `mergeable_state=dirty`. No merge, rebase, reset, force update or overwrite was performed. Shared documentation needs a deliberate three-way reconciliation while preserving Engineer 1's current descriptor/fence requirements.
- PR #4 stays draft and unvalidated at exact head.


## Engineer 1 descriptor implementation — current interface and exact-head CI

Engineer 1's draft [PR #5](https://github.com/HelaFaye/SixEra/pull/5) is at `0af01708e4f287670c9f9c8b13f03a358cd6b84d` on `feat/descriptor-mirror-runtime-20261219`, based on PR #3 head `3495633fc40acd235141db044571499626d8696d`. GitHub reports the PR open, draft, and mergeable with state `unstable`.

### Current implementation coverage

- Descriptor heap creation registers tracked heap state and CPU-handle ranges; shared ownership retains the native heap and title allocation.
- `DescriptorRanges::Locate` maps valid CPU handles to heap/slot identities. The later fail-closed change adds an `Owner` lookup so a malformed handle inside a tracked heap is not mistaken for an external handle; affected tracked heaps are poisoned and writes/copies are rejected.
- Selected RTV, SRV, UAV, DSV, sampler and address-based SRV writes execute the native operation inside `DescriptorHeapTracker::WriteWith`, then publish generation/resource metadata under the tracker access lock.
- `CopyDescriptorsSimple` uses `CopyFromWith` for tracked source/destination slots and propagates `ViewTargets` metadata.
- The general multi-range `DeviceCopyDescriptors` path expands source/destination ranges to per-slot `DescriptorCopySlot` mappings and uses `DescriptorHeapTracker::CopyBatchWith` when all participating slots are tracked. It supports differently segmented ranges with equal totals, multiple heaps, and CPU-copy rules: same descriptor heap type, non-shader-visible source heaps, and shader-visible or non-shader-visible destinations. The tracker locks participating heaps in canonical pointer order, rejects overlapping source/destination slots and repeated destinations, performs the native copy only after validation, and publishes copied slot/resource metadata as one transaction.
- Commit `0af0170` adds tests for multi-heap batch publication and rejection of overlap/repeated destinations before invoking the native-copy callback.

Microsoft's CPU-timeline copy contract confirms that source and destination totals must match but range segmentation need not, multiple heaps may participate, source heaps must be non-shader-visible, and destinations may be shader-visible or not: [Copying Descriptors](https://learn.microsoft.com/en-us/windows/win32/direct3d12/copying-descriptors).

### Remaining integration / acceptance gaps

- Current `ConsoleDevice.cpp` still has no `DescriptorHeapTracker::Acquire` call. The move-only `DescriptorSubmissionLease` exists, but command-list execution does not yet acquire/attach it.
- No `DeviceCreateConstantBufferView` shim was found; CBV descriptor-write coverage remains a required audit item.
- GPU descriptor handle/root-table range capture, root-signature range/volatility interpretation, command-list binding snapshots, draw/dispatch lease acquisition and queue/fence retirement remain unimplemented.
- `Acquire(std::span<const uint32_t>)` accepts explicit slots only. A correct slot resolver must derive the complete referenced set from recorded command lists and root-signature semantics before leases can claim full GPU descriptor coverage.
- The new `CopyBatchWith` tests cover one multi-heap success and overlap/duplicate-destination rejection. Add negative tests for bounds/type/source-visibility failures, no partial destination publication when a later mapping is invalid, and opposing concurrent copies to exercise canonical multi-heap lock ordering.
- The implementation is partial native heap/write/copy tracking, not complete descriptor mirroring or fence-safe runtime integration.

### Current PR #5 exact-head CI

Exact-head run [#50548150278](https://github.com/HelaFaye/SixEra/actions/runs/50548150278) targets `0af01708e4f287670c9f9c8b13f03a358cd6b84d` and completed with overall failure:
- Compatibility docs passed.
- MSVC + Core Check failed to build; tests were skipped.
- Clang-CL failed to build; tests were skipped.
- clang-format failed; clang-tidy was skipped.

Both compiler jobs report these source errors in `src/Graphics/DescriptorHeapTracker.cpp`:
- line 323: `D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE` is undeclared (MSVC C2065 / Clang undeclared identifier);
- line 395: `std::span<const DescriptorCopySlot>` has no `.at()` member (MSVC C2039 / Clang member-not-found; MSVC also reports follow-on C2530);
- line 397: const `snapshot.Resources` cannot bind to the mutable vector rvalue reference expected by `Publish` (MSVC C2664 / Clang const-qualification error).

The exact-head formatter job reports violations in `ConsoleDevice.cpp` (lines 235–237, 711, 2352, 2378–2379, 2540, 2610, 2645, 2693, 2725–2727, 2747, 3565, 4323–4328), `DescriptorHeapTracker.cpp` (213, 288, 320–321, 363), `DescriptorHeapTracker.h` (145), and `DescriptorHeapTrackerTests.cpp` (233). The previous C++ and formatter blockers are exact-head failures, not merely inherited predictions. Fix them, rerun, and preserve the resulting exact SHA as evidence.

The prior run on `c4fa6f0` exposed the same three compiler defects before the branch advanced; the current `0af0170` run independently confirms them. Earlier C26446 on `prepared[offset]` was addressed by a later iterator-based publication loop and is not the current failure.

### Scheduler / descriptor adapter contract

1. The scheduler is instantiated per native D3D12 queue; its sequence orders batches on that queue only. Cross-queue dependencies require explicit external fence coordination.
2. `BeforeSubmit` runs once on the ordered submitter immediately before `Submit`. Resolve/validate the exact descriptor slot set and acquire/merge move-only leases there. Explicit slot acquisition without root-table/slot resolution does not cover every GPU descriptor reference.
3. Because scheduler callbacks are stored as `std::function<void()>`, retain move-only lease state in a copyable shared holder.
4. `Submit` must transfer heap/resource ownership to a queue/fence retirement manager before returning. `SubmissionScheduler::Wait` reports CPU callback completion, not GPU completion.
5. Scheduler admission bytes release at CPU callback return. Add a separate fence-pending count/byte budget until every required queue fence completes.
6. Scheduler `Cancel` is invoked after pre-submit failure and if `Submit` throws. `Submit` may throw only if no queue operation was enqueued. If execution may have reached the queue but a subsequent fence signal fails, quarantine the lease/resources until device-removal/teardown proves safety.
7. On pre-submit lease failure, throw before queue execution so an unsubmitted lease can be cancelled. After successful execution, associate the lease with its queue's signal value and retire only after completion.
8. Agree on lease holder, slot resolver, queue/fence retirement owner, multi-queue lifetime policy, quarantine state and shutdown behaviour before shared runtime edits. Keep Engineer 1 and Engineer 2 implementation branches separate.
