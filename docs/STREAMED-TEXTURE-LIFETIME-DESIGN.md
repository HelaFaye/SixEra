# Streamed-texture lifetime state machine — design proposal

Status: RFC / design only. No runtime implementation is included.

Branch: design/streamed-texture-lifetime-20261222
Base: SixEra integration commit cd40c225a92d5fb6452798c247dd631b4156804f (PR #11 merge).

## 1. Objective

Add a SixEra-native streamed-texture lifetime and residency controller for incremental mip/slice updates. It must coordinate CPU-side data arrival, staging allocations, D3D12 upload/copy execution, queue-fence completion, descriptor publication, eviction and resource reuse.

The state machine composes with the descriptor-lease and queue-retirement foundation integrated by [PR #11](https://github.com/HelaFaye/SixEra/pull/11). It must not introduce a second descriptor tracker, command recorder, queue submission path or competing fence-retirement owner.

This proposal is informed by the public [HelaFaye/PengVin](https://github.com/HelaFaye/PengVin) mirror at immutable commit 2aba0df3a036603e61fdfbdd8408781f5c2bd4c9 (GPL-3.0-or-later). PengVIn is a design reference only in this RFC: no code is copied or translated here.

## 2. Existing SixEra components to reuse

| Existing component | Existing responsibility | Proposed use |
|---|---|---|
| Graphics/TextureLayout.h and PlaneLayout | Computes console texture plane, mip, slice and tiled/linear layout; validates supported addressing | Canonical CPU-side subresource geometry and byte extents. Reject unsupported layouts; do not duplicate layout math. |
| Graphics/TextureComputer.cpp | Exposes title-facing texture description and tiled-to-linear / linear-to-tiled operations | Reuse only the supported conversion operations. It is not a lifetime manager. |
| Graphics/UnifiedMemory.h | Manages title-visible system/video memory, GPU-address translation and placed resources | Reuse only when current memory-pool semantics match. Do not assume it is a general texture-upload staging allocator. |
| Graphics/CommandRecorder.h and .cpp | Records ordered native commands and accounts recorder capture bytes | Record upload, copy and barrier work through the existing command-list recording path. |
| CommandRecordingRetirement | Holds recorder captures and type-erased resource owners until the queue's same-queue marker completes; quarantines uncertain submissions | Own staging buffers, destination resources, source versions and other GPU-visible captures until their queue completion points are proven. |
| DescriptorHeapTracker / DescriptorSubmissionLease | Tracks descriptor generations, pins active slots and captures resource references represented by a submission | Publish a new resource version through a new valid descriptor generation; keep prior versions alive through outstanding leases. |

The current Xbox layout implementation is not a promise that every format, swizzle, MSAA mode or texture dimension is addressable. Every streamed subresource must pass the existing layout checks before bytes are accepted or a GPU operation is recorded.

## 3. PengVIn research inputs and adaptation boundary

The following immutable source paths were inspected at PengVIn commit 2aba0df3a036603e61fdfbdd8408781f5c2bd4c9:

| PengVIn path | Useful design concept | SixEra adaptation |
|---|---|---|
| crates/pengvin-gpu/src/d3d12x/streamed_textures.rs | Generation-safe handles, ordered texture changes, pending read tracking, byte coverage, failed/lost changes and delayed visibility | Re-express as a C++ model whose ownership is tied to SixEra D3D12 resources and queue fences. |
| crates/pengvin-gpu/src/d3d12x/streamed_textures/buffers.rs | Read-buffer shelf with range checking and lifetime holds | Use bounded staging leases with exact range coverage and explicit completion/cancellation. |
| crates/pengvin-gpu/src/d3d12x/streamed_textures/handles.rs | Generational handle allocation and stale-handle rejection | Use a SixEra-native handle table; never reuse a slot while an older generation is observable. |
| crates/pengvin-gpu/src/d3d12x/streamed_textures/kept.rs | Kept-resource sharing, reference accounting and budgeted eviction | Defer shared-content cache and LRU until the first streaming path is correct. |
| crates/pengvin-gpu/src/d3d12x/streamed_textures/spare.rs | Reuse of staging blocks | Consider only after measurement demonstrates allocation churn; do not import fixed block sizes. |
| crates/pengvin-gpu/src/d3d12x/host_textures/staging.rs | Separation of host/card backing and staging range lifetime | Model host-retained and device-resident bytes separately, using D3D12/DXGI budget evidence rather than Vulkan heap flags. |
| crates/pengvin-gpu/src/d3d12x/host_textures/send.rs | Keep recorded uploads, staged bytes, native images and publication records alive until submission ownership transfers and GPU work completes | Use the existing SixEra queue retirement ticket as owner; do not rely on local-scope references after Execute. |
| crates/pengvin-gpu/src/d3d12x/streamed.rs | Orchestration of data, upload, copy, publication and residency decisions | Port only lifecycle invariants, not Vulkan operations or title-specific address/format assumptions. |
| crates/pengvin-vk/src/residency.rs | Residency/budget policy | Conceptual reference only. Vulkan memory-heap and AMD-specific policy is not a D3D12 implementation. |

The useful model is not a single status flag. PengVIn separates outstanding data reads, resource creation, upload/copy operations and visible resource versions. SixEra should keep those domains explicit and connect them through immutable change IDs and queue completion tokens.

Do not transplant Rust modules wholesale, import Vulkan memory APIs, use undocumented title structures, or copy RDNA4-derived thresholds. Retain the exact source commit/path/license record for any future source reuse. This RFC contains no such reuse.

## 4. Proposed ownership model

### 4.1 Stable handle

A client-visible stream handle contains both a slot index and generation:

    struct StreamTextureHandle
    {
        uint32_t Slot = 0;
        uint32_t Generation = 0;
    };

A lookup succeeds only if both values match a live record. Releasing a handle increments its generation before its slot can be reused. All asynchronous reads, staging completions and queued operations carry the full handle plus a monotonically increasing change ID. A late completion for an old generation/change is discarded without touching a newer record.

The handle is not a GPU virtual address, descriptor handle, heap offset or pointer. Those are separately owned resources and must not be used as the identity of a stream record.

### 4.2 Texture record

A record should own:
- immutable, validated logical texture description and TextureLayout result;
- current published resource version, if any;
- ordered queue of pending changes;
- per-subresource coverage/read state for each change;
- pending upload/copy submission tokens;
- logical ownership state (active, cancelled, retiring);
- accounting for pending, staging, device-resident and retained-host bytes.

A subresource key is (plane, mip, array slice); 3D textures use the layout's depth-slice rules rather than pretending each depth slab is an independent array texture. A change explicitly lists the subresources it intends to replace and those it must preserve from the current version.

### 4.3 Immutable resource versions

The first implementation should use copy-on-write resource versions for visible updates:

1. Keep the currently published resource immutable while it may be referenced by submitted command lists.
2. Create a destination resource version for a change.
3. Copy forward subresources that the change does not replace, where the D3D12 resource/format path supports that copy.
4. Upload all required new subresources.
5. Wait for the upload/copy completion token.
6. Publish the new descriptor generation/resource version.
7. Let the old version die only after descriptor-slot references and all queue-retirement captures release it.

Do not update a resource in place while older descriptor leases may still reference its bytes unless an explicit all-queue exclusion/ownership proof exists. Copy-on-write is the safer baseline even if it costs additional bandwidth and memory; optimization can follow measured evidence.

## 5. Orthogonal state domains

Avoid one large enum that permits ambiguous combinations. Track at least these independent state domains:

| Domain | Proposed states | Meaning |
|---|---|---|
| Data | AwaitingBytes, Complete, Failed, Cancelled | Whether every required byte for the requested subresources has arrived exactly once. |
| Resource | NotCreated, Creating, Created, CreationFailed | Whether a destination resource version exists and is suitable for the requested layout. |
| Transfer | NotRecorded, Recorded, Submitted, Completed, Quarantined, Failed | Whether upload/copy commands are pending, recorded, submitted, fence-complete or uncertain. |
| Visibility | Unpublished, Publishable, Published, Retiring | Whether a resource version can be exposed through descriptor state and whether an older one is being retired. |

A change becomes publishable only when data is complete, the destination resource exists, every required upload/copy operation has been submitted successfully, and every completion dependency required for the resource's final state has passed.

The order of changes for a single handle is preserved. A later change must not become visible ahead of an earlier change unless it is explicitly defined as an independent subresource version and descriptor publication proves that ordering safe.

## 6. Data-arrival and coverage contract

Each accepted byte request must be validated with checked arithmetic before a pointer or span is formed:

- offset <= expectedBytes;
- length <= expectedBytes - offset;
- non-empty requests fit one registered staging lease;
- the request's handle, generation and changeId are still live;
- overlapping ranges are rejected unless a future API explicitly defines identical duplicate completion semantics;
- completion is reported exactly once for each request token.

Maintain an interval/coverage set per required subresource (or per precisely defined packed staging region). A subresource is complete only when its expected byte range is fully covered and every request hold has landed successfully. A dropped/cancelled request token closes as failure; it must not silently count as completed.

Data for one mip or slice may arrive in multiple chunks, but the system must not upload an incomplete subresource. A failed, short, duplicate, overlapping or out-of-range transfer fails the change and preserves the currently published resource version. Partial availability may be represented as a separate, explicitly requested set of complete subresources; it must never be inferred from a partly filled byte buffer.

Every asynchronous completion rechecks the full generation/change ID before mutating the record. Released buffer addresses are never accepted as valid destinations.

## 7. D3D12 transfer and fence ownership

### 7.1 Recording

Use SixEra's existing native CommandListRecording and queue adapter. Build an immutable upload batch that owns:
- destination ID3D12Resource version;
- each staging resource/range and the CPU-side memory backing it;
- source resource versions needed for copy-forward operations;
- copy footprints, subresource indices and validated byte ranges;
- resource-state transitions/barriers and temporary objects;
- change ID and target handle generation.

Use GetCopyableFootprints or the applicable public D3D12 resource-copy contract to validate upload row/slice pitch and buffer ranges. Do not infer console tile pitch from host D3D12 row pitch. Console-to-linear conversion remains a separate TextureLayout/conversion step.

### 7.2 Submission and completion

The existing queue retirement implementation retains generic captures through its internal same-queue marker. However, its current surface only retires captures; it does not expose an individual completion token to a higher-level texture state machine.

Before implementation, add an explicit queue completion contract. The preferred shape is a token containing queue identity and a monotonically increasing same-queue marker value, with a way for the stream manager to learn when that token completes. Options include a per-ticket completion record returned by the queue adapter or a completion-notification layer that drains completed tickets outside the retirement mutex.

Do not make resource publication depend on capture destructors: retirement currently erases entries while holding an internal mutex, and a destructor callback could re-enter graphics state or deadlock. Do not publish merely because Execute was called or because a marker was submitted. Publication depends on the marker's observed completion.

For the first implementation, constrain streaming uploads and their final resource transition to one queue with one completion token. A later multi-queue design must retain the resource against every queue that can access it; one queue's fence cannot retire another queue's reads.

### 7.3 Descriptor publication and retirement

After transfer completion:

1. Allocate or select a descriptor slot that is not pinned by an older submission.
2. Publish the resource version through the tracked descriptor write path with an opaque resource lifetime token.
3. Capture a new descriptor lease when a command list binds/uses that slot.
4. Keep the old descriptor/resource version alive through every previously issued DescriptorSubmissionLease.
5. Reuse or overwrite a slot only after the tracker reports that it has no active leases and its generation is advanced.

Never bypass DescriptorHeapTracker or its fail-closed behavior to publish a stream resource. Descriptor-slot generation and texture-handle generation are distinct and must both be checked.

A future multi-queue renderer may have simultaneous old and new resource readers. The resource version's final retirement point is the union of all queue completion tokens, not the most recently signalled fence.

## 8. Cancellation and failure semantics

| Failure point | Required behavior |
|---|---|
| Invalid handle/generation, bounds or format/layout | Reject before allocating or writing; current published version remains unchanged. |
| Read allocation or read failure | Mark the change failed; release only buffers not held by another outstanding read. |
| Partial coverage / missing request completion | Do not record upload; preserve the previous published resource. |
| Resource creation failure | Release unsubmitted staging; mark the change failed. |
| Upload recording fails before native queue submission | Cancel the batch; local captures may be released because GPU execution did not occur. |
| Queue admission or descriptor lease preparation fails | Reject the whole batch before native Execute; no partial publication. |
| Execute may have reached the queue but marker signal fails | Quarantine all GPU-visible staging/source/destination captures; do not publish or reuse them. |
| Device removal / uncertain queue teardown | Keep the queue's existing fail-closed quarantine semantics; release only after documented device teardown proof makes that safe. |
| Descriptor publication fails after transfer completion | Do not expose the new version; keep or safely retire it according to explicit ownership, then report failure. |

A cancellation requested after native submission is not permission to free memory. It means “do not publish when completion arrives”; all in-flight references remain owned until their fence points are complete or quarantined.

## 9. Budgets and back-pressure — prerequisite

The queue/descriptor path is integrated, but its accounting is not yet complete:

- SixEra defines a 64 MiB CommandRecordingBudget and charges command-recorder command/capture storage to it.
- DescriptorSubmissionLease owns heap, slot, pin and per-slot resource-reference vectors, but its retained storage is not charged to that budget.
- CommandRecordingRetirement::Prepare reserves another vector entry; it does not impose a byte or in-flight count cap on retained queue entries.
- Quarantined captures intentionally remain retained while completion is uncertain.

Before texture upload implementation, close this bounded-retention gap. Add overflow-safe retained-byte accounting for descriptor leases (including per-slot resource-reference vector capacity), reserve it against a shared device/queue budget before native Execute, and release the reservation only when the associated retirement entry is actually released. Also bound in-flight ticket metadata/entry count. A reservation must itself be an owned capture so failures before submission release it and uncertain post-submit failures keep the charge quarantined.

The texture subsystem must have separate measured limits for CPU-side incoming/read buffers, staging bytes allocated and staging bytes still in flight, destination resource bytes, old/new versions overlapping during copy-on-write, and retained-host/cache bytes if caching is enabled.

Use available DXGI/D3D12 memory-budget information where appropriate and record adapter/driver/sample context. Do not copy PengVIn fixed block sizes, Vulkan memory-heap logic, AMD-specific GTT arithmetic, or VODKA RDNA4 heap thresholds. No numerical texture budget is approved by this RFC; it must be measured on target hardware and expose conservative fail-closed back-pressure.

## 10. Cache and eviction sequencing

Do not implement shared texture caching in the first milestone. First prove read → complete subresource → upload → fence completion → descriptor publication → safe retirement for one handle.

When caching is later considered:
- Separate the active/published version from an optional cached copy.
- Share a cached version only after the producer upload is complete and its resource state is known.
- Track active consumers independently from cache retention.
- Evict only when no pending change, upload batch, descriptor lease or queue capture owns the version.
- Keep device-resident bytes separate from host-retained/spilled bytes.
- Cache eviction drops a logical cache reference; it does not forcibly destroy an object still owned by a descriptor lease or queue ticket.
- Prefer deterministic LRU/age policy with byte accounting; never evict solely from a raw count of textures.

## 11. Proposed implementation sequence

### Gate 0 — stabilize queue/descriptor ownership

1. Add descriptor-lease retained-byte accounting and charge it to the shared budget.
2. Bound queue-retirement entry metadata/in-flight count.
3. Expose an individual completion token/notification for a queue ticket, with completion processing outside the retirement lock.
4. Add deterministic tests for budget exhaustion, release on completed fence, and retention/quarantine after uncertain signal/device removal.

### Phase A — pure state model

1. Add generation-safe handle records and ordered change IDs.
2. Add subresource byte-coverage/request-token model.
3. Add deterministic tests for overlap, gap, duplicate, overflow, stale generation, late completion, cancellation and out-of-order read completion.
4. Do not create D3D12 resources in this phase.

### Phase B — layout and staging

1. Map each requested subresource through existing TextureLayout.
2. Support only formats/dimensions/swizzles whose conversion and D3D12 copy footprints are both validated.
3. Add bounded staging leases and RAII completion/cancellation.
4. Prove no upload can observe an incomplete staging range.

### Phase C — D3D12 upload and completion

1. Build destination versions and copy-forward operations.
2. Record copies/uploads/barriers through the existing command-list recorder.
3. Capture every resource and staging allocation in the queue retirement ticket.
4. Wait for the explicit queue completion token before moving the transfer state to Completed.

### Phase D — descriptor publication and retirement

1. Publish a new tracked descriptor generation only after completion.
2. Retain old descriptor/resource versions until all old descriptor leases retire.
3. Implement cancellation and failed-signal quarantine tests end to end.
4. Prove descriptor-slot and texture-handle reuse cannot alias an older generation.

### Phase E — telemetry and measured optimization

Record at least pending/read/staging/upload/resident/retained/evicted/reused/failed/quarantined bytes and counts, plus time waiting for read completion, upload completion and budget availability. Only after baseline correctness is green should we consider block pooling, sharing, LRU caching or asynchronous upload scheduling.

## 12. Required synthetic tests

The first implementation is not ready without deterministic tests for:

1. generation-stale handles and slot reuse;
2. concurrent and out-of-order reads with exact coverage;
3. duplicate, overlapping, missing, short and out-of-bounds byte ranges;
4. cancellation before and after submission;
5. one complete mip/slice versus a partly filled mip/slice;
6. 2D array and 3D subresource mapping, plus depth/stencil planes where supported;
7. copy-forward preserving untouched subresources in the destination version;
8. resource creation and upload allocation failure;
9. upload recorded but not submitted, submitted but not completed, and marker-completed transitions;
10. failed marker signal and device-removal quarantine;
11. descriptor lease held across resource-version replacement;
12. multiple queues retaining the same resource (when multi-queue support is added);
13. budget exhaustion and exact reservation release after completion;
14. cache reference versus active descriptor reference (only when cache work is added).

CI uses synthetic byte buffers, fake resources, simulated completion tokens and synthetic fence values. No game package, executable, screenshot, shader dump, title capture or proprietary SDK material belongs in CI or Git.

## 13. Explicit non-goals for the first milestone

- No Vulkan or VK_MEMORY_HEAP_DEVICE_LOCAL backend.
- No RDNA4/RTX/Intel/AMD-vendor-specific memory thresholds copied from donor projects.
- No guessed console structure, undocumented method slot, proprietary GDK header/sample, or Wine/other-RE layout dependency.
- No title offsets, signatures, game-memory addresses, GTA VI assets or captures in this module.
- No promise of sparse-resource hardware support; implement only what the selected D3D12 path demonstrates.
- No shared texture cache, host spill cache or block allocator until the basic lifetime protocol and measured need are established.
- No performance or title-compatibility claim from synthetic CI.

## 14. Acceptance criteria for implementation

The design may move into code only when:
- Gate 0 is resolved and its exact-head CI passes;
- the completion-token API is reviewed and has a clear single-queue ownership contract;
- the supported TextureLayout and D3D12 footprint intersection is enumerated;
- resource-version/descriptor publication and old-version retirement are covered by tests;
- source provenance and any code reuse from PengVIn are reviewed file by file.

The implementation milestone is complete only when all required synthetic tests pass and a Windows D3D12 integration path validates actual queue/fence completion, resource state transitions, descriptor lease lifetime and memory accounting. Host-only CI is not hardware qualification.

---

## Handoff summary

Begin with Gate 0, not the streaming state enum. PR #11 has been integrated into SixEra's integration branch; PR #12 remains a separate draft blocked on admissible PresentX ABI provenance. OpenEra PR #30 is a separate generic frame-time improvement and is not duplicated in SixEra. No streamed-texture runtime code is included in this RFC.
