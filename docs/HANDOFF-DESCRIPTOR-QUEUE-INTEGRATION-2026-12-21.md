# Descriptor and queue integration handoff

Last updated: 2026-12-22
Integration candidate: [PR #11](https://github.com/HelaFaye/SixEra/pull/11)
Branch: `integration/descriptor-queue-batch-20261221`
Exact head before this handoff update: `2401bdc2cbac63e07864466d71ec66a9fb55dbca`

## Current implementation and validation

PR #11 combines the descriptor-runtime and queue-retirement workstreams on the SixEra integration line. The exact-head CI run [#50881007266](https://github.com/HelaFaye/SixEra/actions/runs/50881007266) passed all four required jobs on `2401bdc2cbac63e07864466d71ec66a9fb55dbca`:

- MSVC + C++ Core Check build and tests;
- Clang-CL build and tests;
- clang-format and clang-tidy;
- compatibility documentation.

The combined queue path synchronously prepares a descriptor lease for every submitted stand-in list, merges them all-or-none, and rejects a batch before native execution if any lease cannot be prepared. The merged move-only lease and command-recorder captures share the same queue-local retirement ticket. The exact admitted lease is revalidated immediately before native Execute. Successful same-queue completion signaling commits the captures for fence retirement; failed/uncertain signaling and teardown quarantine them.

The queue's internal Present path serializes its direct Execute/Present/Signal sequence with title Execute/Wait/Signal on the same queue. The bounded `SubmissionScheduler` is not wired into this synchronous adapter; do not claim asynchronous preparation or parallel submission.

## Source inputs

- Descriptor-runtime source component: [PR #5](https://github.com/HelaFaye/SixEra/pull/5), branch `feat/descriptor-mirror-runtime-20261219`, exact head at integration time `bc09bca77583ccc173b1b1d23dbddab2538ff29b`.
- Queue-retirement source component: [PR #10](https://github.com/HelaFaye/SixEra/pull/10), branch `feat/queue-fence-retirement-stage3-20261220`, exact head `936065703ddaec6b3edacb6bd1e7ea101e48efd1`.
- Combined integration: [PR #11](https://github.com/HelaFaye/SixEra/pull/11), head `2401bdc2cbac63e07864466d71ec66a9fb55dbca`.
- Stacked PresentX follow-up: [PR #12](https://github.com/HelaFaye/SixEra/pull/12), head `3ae3aca029c393c59d7392efae1939abb160bdc2`; separate and not included in PR #11.

The private VIctory submodule remains pinned at `8f27949d74de1da2caf8aa597fdcd328b85ea906`. Do not update that pin as part of this work.

## Required ownership sequence

1. At synchronous queue admission, prepare one lease from each submitted list's bound descriptor tables and merge those leases as one batch. Do not wait until asynchronous `BeforeSubmit` to acquire the first lease.
2. Retain the exact admitted lease with every recorder/resource capture through the queue-local retirement ticket. Reserve storage before native execution.
3. Revalidate that same lease immediately before native `ExecuteCommandLists`; never substitute a newer snapshot.
4. If admission, merge or validation fails, reject the complete native batch and skip the post-execute CPU-write mirror loop.
5. After execution, associate the batch owner with a successful completion signal from that same queue. Retire only when its completion point is observed.
6. Keep independent references for every queue that may access the descriptor/resource version.
7. Quarantine after a signal failure, device removal or uncertain teardown whenever execution may have reached the GPU.

## Remaining descriptor and queue limitations

- Descriptor snapshot/resource retention still needs an explicit bounded retained-memory budget.
- The tracker does not materialize/populate arbitrary opaque desktop descriptor bytes for raw title CPU writes.
- Windows write-watch is page-granular invalidation, not write protection; it cannot make the final pre-submit poll atomic against a racing raw CPU write.
- Root-signature `DATA_VOLATILE`, `DATA_STATIC_WHILE_SET_AT_EXECUTE` and `DATA_STATIC` resource-data promises remain open.
- Direct heap indexing and unsupported/unparsed root-signature semantics remain fail-closed.
- The `SubmissionScheduler` remains a separate tested primitive rather than being wired into this native adapter.
- Add Windows D3D12 integration tests for real write-watch allocations, raw-write races, queue/fence completion, multi-queue use, failed signals, device removal and teardown.

The PR #11 CI pass is host compiler/synthetic-test evidence only. No Windows D3D12 runtime, real GPU, GTA VI title, MI50, Orange Pi or performance qualification is claimed.

## PresentX follow-up and provenance gate

PR #12 separately updates the PresentX slot ABI and retains the selected source resource until its own queue/fence completion. Its exact-head CI [#50890157582](https://github.com/HelaFaye/SixEra/actions/runs/50890157582) passed all four host gates.

Do not merge PR #12 yet. Its current evidence file cites a Microsoft Xbox GDK sample and the Wine Scarlett reverse-engineering parity harness. SixEra inherits the prohibition on GDK samples and on using another reverse-engineering project's undocumented ABI/layout as implementation evidence. The PR needs an explicit source-policy review and an independently admissible provenance basis before merge. The Ebiten Apache-2.0 binding is a possible compatible open-source reference, but its origin and admissibility must be documented without relying on the excluded sample or RE harness. Green synthetic CI does not settle the ABI provenance issue. Windows D3D12 runtime and title verification also remain absent.

## Next milestone: streamed-texture lifetime state machine

The next substantial PengVIn-informed SixEra task is gated on merging and stabilizing PR #11, not on PR #12. The reference snapshot is `HelaFaye/PengVin` commit `2aba0df3a036603e61fdfbdd8408781f5c2bd4c9`. Read as design reference:

- `crates/pengvin-gpu/src/d3d12x/streamed_textures.rs`;
- `crates/pengvin-gpu/src/d3d12x/streamed_textures/{buffers,handles,kept,spare}.rs`;
- `crates/pengvin-gpu/src/d3d12x/streamed.rs`;
- `crates/pengvin-vk/src/residency.rs`.

Do not transplant the Rust workspace or import RDNA4/AVX2 thresholds. The SixEra implementation must compose with the queue/descriptor lease and queue-fence contracts above. Its acceptance tests should cover generation-safe handle reuse; partial read/upload coverage; upload/copy completion versus publication; cancellation and failed transfers; descriptor/resource references held across all relevant fences; multi-queue retention; quarantine after uncertain submission; independent host-retained and device-resident accounting; budget-driven eviction; and safe reuse only after retirement. No texture-state implementation has started in this PR.

## Integration and merge order

1. Finish review of PR #11's exact-head code/documentation, then merge it into `integration/victory-full-port-20261219` with its merge commit/history preserved.
2. Retarget PR #12 independently after PR #11 lands; keep it draft until the PresentX provenance gate is resolved.
3. Reconcile the queue/descriptor limitations above on the integration base.
4. Begin the streamed-texture state machine only after that integration base is stable and the remaining ownership assumptions are documented.

