# Queue capture budget and completion-token handoff

Last updated: 2026-12-22
Base: SixEra integration commit cd40c225a92d5fb6452798c247dd631b4156804f (merged PR #11).
Work branch: feat/queue-capture-budget-completion-tokens-20261222
Status: draft implementation; exact-head CI is required before merge.

## Objective

Close Gate 0 identified in the streamed-texture lifetime RFC before implementing texture streaming. The existing queue/descriptor ownership path correctly pins descriptor leases and command-recorder captures through a same-queue marker, but previously had no retained-memory accounting for descriptor snapshot vectors, no explicit bound on retirement table entries, and no reusable per-ticket completion token.

This branch is independent of the design-only streamed-texture RFC PR #17 and the policy-blocked PresentX PR #12. It does not modify the integration branch or any active CI workstream.

## Changes in this branch

### 1. Descriptor lease storage measurement

DescriptorSubmissionLease now exposes RetainedStorageBytes():

- includes the lease object and the capacities of its heap, slot-snapshot and slot-pin vectors;
- includes each snapshot's nested resource-reference vector capacity;
- uses checked multiplication/addition and returns no value on overflow.

It deliberately does not count the payloads of the resources referenced by those shared pointers, or external shared_ptr control blocks. Those are owned by their respective resource systems and need owner-specific accounting if a future subsystem allocates them. This is a retained-container accounting measure, not an exact process-RSS meter.

### 2. Budget reservation lifetime

CommandRecordingBudgetReservation is a move-only RAII charge against the existing device-wide CommandRecordingBudget.

Queue admission computes a conservative retained-capacity estimate for:
- descriptor lease storage;
- command-recorder reference-vector capacity (the recorder's own captures are already charged during recording);
- the additional type-erased capture reference vector;
- the budget reservation wrapper and a small shared-allocation control-block allowance.

The reservation is inserted into the same additional-capture set as the descriptor lease. Therefore:
- pre-submit cancellation releases the charge;
- normal fence retirement releases it only after the entry has been removed from the queue-retirement table and completion callbacks have returned;
- a failed/uncertain marker or device-removal quarantine keeps the charge with the retained capture.

The wrapper/control-block estimate is conservative but not a byte-exact allocator measurement. Referenced resource payloads and their external control blocks are explicitly outside this measurement.

### 3. Bounded per-queue retirement storage

CommandRecordingRetirement now:
- requires a shared device budget and a nonzero queue identity;
- reserves a fixed 256-entry retirement table at construction;
- charges the table's actual vector capacity to the shared budget for the manager's lifetime;
- refuses new tickets at the table bound or after device-removal quarantine;
- never grows the table after native Execute has been reached.

Queue identities are monotonic process-local IDs. Exhaustion fails closed rather than reusing an ID. The 256 entry limit is an initial protective bound, not a measured performance threshold; adjust only with workload evidence.

### 4. Per-ticket completion tokens

Ticket::Commit(fenceValue) returns a QueueCompletionToken containing the queue identity and same-queue marker value.

CommandRecordingRetirement::IsComplete(token) validates the queue identity and checks the highest observed completed marker for that manager. A token from another queue or after device removal is not considered complete.

Prepare optionally accepts a callback and context. On RetireCompleted:
1. the manager locks and collects completed entries;
2. it moves them out of the manager and releases the retirement mutex;
3. it invokes each completion callback while the entry's resource captures are still alive;
4. it destroys the moved-out entries afterward, releasing their retained resources and budget reservations.

The callback context must remain alive until invocation; keep its owner in additionalCaptures. Callbacks must be non-throwing. Running callbacks outside the retirement mutex prevents re-entrant callbacks from deadlocking queue-retirement state.

ConsoleDevice stores the most recently committed completion token on its per-queue retirement state. The general token/query/callback API is ready for an internal higher-level owner; no streamed-texture manager consumes it yet.

## Failure and quarantine semantics

- A ticket abandoned before MarkSubmitted cancels and releases its captures.
- A ticket abandoned after MarkSubmitted quarantines the captures.
- A failed internal queue marker uses Ticket::Quarantine; its retained reservation stays charged.
- UINT64_MAX from the D3D12 fence or QuarantineAll marks the manager device-removed, quarantines outstanding entries, disables callbacks and makes every completion query fail closed.
- Queue teardown continues to preserve the QueueRetirementState in the process-lifetime quarantine registry when outstanding entries remain.

## Tests added/updated

- Descriptor lease nested-vector capacity is reflected in RetainedStorageBytes.
- Budget reservation fails cleanly when capacity is insufficient and releases on destruction.
- Queue-retained reservations remain charged before fence completion and release after normal retirement.
- Uncertain submission / device-removal paths retain charges.
- Completion tokens are queue-specific; callback can call IsComplete from inside itself, proving callback invocation occurs outside the retirement mutex.
- The 257th in-flight ticket is rejected at the 256-entry bound, then capacity becomes available after retirement.
- Existing queue descriptor admission, all-or-none batch merge, multi-queue lease retention and quarantine tests remain in place.

## Validation requirements

Exact-head CI must pass all four SixEra gates:
- MSVC + C++ Core Check build and tests;
- Clang-CL build and tests;
- clang-format and clang-tidy;
- compatibility documentation.

The branch has not been run on a Windows D3D12 device. Passing host CI will not qualify actual command queue/fence timing, device removal, raw write-watch races, GTA VI, MI50 or Orange Pi behavior.

## Integration order

1. Review this branch's exact diff and exact-head CI.
2. Merge it into integration/victory-full-port-20261219, preserving the merge commit and current PR #11 history.
3. Update PR #17 and the queue handoff to state that Gate 0's budget/token contract is integrated.
4. Only then begin the pure streamed-texture generation/coverage model and supported TextureLayout × D3D12 footprint matrix.
5. Keep PresentX PR #12 separate until its ABI/source provenance is cleared independently.
