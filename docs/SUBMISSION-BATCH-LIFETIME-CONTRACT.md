# Submission batch lifetime contract — Engineer 1 / Engineer 2

Date: 2026-12-20  
Status: proposed interface and acceptance criteria; **not an implementation contract until both owners approve it**.

## Purpose

Unify the lifetime of recorded command-list captures and descriptor/resource snapshots across queue admission, asynchronous preparation, native execution and GPU completion. Engineer 1 retains ownership of descriptor tracking, lease internals and descriptor validation. Engineer 2 retains ownership of queue sequencing, native execution, fence association, retirement and quarantine.

This proposal does not authorize edits to Engineer 1's implementation files, does not combine the parallel ConsoleDevice.cpp changes, and does not claim native D3D12 correctness.

## Required invariants

1. **Admission precedes asynchronous preparation.** Acquire each list's descriptor lease synchronously at queue admission, before the queue wrapper returns and before scheduler preparation. First acquisition in BeforeSubmit is too late because the descriptor version may change while preparation is pending.
2. **One admitted batch owns one coherent snapshot.** Merge all per-list descriptor leases and recorder segments into one move-only batch owner. If any acquisition, merge, allocation, validation or budget reservation fails, reject the whole batch; do not execute a partial list set.
3. **Revalidate, do not silently reacquire.** At the ordered pre-submit seam, validate the admitted snapshot under Engineer 1's generation/write-watch protocol. If invalidated, cancel before native execution. Do not silently replace it with a newer version.
4. **Native execution is the uncertainty boundary.** Immediately after ExecuteCommandLists returns, mark the batch as possibly submitted. No later signal/bookkeeping failure may release its captures as though execution never happened.
5. **Fence points are queue-local.** Associate each batch with a monotonically increasing completion value from the same native queue. Another queue's completion value is never proof for this queue.
6. **Multi-queue use retains independently.** If a descriptor/resource version is referenced by multiple queues, each queue owns a retention reference and retires it only after that queue's completion point.
7. **Uncertain completion quarantines.** Failed marker signaling, device removal, or queue teardown with incomplete work transfers ownership to quarantine whose lifetime exceeds the queue wrapper.
8. **CPU completion is not GPU completion.** Scheduler callback completion, scheduler Wait(), command-list reset and ExecuteCommandLists return are not GPU retirement evidence.
9. **All queue operations share one order domain.** Execute, Wait, Signal, Present and every operation that can establish or depend on queue ordering must pass through one per-queue coordinator. A scheduler submitter alone is insufficient if other wrappers bypass it.
10. **No partial post-execute CPU mirror work.** CPU-side mirror/write loops run only after whole-batch pre-submit validation succeeds and in a documented order relative to native execution.

## Proposed API shape

Names are illustrative. Do not implement these declarations until both owners agree on the concrete descriptor lease type and failure semantics.

```cpp
struct QueueIdentity;
struct QueueFencePoint; // QueueIdentity + monotonically increasing value
class DescriptorSubmissionLease; // Engineer 1-owned, move-only snapshot lease

class SubmissionBatchLifetime final {
public:
    SubmissionBatchLifetime(SubmissionBatchLifetime&&) noexcept;
    SubmissionBatchLifetime(const SubmissionBatchLifetime&) = delete;
    [[nodiscard]] ValidationResult ValidateForSubmit() noexcept;
    void MarkPossiblySubmitted() noexcept;
};

class QueueSubmissionCoordinator final {
public:
    // Synchronously acquire descriptor leases and closed-list recorder segments.
    [[nodiscard]] AdmissionResult Admit(/* queue, closed lists */) noexcept;
    // Ordered callback: validate, execute, then attach same-queue fence point.
    [[nodiscard]] SubmitResult Submit(SubmissionBatchLifetime&&) noexcept;
};
```

The concrete design may use a type-erased move-only owner or a typed batch class. It must not weaken ownership to raw pointers or assume undocumented descriptor-lease copyability. A lease may be wrapped in a shared owner only if its move-only semantics and one-time release remain explicit.

## Ownership split

| Concern | Owner | Required contribution |
|---|---|---|
| Heap/slot generation and descriptor validation | Engineer 1 | Stable lease API; validation result; invalidation/poison semantics; resource references owned by lease |
| Per-list recorder segments | Engineer 2 | Immutable segment snapshot; list reset cannot release admitted captures |
| Batch composition | Joint | Atomic all-lists-or-none acquisition; explicit failure result |
| Scheduler admission and FIFO | Engineer 2 | Acquire before async preparation; bounded accounting includes retained owners |
| Queue Execute/Wait/Signal/Present sequencing | Engineer 2 | One queue identity and operation-order domain |
| Fence retirement and quarantine | Engineer 2 | Same-queue completion points; multi-queue refs; quarantine beyond queue teardown |
| Descriptor writes while leased | Joint; E1 defines semantics | Reject, defer, copy-on-write or poison according to volatility; never assume lease prevents raw writes |

## Acceptance tests required before combining branches

