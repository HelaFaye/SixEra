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

1. Engineer 1 resolves PR #5's exact-head clang-tidy failure and restores all four CI gates. Engineer 2 does not edit descriptor implementation files.
2. Both owners approve the API shape, validation semantics, failure result, queue identity and quarantine lifetime.
3. Engineer 2 adds queue-coordinator/batch-lifetime abstractions on this branch without touching Engineer 1's descriptor files.
4. Engineer 1 supplies a stable lease preparation/validation/merge surface on the descriptor branch.
5. Jointly integrate on a dedicated branch after both exact-head CI results are green. Resolve the shared ConsoleDevice.cpp seam explicitly; do not merge one branch over the other.
6. Add the acceptance matrix and run MSVC + Core Check/CTest, Clang-CL/CTest, clang-format/clang-tidy and compatibility-doc CI on the exact combined head.
7. Keep real D3D12 queue/fence integration and GTA VI title compatibility unclaimed until Windows runtime/device tests are performed.

## Current blockers and non-claims

- PR #5's current exact-head workflow fails clang-tidy in Engineer 1's DescriptorSubmissionLease::Merge: its noexcept function can allocate through vector growth. Engineer 1 owns the repair.
- PR #7's scheduler remains a tested primitive, not wired into the native queue wrapper.
- Stage 3 currently retires command-recorder segments only; it has no descriptor lease integration, unified operation coordinator or exact-head CI.
- No Windows D3D12 runtime test, GPU test, live-title test, GTA VI compatibility result or performance result is claimed.
- This work remains SixEra-only. No OpenEra backport is proposed or authorized; every future proposal must independently satisfy OpenEra's original CONTRIBUTING.md.
