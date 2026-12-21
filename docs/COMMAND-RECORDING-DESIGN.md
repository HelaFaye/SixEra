# Per-list command recording and replay

Date: 2026-12-20

## Scope and source

This design follows the behavior of VIctory's thin per-list recording path in the pinned source repository `HelaFaye/Belobug-HUD-Audit-Handoff`, commit `8f27949d74de1da2caf8aa597fdcd328b85ea906`, file `crates/victory-gpu/src/list/thin.rs`. That source is GPL-3.0-or-later. SixEra's implementation is a native C++ adaptation; do not copy reverse-engineered Rust object layouts or undocumented console offsets.

The first Stage 2 increment adds a bounded, per-list ordered command recorder:
- One producer records operations for a list.
- Each operation is an owned callable. Scalar arguments are copied into its capture; pointer-backed arrays/structures must be deep-copied by the call-site wrapper; COM resources must be held in `ComPtr` captures or equivalent AddRef/Release owners.
- A shared `CommandRecordingBudget` accounts for command-node storage plus caller-declared dynamic capture storage across all streams attached to a queue. Recording fails closed when the budget cannot reserve the requested bytes.
- `Seal()` makes the stream immutable. Only a sealed stream may replay, and replay invokes operations in original call order.
- The sealed recorder owns its captures until it is destroyed. When native queue integration is added, the queue's in-flight retirement record must retain the stream through the relevant GPU fence completion. This deliberately keeps the recording budget charged while the stream remains retained.

The `additionalOwnedBytes` argument passed to `Record` must include the capacity of dynamically owned captures (for example, vector capacity times element size), not only their logical length. Inline fixed-size arrays and scalar captures are included in the callable-node size automatically. This is a logical payload budget; it does not include allocator bookkeeping or caller-unreported allocations. This contract makes the bound explicit rather than pretending C++ can infer allocations hidden inside arbitrary closures.

The device-shared budget is not a queue reservation. A list stand-in is created before the title chooses the queue that will eventually execute it. Each device therefore owns one shared recording budget for all of its lists; later queue submission admission applies per-queue batch and byte limits when the closed list reaches ExecuteCommandLists.

## Integration boundary

This increment is only the tested recording primitive; it does not yet replace any `ConsoleDevice.cpp` list shim, replay a D3D12 operation, or connect to `SubmissionScheduler`. Keep PR #7's Stage 1 scope unchanged.

The next integration increment must:
1. Attach one recording session to each list stand-in, using a device-shared budget because list creation precedes queue selection. Keep per-queue outstanding-batch/byte admission in the later queue submission stage.
2. Use a tested record/flush boundary. A method that remains synchronous must flush and replay all earlier recorded operations before touching the native list. Convert only self-contained value operations first; extend the captured surface only when the operation's input ownership, side effects and binding bookkeeping are defined. Never let a recorded operation cross an immediate call without a flush.
3. Copy arrays and pointer-backed structures at call time. Replace resource/heap/pipeline pointers in asynchronous captures with retained COM references, not raw pointer copies. Deep-copy nested arrays and optional structures such as resource barriers, texture-copy locations/boxes, viewport/scissor arrays, root constants, vertex/index views, and clear rectangles.
4. Preserve the existing call-time bookkeeping for pipeline bindings, root arguments, target formats, translated GPU addresses, display-resource state, CPU writes and scratch-resource ownership. Move any operation whose semantics depend on the host list to replay only after its required state snapshot is captured.
5. Make list close/seal and replay/host-list close a single auditable state machine; failed allocation or budget exhaustion must reject the stream, never silently drop a command.
6. Test command order around synchronous flushes, deep-copy-after-source-mutation, retained COM/object lifetime, list close/reset, replay failures, shared device-budget backpressure, and queue submission order using synthetic host interfaces before enabling native D3D12 replay.

## D3D12 allocator and fence constraints

