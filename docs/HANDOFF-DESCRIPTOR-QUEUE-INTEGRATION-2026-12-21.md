# Descriptor and queue integration handoff

Last updated: 2026-12-22
Integrated PR: [#11](https://github.com/HelaFaye/SixEra/pull/11)
Integration branch: integration/victory-full-port-20261219
PR #11 merge commit: cd40c225a92d5fb6452798c247dd631b4156804f

## Integrated implementation and validation

PR #11 combines the descriptor-runtime and queue-retirement workstreams on the SixEra integration line. Exact-head CI run [#51038716094](https://github.com/HelaFaye/SixEra/actions/runs/51038716094) passed all four required jobs on bef71a60c63e2c0957de52f45ecb3cc1b1236742 (the exact commit is the PR #11 branch head):

- MSVC + C++ Core Check build and tests;
- Clang-CL build and tests;
- clang-format and clang-tidy;
- compatibility documentation.

The PR was merged using a merge commit, not squash, so the source component history is preserved. PR #11 integrated descriptor leases with the queue-retirement foundation.

The queue path synchronously prepares a descriptor lease for every submitted stand-in list, merges them all-or-none, and rejects a batch before native execution if any lease cannot be prepared. The merged move-only lease and command-recorder captures share the same queue-local retirement ticket. The exact admitted lease is revalidated immediately before native Execute. Successful same-queue completion signaling commits captures for fence retirement; failed/uncertain signaling and teardown quarantine them.

The queue's internal Present path serializes its direct Execute/Present/Signal sequence with title Execute/Wait/Signal on the same queue. The bounded SubmissionScheduler is not wired into this synchronous adapter; do not claim asynchronous preparation or parallel submission.

This is host/synthetic validation only, not Windows D3D12 device qualification, GTA VI validation, MI50/Orange Pi validation or performance evidence.

## Source inputs

- Descriptor-runtime source component: [PR #5](https://github.com/HelaFaye/SixEra/pull/5), branch feat/descriptor-mirror-runtime-20261219, exact head at integration time bc09bca77583ccc173b1b1d23dbddab2538ff29b.
- Queue-retirement source component: [PR #10](https://github.com/HelaFaye/SixEra/pull/10), branch feat/queue-fence-retirement-stage3-20261220, exact head 936065703ddaec6b3edacb6bd1e7ea101e48efd1.
- Combined integration: [PR #11](https://github.com/HelaFaye/SixEra/pull/11), merged as cd40c225a92d5fb6452798c247dd631b4156804f.
- PresentX follow-up: [PR #12](https://github.com/HelaFaye/SixEra/pull/12), head 3ae3aca029c393c59d7392efae1939abb160bdc2; separate, draft and policy-blocked.

The private VIctory submodule remains pinned at 8f27949d74de1da2caf8aa597fdcd328b85ea906. Do not update that pin as part of this work.

## Required ownership sequence now in the integration branch

1. At synchronous queue admission, prepare one lease from each submitted list's bound descriptor tables and merge those leases as one batch. Do not wait until asynchronous BeforeSubmit to acquire the first lease.
2. Retain the exact admitted lease with every recorder/resource capture through the queue-local retirement ticket. Reserve storage before native execution.
3. Revalidate that same lease immediately before native ExecuteCommandLists; never substitute a newer snapshot.
4. If admission, merge or validation fails, reject the complete native batch and skip the post-execute CPU-write mirror loop.
5. After execution, associate the batch owner with a successful completion signal from that same queue. Retire only when its completion point is observed.
6. Keep independent references for every queue that may access the descriptor/resource version.
7. Quarantine after a signal failure, device removal or uncertain teardown whenever execution may have reached the GPU.

## Remaining prerequisites before texture implementation

### A. Bounded retained-memory accounting

The current 64 MiB CommandRecordingBudget is charged for command-recorder command/capture storage. It does not currently charge DescriptorSubmissionLease's retained heap/slot/pin/per-slot resource-reference vector storage. CommandRecordingRetirement::Prepare reserves a vector entry before Execute, but it does not impose a byte or in-flight count cap on retained queue entries.

Before the streamed-texture runtime is implemented:

- add overflow-safe retained-byte accounting for DescriptorSubmissionLease, including each slot snapshot's resource-reference vector capacity;
- reserve the retained bytes against a shared device/queue budget before native Execute;
- release that reservation only when the associated queue-retirement entry is truly retired;
- keep the reservation charged if a submitted capture is quarantined;
- bound queue ticket metadata/in-flight entry count;
- test budget exhaustion, pre-submit rollback, fence-completion release and uncertain-signal quarantine.

Do not equate vector reserve with a memory budget. Do not release a charge merely because Execute returned; the resource/lease owner remains live until its fence has completed or it is safely quarantined.

### B. Queue completion token

The current RetireCompletedQueueCaptures path can release completed entries but does not expose an individual completion token to a higher-level texture manager. Texture publication must be based on observed completion, not on Execute return, marker submission or a resource-capture destructor.

Before streaming code:
- define a completion token containing queue identity and a same-queue marker value;
- provide a query/notification path for a specific token;
- process notifications outside CommandRecordingRetirement's internal mutex to avoid callback reentrancy/deadlock;
- keep the first milestone single-queue; multi-queue completion requires a completion point for every queue that may access the version.

## Other descriptor limitations (still tracked)

- The tracker does not materialize/populate arbitrary opaque desktop descriptor bytes for raw title CPU writes.
- Windows write-watch is page-granular invalidation, not write protection; it cannot make the final pre-submit poll atomic against a racing raw CPU write.
- Root-signature DATA_VOLATILE, DATA_STATIC_WHILE_SET_AT_EXECUTE and DATA_STATIC resource-data promises remain open.
- Direct heap indexing and unsupported/unparsed root-signature semantics remain fail-closed.
- The SubmissionScheduler remains a separate tested primitive rather than being wired into this native adapter.
- Add Windows D3D12 integration tests for real write-watch allocations, raw-write races, queue/fence completion, multi-queue use, failed signals, device removal and teardown.

## PresentX follow-up and provenance gate

PR #12 is retargeted directly to integration/victory-full-port-20261219 after PR #11 merged. Its exact-head run [#50890157582](https://github.com/HelaFaye/SixEra/actions/runs/50890157582) passed all four host gates.

Do not merge PR #12 yet. Its original evidence bundle cites a Microsoft Xbox GDK sample and the Wine Scarlett reverse-engineering parity harness. SixEra inherits the prohibition on GDK samples and on using another reverse-engineering project's undocumented ABI/layout as implementation evidence. The PR needs a separate, independently admissible provenance basis before merge. The Ebiten Apache-2.0 binding is only a possible reference; its origin and admissibility must be established without relying on the excluded sample or RE harness. Green synthetic CI does not settle ABI provenance. No Windows D3D12 runtime or title verification is present.

PR #12 is not a prerequisite for the first streamed-texture state-model phase. Do not use its unresolved PresentX ABI as a dependency.

## Next milestone — PengVIn-informed streamed-texture lifetime

Design RFC: [PR #17](https://github.com/HelaFaye/SixEra/pull/17), docs/STREAMED-TEXTURE-LIFETIME-DESIGN.md on branch design/streamed-texture-lifetime-20261222.

Reference snapshot: HelaFaye/PengVin commit 2aba0df3a036603e61fdfbdd8408781f5c2bd4c9. Relevant research-only sources:
- crates/pengvin-gpu/src/d3d12x/streamed_textures.rs;
- crates/pengvin-gpu/src/d3d12x/streamed_textures/{buffers,handles,kept,spare}.rs;
- crates/pengvin-gpu/src/d3d12x/host_textures/{staging,send}.rs;
- crates/pengvin-gpu/src/d3d12x/streamed.rs;
- crates/pengvin-vk/src/residency.rs.

The RFC is design-only: no texture runtime implementation has started. It proposes generation-safe handles, ordered changes, exact byte coverage, immutable resource versions, queue-fence completion, descriptor publication, cancellation/quarantine and measured budgets. It deliberately does not transplant the Rust workspace or Vulkan residency implementation.

Implementation order:
1. Close bounded retained-memory accounting and in-flight ticket metadata.
2. Expose a per-ticket queue completion token/notification.
3. Validate the supported TextureLayout × D3D12 copy-footprint combinations.
4. Implement the pure generation/coverage state model with synthetic tests.
5. Add bounded staging, D3D12 uploads, completion, descriptor publication and safe retirement.
6. Defer cache/LRU/block-pool optimization until baseline correctness and measured need are established.

