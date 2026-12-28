# Queue capture budget and completion-token handoff

Last updated: 2026-12-28
Base: current SixEra main `1d8d58809c5946de43d99e9c2d374947064f3165`
Work branch: `feat/queue-capture-budget-current-main-20261228`
Related legacy draft: [PR #20](https://github.com/HelaFaye/SixEra/pull/20), intentionally left untouched.
Status: implementation and documentation checkpoint complete; exact-head CI passed on `f2663efabb03b88b8047398853efbd2f8b3184ac`; independent review remains outstanding.

## Objective

Close Gate 0 identified by the streamed-texture lifetime design before implementing texture residency or recovery. The current native queue path retains descriptor leases and command-recorder captures until a same-queue marker, but it does not yet charge the retained descriptor/container storage to the device budget, cap the queue retirement table, or expose queue-qualified completion tokens.

This branch reapplies that feature to current `main` rather than retargeting or force-pushing the December 22 draft. It deliberately does not change the frozen VIctory submodule pin and does not modify OpenEra.

## Current-main integration

The refresh was made on top of current SixEra `main`, not the stale `integration/victory-full-port-20261219` branch. A source comparison confirmed that the changed queue/recorder/descriptor code in PR #20 was still absent from main. The refreshed patch retains current-main content and carries forward only the intended feature additions and related tests.

The existing 64 MiB `CommandRecordingBudget` remains the device-wide budget. Command lists must share the same budget object before they can be submitted together to one queue. Queue retirement construction now binds a stable nonzero process-local queue identity and that same shared budget.

## Changes

### Descriptor lease retained-storage accounting

`DescriptorSubmissionLease::RetainedStorageBytes()` uses checked arithmetic and reports:
- the lease object itself;
- capacities of heap, slot-snapshot and slot-pin vectors;
- every nested slot resource-reference vector capacity.

It intentionally excludes referenced resource payloads and externally owned `shared_ptr` control blocks. This is retained-container accounting, not a byte-exact process-memory measurement.

### Budget reservations

`CommandRecordingBudgetReservation` is a move-only RAII charge against the existing device budget. Before native queue execution, queue admission charges:
- descriptor-lease storage;
- command-recorder reference-vector capacity (recorder nodes and declared dynamic captures are already charged while recording);
- the additional type-erased capture-reference vector;
- the budget reservation wrapper and shared-allocation headroom.

The reservation is retained alongside the corresponding lease/captures. Pre-submit cancellation releases it; normal retirement releases it only after completion; uncertain submission or device removal keeps the charge in quarantine. Excluded resource payloads and external control blocks remain the responsibility of their resource owners.

### Bounded queue retirement

Each `CommandRecordingRetirement` is constructed with the device budget and a nonzero queue identity. It reserves a fixed 256-entry table up front and charges the table's actual capacity for its lifetime. A queue refuses additional retained batches at the bound and after device removal. It does not grow the retirement table after native execution may have been accepted.

The 256-entry value is a conservative protective cap, not a measured tuning result. It must not be raised without a measured workload and memory-budget review.

### Completion token and callback semantics

`Ticket::Commit(fenceValue)` returns a `QueueCompletionToken` containing the owning queue ID and same-queue marker value. `IsComplete` rejects invalid tokens, tokens for another queue, and all tokens after device removal.

An optional non-throwing callback/context pair can be associated with a ticket. The callback's context owner must be retained in `additionalCaptures`. Completed entries are moved out while holding the retirement lock; callbacks run after unlocking and before the captures are destroyed. This permits callbacks to query the same retirement manager without deadlocking and guarantees the associated captures remain valid during callback execution.

The console queue stores its latest committed token. No streamed-texture manager consumes the token in this branch; that consumer remains a later stage.

## Failure and quarantine rules

- A ticket abandoned before `MarkSubmitted` cancels and releases its captures.
- A ticket abandoned after `MarkSubmitted` is quarantined.
- A failed internal marker after `ExecuteCommandLists` quarantines the captures because the native submission has no HRESULT.
- A fence completion value of `UINT64_MAX` or explicit `QuarantineAll` marks the manager device-removed, disables completion callbacks and makes completion queries fail closed.
- Queue teardown preserves outstanding queue state in the process-lifetime quarantine registry.

## Tests

The refreshed test suite covers:
- nested descriptor resource-vector capacity;
- failed and successful RAII budget reservations;
- reservation retention until fence completion and permanent charge through quarantine;
- queue-qualified completion tokens and callback re-entrancy outside the retirement lock;
- the 256-entry bound and reuse after normal retirement;
- existing descriptor admission, multi-queue capture retention, cancellation and quarantine behavior.

## Validation requirements and non-claims

Exact-head workflow [#52266169905](https://github.com/HelaFaye/SixEra/actions/runs/52266169905) passed all four current SixEra gates on `f2663efabb03b88b8047398853efbd2f8b3184ac`: MSVC + C++ Core Check, Clang-CL, clang-format/clang-tidy, and compatibility-doc validation. Independent review remains outstanding; the author-side source review is not an independent GitHub approval.

The feature has not been exercised on a physical Windows D3D12 device. A hosted build/test pass does not establish real queue/fence completion behavior, device removal, write-watch races, texture residency, GTA VI, MI50 or Orange Pi compatibility. No performance improvement is claimed.

## Integration sequence

1. Obtain any required independent review of the refreshed exact diff; the author-side review and green CI do not replace it.
2. After the queue budget/token contract is merged, refresh the streamed-texture lifetime design PR against the new current main.
3. Implement and test texture generation/coverage transitions independently before adding D3D12 resource publication, upload-ahead or eviction/recovery behavior.
4. Keep per-pass timing, replay and other structured runtime telemetry opt-in/default-off, with an explicit disable control.