Existing Stage 3 tests cover command-recorder retention, list reset, pre-submit cancellation, post-submit quarantine and device-removal quarantine. Additional gates:

| Test | Setup | Required result |
|---|---|---|
| Atomic multi-list admission | Two lists; second descriptor lease fails | No native execute; first lease released; no post-execute CPU mirror loop |
| Lease acquired before preparation | Pause preparation after admission; invalidate descriptor generation | Pre-submit validation rejects; no silent reacquisition |
| Valid lease through preparation | Admit, delay preparation, validate unchanged snapshot | Same admitted lease reaches submit |
| Merge failure | Multiple per-list leases; injected merge/allocation failure | Entire batch rejected; no execution |
| Multi-queue shared version | Same retained descriptor/resource version referenced by queues A and B | A completion releases only A's ref; B remains until B completes |
| Independent fence domains | Queue A completes value 8; queue B has value 3 pending | A's completion cannot retire B's entry |
| Pre-submit cancellation | Scheduler cancellation before native execute | Owners released; no quarantine |
| Post-execute signal failure | Execute returns, internal signal fails | All batch owners quarantined |
| Device removal | Completion query reports device-removed sentinel | All outstanding owners quarantined |
| Queue teardown | Queue destroyed with incomplete batches | Ownership transferred to process/device quarantine, not dropped |
| Operation ordering | Interleave Execute, Wait, Signal and Present | One per-queue sequence; no coordinator bypass |
| Shutdown | Healthy drain versus uncertain/device-removed shutdown | Healthy path waits; uncertain path quarantines |
| Budget accounting | Leases + captures + queued/prepared batches | All owned allocations accounted or fixed overhead documented |

The added synthetic test in CommandRecorderTests.cpp is a narrow model of multi-queue retention using two independent retirement domains. It does not claim the current manager already accepts Engineer 1's descriptor lease.

## Integration sequence

1. Both owners approve the API shape, validation semantics, failure result, queue identity and quarantine lifetime in writing. The present document remains a proposal, not a signed implementation contract.
2. Engineer 1 owns descriptor-lease internals, descriptor snapshot validity and write-watch semantics. Engineer 2 owns queue admission, recorder ownership, queue ordering, fence retirement and quarantine. Neither edits the other's implementation files.
3. Expose a stable queue-facing operation that synchronously prepares a per-list lease at queue admission, before the wrapper returns to the title and before asynchronous preparation starts. It must fail closed and retain the exact admitted snapshot.
4. Extend the queue retirement owner to retain both recorder segments and the move-only descriptor lease. Merge all per-list leases with the existing strong allocation-failure guarantee; if any list cannot be acquired or merged, reject the entire batch before native execution.
5. Add an explicit pre-submit validation contract for the same admitted lease. The current `ListBindings::PrepareDescriptorLease()` performs generation checks and two write-watch polls during preparation, but there is no public lease revalidation operation for the asynchronous pre-submit boundary. Do not silently reacquire a newer descriptor version.
6. Jointly integrate on a dedicated branch after both owners approve the contract. `src/Graphics/ConsoleDevice.cpp` is modified by both PR #5 and PR #10; reconcile the shared file deliberately rather than merging one branch over the other.
7. Add the acceptance matrix and run MSVC + Core Check/CTest, Clang-CL/CTest, clang-format/clang-tidy and compatibility-doc CI on the exact combined head.
8. Keep real D3D12 queue/fence integration and GTA VI title compatibility unclaimed until Windows runtime/device tests are performed.

## Current verified implementation and CI state — 2026-12-21

The component PRs are green independently; the combined descriptor-to-queue lifecycle is not implemented:

- **Engineer 1 / descriptor PR #5:** current branch head `6c57ef6099a156b5f1913c80af0e006e6fc0c021`; descriptor lease generation validation, write-watch polling helper and regression coverage are present. Exact-head [workflow #50877718353](https://github.com/HelaFaye/SixEra/actions/runs/50877718353) is pending; earlier runs failed only the formatting gate on the slot-pin initializer.
- **Engineer 2 / Stage 3 queue retirement PR #10:** head `936065703ddaec6b3edacb6bd1e7ea101e48efd1`; exact-head [workflow #50853220862](https://github.com/HelaFaye/SixEra/actions/runs/50853220862) passed all four jobs.
- **Stage 2B native list recording PR #9:** head `b7f8b5e616c033c28c3beffe456264f5fa420219`; exact-head [workflow #50592155702](https://github.com/HelaFaye/SixEra/actions/runs/50592155702) passed all four jobs.
- **Stage 2A recorder PR #8:** head `83c28156b19b5fb6c81fe5d10f7b1d6543015f5f`; exact-head [workflow #50573052399](https://github.com/HelaFaye/SixEra/actions/runs/50573052399) passed all four jobs.
- **Stage 1 scheduler PR #7:** head `c97b3c926ffa138079fb0e2acd55fb67cbc0c73e`; exact-head [workflow #50569614307](https://github.com/HelaFaye/SixEra/actions/runs/50569614307) passed all four jobs.