A given command allocator may be associated with multiple command-list objects, but only one of those lists may be in the recording state at a time. Allocator reset is only valid once all GPU work recorded with that allocator has completed. Consequently, parallel replay cannot simply use the title's shared allocator for multiple command lists. The native adapter must either serialize replay for each allocator or use a distinct host allocator pool with fence-based reuse; the choice must be validated against the title allocator's lifetime and reset contract.

References:
- Microsoft Learn, [Creating and recording command lists and bundles](https://learn.microsoft.com/windows/win32/direct3d12/recording-command-lists-and-bundles).
- Microsoft Learn, [ID3D12CommandAllocator::Reset](https://learn.microsoft.com/windows/win32/api/d3d12/nf-d3d12-id3d12commandallocator-reset).
- Microsoft Learn, [Design philosophy of command queues and command lists](https://learn.microsoft.com/windows/win32/direct3d12/design-philosophy-of-command-queues-and-command-lists).

## Evidence boundary

Stage 2 recorder unit tests validate ordered ownership and admission accounting only. They do not establish D3D12 replay correctness, GPU lifetime safety, compatibility with VIctory or GTA VI, hardware qualification, or performance.

## Stage 2B first native integration slice

The first shim integration should record only self-contained setters with value semantics: IA primitive topology, OM blend factor, OM stencil reference, viewport arrays, and scissor rectangles. Each operation captures values at call time (arrays copied into fixed-size owned storage). The existing CPU-side pipeline target-topology bookkeeping remains at call time.

Every other list-vtable handler must obtain the native list through a helper that flushes and replays the pending recorder segment first. This creates an explicit synchronous barrier for resource barriers, copies, clears, root binding changes, pipeline changes, draw/dispatch, query operations, vendor memory operations and console-specific sync hints. No recorded setter may overtake or be overtaken by one of these immediate handlers. ListClose finishes/replays the final segment before native Close. ListReset begins a new recording epoch only after the native allocator/list reset succeeds; the previous segment captures are held until the caller's fence/allocator reset boundary. If recording, flush, replay, or retention allocation fails, the list fails closed rather than silently dropping operations.

This first slice deliberately does not claim asynchronous GPU submission. It proves call-order preservation, call-time value capture, and recorder retention inside the existing list shim. Once the complete list operation surface has explicit capture and side-effect contracts, Stage 3 can route closed/replayed lists through the bounded per-queue scheduler. Descriptor-table/draw capture still requires Engineer 1's descriptor lease contract and immutable per-submit descriptor contents.


## Stage 2B — first native list-shim integration slice

The first native integration is implemented on `feat/native-list-recording-stage2b-20261220`:

- Each device stand-in owns one shared `CommandRecordingBudget` with an initial 64 MiB logical capture limit. List creation shares that budget with the new `CommandListRecording`. This is device-scoped, not queue-scoped: command-list creation precedes the selection of the queue that will execute it. The budget cap is conservative and not performance-tuned.
- The recorder-backed methods are `IASetPrimitiveTopology`, `OMSetBlendFactor`, `OMSetStencilRef`, `RSSetViewports`, and `RSSetScissorRects`. Scalar values and fixed-size arrays are captured by value; the list COM interface is retained by each command operation. Pipeline target-topology metadata remains updated at call time.
- Every other list method that accesses the native `ID3D12GraphicsCommandList` obtains it through `ListInnerForImmediate`. That helper flushes/replays the pending segment first, making the synchronous method an explicit ordering barrier. Console-only no-op hint slots remain no-ops.
- `ListClose` finishes and replays the final segment before calling native `Close`. `ListReset` resets the native list first and only then calls `ResetAfterFence` to release prior captures and begin a fresh recording epoch. `ResetAfterFence` refuses to discard a still-recording segment.
- Recorder, flush, replay, or retention failures fail the list closed. The wrappers do not silently drop a recorded setter and continue with later native commands.

This is synchronous replay for order/capture validation, **not asynchronous GPU submission**. The bounded submission scheduler in PR #7 is not yet connected to `QueueExecuteCommandLists`; native queue ordering, fence-based retirement across all queues, descriptor lease integration, and device-removal quarantine remain Stage 3/4 work. The retained recorder segments currently follow the title's list/allocator reset lifetime and must not be treated as a substitute for explicit multi-queue fence tracking.


## Stage 3 — provisional per-queue capture retirement

Status: separate SixEra branch `feat/queue-fence-retirement-stage3-20261220`, based on PR #9's verified Stage 2B head `b7f8b5e616c033c28c3beffe456264f5fa420219`. This is an in-progress adapter, not a completed asynchronous submission path.

The current increment adds a per-queue retirement domain for the `CommandRecorder` segments held by closed lists:

1. Before native execution, collect shared references to every retained recorder segment from each closed list in the batch and reserve a retirement entry.
2. Execute the unwrapped native lists on the selected queue.
3. Mark the ticket submitted immediately after `ExecuteCommandLists` returns. Since that API returns `void`, an exception or later failure cannot be treated as proof that execution did not occur.
4. Signal an internal monotonically increasing fence on that same queue and bind the ticket to its value.
5. Release the ticket's captures only after that fence value is observed complete. A signal failure, device-removal sentinel or queue teardown with outstanding work quarantines the captures instead.
6. Poll completed retirement entries on later queue Execute/Wait/Signal operations. The title's native list Reset starts a new recording epoch but is not the queue completion proof; the queue ticket owns an independent reference across that reset.

Synthetic tests model list reset, fence values, pre-submit cancellation, uncertain post-submit quarantine and device removal. The Stage 3 branch has not yet run its exact-head CI, and no Windows D3D12 queue integration test has been executed.

### Explicit non-goals and unclosed contracts

- The retirement manager currently holds `CommandRecorder` segments only. It does not yet carry Engineer 1's `DescriptorSubmissionLease` from PR #5.
- The current queue adapter is synchronous and does not route through PR #7's `SubmissionScheduler`. It does not yet serialize queue-local Present or implement the complete per-queue operation coordinator.
- This does not provide cross-queue retirement for shared descriptor/resource versions. Any eventual batch lease must identify every queue that may reference the version and wait for all relevant completion points (or a documented aggregate point).
- No resource-data `DATA_*` semantics, opaque descriptor-byte mirror, CBV mapping or raw title-memory synchronization is supplied by this Stage 3 work.
- The branch modifies `ConsoleDevice.cpp` independently of Engineer 1's PR #5 branch. Agree on the batch-lease type, pre-submit failure behavior, queue identity, multi-queue completion, quarantine ownership and shutdown rules before combining those branches.

Keep this work SixEra-only until a separate OpenEra source-admissibility and clean-room review demonstrates compliance with OpenEra's original `CONTRIBUTING.md`. No OpenEra code was changed or authorized by this branch.


## Shared submission-batch lifetime proposal — 2026-12-20

The proposed Engineer 1 / Engineer 2 interface and integration acceptance matrix are maintained in [SUBMISSION-BATCH-LIFETIME-CONTRACT.md](SUBMISSION-BATCH-LIFETIME-CONTRACT.md). The proposal is not yet approved and does not change the Stage 3 implementation boundary.

The important compatibility constraint is that descriptor leases must be acquired synchronously at queue admission, before asynchronous scheduler preparation, then revalidated (not silently reacquired) at the ordered pre-submit boundary. The batch must own both descriptor leases and recorder segments, and each queue that may reference a shared version must hold an independent reference until its own fence completes. Execute/Wait/Signal/Present must share one queue-ordering domain. Uncertain post-execute completion must transfer ownership to quarantine that outlives queue teardown.

The new multi-queue synthetic test models independent fence domains using shared capture ownership. It is not evidence that the current Stage 3 retirement manager accepts the actual descriptor lease from PR #5. The full required tests and failure semantics are listed in the proposal document. No actual descriptor integration or native D3D12 queue validation is claimed.
