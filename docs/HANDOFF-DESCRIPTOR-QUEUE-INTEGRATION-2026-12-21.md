# Descriptor and queue integration handoff

Date: 2026-12-21
Branch: `integration/descriptor-queue-batch-20261221`
Base integration tip: `18526081d4600b3cce4c10b0a47a6e5fccb02d6a`

## Source inputs and CI state

- Engineer 1 descriptor PR #5: `6c57ef6099a156b5f1913c80af0e006e6fc0c021`; exact-head CI [#50877718353](https://github.com/HelaFaye/SixEra/actions/runs/50877718353) pending.
- Engineer 2 queue-retirement PR #10: `936065703ddaec6b3edacb6bd1e7ea101e48efd1`; exact-head CI [#50853220862](https://github.com/HelaFaye/SixEra/actions/runs/50853220862) passed 4/4.
- Belobug source-only CI: [#50851850800](https://github.com/HelaFaye/vicerpf/actions/runs/50851850800) passed on private source SHA `48bac6e6623726f166e65289749262c20de6e720`. Bundle-specific smoke was intentionally skipped.

## Merge method and result

The descriptor and queue branches share source ancestor `31f2e3d2ff592c2aa7f908fce230319b1fdadfe1`. The `ConsoleDevice.cpp` versions were merged three-way against that exact ancestor: descriptor contributed 71 hunks and queue contributed 84; the line-level merge detected zero overlapping hunks. The result retains both sides' edits. CMake registration was combined so the graphics library includes descriptor tracker, command recorder and submission scheduler sources, and the test executable includes all three corresponding test suites.

The tree is based on integration tip `18526081d4600b3cce4c10b0a47a6e5fccb02d6a`, preserving the integration-line documentation and history. The commit is intended to have the integration tip as first parent and the two engineering heads as additional parents. The original PR branches are not changed.

## Descriptor lease API now available

The descriptor branch exposes:
- `DescriptorSubmissionLease::ValidateForSubmit()`, checking retained heap state, admitted slot generation, validity and active-pin accounting under canonical shared-lock order.
- `DescriptorSubmissionLease::Heaps()`, exposing the tracked heaps retained by that exact lease.
- `ValidateDescriptorSubmissionLease(const DescriptorSubmissionLease&)`, which polls write-watch across the lease's heaps and validates the same lease, without reacquiring a new snapshot.

The lease's pin retains generation alongside heap and slot. Merge sorts/deduplicates heap owners while preserving per-acquisition pin multiplicity. Tests cover validation success, pinned invalidation, heap close, multi-heap validation and merged pins.

## Remaining blocking engineering work

The queue-retirement code currently retains only `CommandRecorder` segments. It does not yet consume the real `DescriptorSubmissionLease`. The next implementation must:

1. Acquire every per-list descriptor lease synchronously at queue admission, before returning to the title and before asynchronous preparation.
2. Reject the whole submission if any list's lease cannot be acquired or the leases cannot be merged; no partial command-list execution.
3. Move the admitted leases and recorder captures into one move-only batch owner with strong allocation-failure semantics.
4. At the ordered pre-submit seam, call `ValidateDescriptorSubmissionLease()` on the exact admitted lease. If it fails, cancel before native Execute; do not reacquire a replacement snapshot.
5. Reserve queue-local retirement capacity before Execute. Mark the batch possibly submitted immediately after ExecuteCommandLists.
6. Transfer the whole owner to the same queue's fence ticket. Retire only after that queue's completion point; retain independent references for every queue that references the same descriptor/resource version.
7. Quarantine the whole owner after failed marker signaling, device removal, or uncertain teardown.
8. Add integration tests: second-list acquisition failure, invalidation during delayed preparation, two-queue independent retirement of actual descriptor leases, post-execute signal failure, device removal and queue teardown.

## Limitations and boundaries

Write-watch is page-granular detection/invalidation, not CPU write protection; an unsynchronized raw CPU write may race after a poll. Native descriptor-byte mirror population and root-signature `DATA_*` semantic enforcement remain incomplete. Scheduler wiring and total Execute/Wait/Signal/Present sequencing remain separate queue integration work.

No Windows D3D12 runtime, real GPU, live GTA VI title, Orange Pi/MI50 qualification or performance result is claimed. No OpenEra backport is implied; OpenEra contributions remain subject to its original `CONTRIBUTING.md`.


## Queue lease-retirement implementation — 2026-12-21

The integration candidate now carries the actual move-only descriptor lease through queue retirement. The queue wrapper synchronously prepares per-list leases before returning to the title, merges them all-or-none, wraps the merged lease in a shared lifetime owner, and transfers that owner into the same queue-local retirement ticket as command-recorder segments. The ticket moves both owner collections into its retained entry only after `MarkSubmitted()`; cancellation before native execution drops the temporary owners, while uncertain post-execute teardown or failed signal quarantines both.

The same admitted lease is revalidated immediately before native `ExecuteCommandLists` using `ValidateDescriptorSubmissionLease()`. A failed validation returns before native execution and before the post-execute CPU-write mirror loop. Synthetic tests now cover real tracker leases retained on independent queue fences, pre-submit invalidation cancellation, failed second-list admission releasing the first lease, pre-submit ticket cancellation, and quarantine after uncertain submission.

The internal `QueuePresent` path also invokes native queue operations directly. It now takes the queue's submission mutex for its complete internal Execute/Present/Signal sequence, serializing it with title Execute/Wait/Signal calls. The bounded `SubmissionScheduler` remains a separately tested primitive and is not wired into this synchronous queue adapter.

Exact-head combined CI on the current candidate is pending; use the latest PR #11 Actions run for the authoritative result. No Windows D3D12 runtime or live-title result is claimed.

## PresentX ABI/source-retirement follow-up — 2026-12-21

Branch `feat/presentx-plane-lifetime-20261221` addresses two issues left in the combined PR #11 candidate:
1. The prior shim treated PresentX as five generic 64-bit arguments. The public Xbox GDK ABI is three arguments after `this`: plane count, pointer to 0x48-byte plane records, and optional present parameters. The new struct has static assertions for size and key offsets.
2. The previous desktop copy did not retain the source resource independently of `StandIn::Shown`. The title could submit another Execute and replace that reference while the previous copy was still pending. A per-Presentation `CommandRecordingRetirement` now owns the selected source through its same-queue fence; failed signal/device removal quarantines it, and queue teardown keeps the Presentation alive if any capture remains in flight or quarantined.

The shim now presents plane 0's single resource; if the title supplies more planes, they are logged as unsupported UI/display composition. Zero-plane blank present, source/destination rects, colorspace/scale-filter processing and alpha composition are not yet implemented. Tests cover generic source owner retirement and quarantine. Exact-head CI and Windows runtime tests are still required.


## PengVIn inspiration and current engineering assessment — 2026-12-21

Reviewed the official Radicle identity `rad:z2K8fticzSEZb5PF9YDFk2GHY3V3b`. PengVIn is a GPL-3.0-or-later Rust workspace whose README targets Linux + AVX2 + AMD RDNA2/3/4 (mostly RDNA4), so it is not directly compatible with the ARM64 RK3588 + gfx906 MI50 target. The useful ideas are optional profiling at runtime boundaries, coverage-gated descriptor reclamation, explicit host/card texture-residency accounting, and reporting runtime-served state rather than requested state. The file-level review, third-party licensing caveats and adaptation boundaries are in `docs/PORTWATCH-UPSTREAM-REVIEW-2026-12-21.md`.

The requested direct Git clone was attempted from this environment but failed because `iris.radicle.network` did not resolve; no local checkout was produced. No PengVIn code or assets were copied. OpenEra boundaries remain unchanged.