The exact implementation gap is:

- PR #5 defines `ListBindings::PrepareDescriptorLease()` and the queue-facing `ValidateDescriptorSubmissionLease()` helper in `src/Graphics/ConsoleDevice.cpp`. Admission must call `PrepareDescriptorLease()` synchronously for each closed list, merge those move-only leases into the batch, and retain the result. The ordered pre-submit callback then calls `ValidateDescriptorSubmissionLease(batch.Lease)`; it polls write-watch for the exact retained heaps and revalidates the pinned generations without acquiring a replacement snapshot. Neither function is currently called by the PR #10 native queue path.
- PR #5 now exposes `DescriptorSubmissionLease::ValidateForSubmit()`, stores the admitted generation in each slot pin, and provides `Heaps()` for the retained tracker set. The `ValidateDescriptorSubmissionLease()` helper in `ConsoleDevice.cpp` polls write-watch for every retained heap and then validates that same lease. The current PR #5 branch head is `4f75b27bfea59c222b3d790ce3f7c8edb4bbf0aa`; its exact-head CI run #50852851923 is queued. The pre-submit check must use this same admitted lease; reacquiring a replacement lease would change the descriptor snapshot and is not acceptable.
- PR #10's `QueueExecuteCommandLists` retirement path retains `CommandRecorder` segments only. It reserves a ticket, executes, marks possible submission, signals an internal fence on that same queue, and commits or quarantines the recorder captures. It does not acquire or retain `DescriptorSubmissionLease`.
- PR #10 remains based on Stage 2B and does not yet wire PR #7's `SubmissionScheduler` into the native queue adapter. The scheduler is a separate tested primitive.
- PR #5 and PR #10 both change `src/Graphics/ConsoleDevice.cpp`. This shared-file overlap is a deliberate integration checkpoint, not a merge conflict to resolve by choosing one branch wholesale.
- Write-watch is page-granular invalidation, not a CPU write-protection barrier. It can invalidate adjacent descriptor slots and cannot prevent an unsynchronized raw CPU write after the last poll. A real Windows write-watch allocation/probe test and an explicit raw-write race contract remain required.

## Current blockers and non-claims

- Both owners must approve the contract and the concrete batch owner API before shared queue/descriptor code is combined.
- The combined batch must own actual descriptor leases plus recorder captures, acquire them synchronously before asynchronous preparation, validate the same lease at pre-submit, and retire it only against each relevant queue's own completion fence.
- Existing Stage 3 tests model recorder retention and a shared owner across independent queues; they do not exercise the real PR #5 descriptor lease.
- No Windows D3D12 runtime test, GPU test, live-title test, GTA VI compatibility result, Orange Pi/MI50 qualification or performance result is claimed.
- This work remains SixEra-only. No OpenEra backport is proposed or authorized; every future proposal must independently satisfy OpenEra's original CONTRIBUTING.md.


## Integration candidate status — 2026-12-21

Branch `integration/descriptor-queue-batch-20261221` combines the two exact engineering heads on top of integration tip `18526081d4600b3cce4c10b0a47a6e5fccb02d6a`. The three-way merge of `ConsoleDevice.cpp` against common ancestor `31f2e3d2ff592c2aa7f908fce230319b1fdadfe1` found 71 descriptor hunks and 84 queue hunks with zero overlapping hunks. Both CMake target lists combine the descriptor tracker/tests with the command recorder/scheduler/tests. This is source-level reconciliation only; no actual descriptor lease is yet transferred into the queue retirement ticket.

The integration candidate must not be merged until its own exact-head CI passes and the queue-retirement owner is extended to carry the real descriptor lease through cancellation, execution, same-queue fence completion, and quarantine. Both original PR branches remain independent and unmodified.


## Queue lease-retirement implementation checkpoint — 2026-12-21

The integration candidate now implements the ownership transfer in `QueueExecuteCommandLists`:
- Synchronously acquire one descriptor lease per stand-in list with descriptor bindings before any async work or return to the title; merge all leases or reject the complete batch.
- Wrap the resulting move-only lease in a shared owner and pass it to `CommandRecordingRetirement::Prepare` as an additional type-erased capture, alongside recorder segments. Entry storage is reserved before native execution.
- Revalidate the exact admitted lease immediately before native Execute. On failure, the ticket is destroyed unsubmitted, dropping all captures; the native execute and post-execute CPU-write mirror loop are skipped.
- After Execute, mark the ticket submitted immediately. The same queue's internal signal commits the complete owner; failed signal/uncertain teardown leaves it quarantined.
- Internal `QueuePresent` takes the queue submission mutex because it issues native Execute/Present/Signal calls directly.

Synthetic tests now exercise actual descriptor leases with independent queue fences, pre-submit invalidation, second-list acquisition failure, pre-submit cancellation and quarantine. The bounded `SubmissionScheduler` still is not wired into this native adapter; no async-preparation claim is made. Combined exact-head CI must pass before the PR becomes mergeable.
