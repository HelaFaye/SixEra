# Streamed-texture lifetime state machine — current-main design

Status: RFC / design only. No streamed-texture runtime code is included.
Branch: `design/streamed-texture-lifetime-current-main-20261228`
Dependency: [SixEra PR #34](https://github.com/HelaFaye/SixEra/pull/34), current-main queue budget/completion-token implementation.
Base: `feat/queue-capture-budget-current-main-20261228` at `3229c987f28dfc157dfc1fc04aa6e7a896620f0b`.

## 1. Objective and scope

Design a SixEra-native streamed-texture lifetime and residency controller for incremental mip/slice updates. It must coordinate CPU data arrival, exact subresource coverage, staging allocation, D3D12 upload/copy execution, queue completion, descriptor publication, eviction and safe resource reuse.

It composes with the native descriptor tracker, command recorder and queue retirement path already present in SixEra. It must not introduce a second descriptor tracker, another command recorder, a competing submission path or an independent fence-retirement owner.

This design uses [HelaFaye/PengVin](https://github.com/HelaFaye/PengVin) commit `2aba0df3a036603e61fdfbdd8408781f5c2bd4c9` as a lifecycle-design reference only. No PengVIn implementation code is copied or translated.

The first implementation is intentionally conservative: one queue for texture uploads and final resource transitions, immutable resource versions, no shared texture cache, no LRU, no block pool and no fixed size/VRAM threshold borrowed from another project.

## 2. Dependency and Gate 0 status

The previous streamed-texture RFC identified a bounded-retention and completion-notification gap in the queue/descriptor layer. The current-main implementation of that gate is now in [PR #34](https://github.com/HelaFaye/SixEra/pull/34), stacked on the current default branch rather than the obsolete integration branch.

PR #34 adds:
- overflow-checked `DescriptorSubmissionLease::RetainedStorageBytes()`, including nested resource-reference vector capacity;
- move-only `CommandRecordingBudgetReservation` charges retained by the same queue ticket as the associated resources;
- one shared device budget required for every list in a submitted batch;
- a preallocated 256-entry queue-retirement table, charged against that budget, with admission refusal at its bound;
- nonzero process-local queue identities and `QueueCompletionToken` values returned by ticket commit;
- completion callbacks outside the retirement mutex, while the completed entry's captures remain alive;
- continued fail-closed quarantine after uncertain submission, failed marker signal or device removal.

**Exact-head validation:** CI run [#52256145534](https://github.com/HelaFaye/SixEra/actions/runs/52256145534) passed all four required jobs on PR #34 head `3229c987f28dfc157dfc1fc04aa6e7a896620f0b`: MSVC/Core Check build and tests, Clang-CL build and tests, clang-format/clang-tidy, and compatibility documentation. PR #34 remains an open draft pending review; this RFC is stacked on its branch and must not be treated as merged or ready for implementation until the dependency is accepted into `main`.

The 256-entry cap is a protective bound, not a measured tuning point. The existing device-wide 64 MiB `CommandRecordingBudget` remains the limit in this change. Its retained-container estimate deliberately excludes resource payloads and externally owned `shared_ptr` control blocks; those remain the responsibility of their resource owners.

## 3. Existing SixEra components to reuse

| Component | Existing responsibility | Intended use |
|---|---|---|
| `Graphics/TextureLayout.h/.cpp` | Computes accepted console format, plane, mip, slice and swizzle layout; validates source byte addressing | Canonical console-side layout and byte extents. Reject unsupported/unaddressable layouts; do not duplicate layout math. |
| `Graphics/ConsoleFormats.h/.cpp` | Maps three console depth/stencil format IDs to desktop DXGI equivalents | Format identity mapping only. The 16-bit-to-24-bit depth representation requires conversion; the mapping is not proof that raw bytes can be copied. |
| `Graphics/TextureComputer.cpp` | Exposes title-facing layout and tiled/linear conversion operations | Reuse only its supported conversions. It is not a resource lifetime manager. |
| `Graphics/UnifiedMemory.h/.cpp` | Owns title-visible memory, GPU address translation and placed-resource support | Reuse only where existing memory-pool and residency semantics are demonstrated. It is not assumed to be a generic upload staging allocator. |
| `Graphics/CommandRecorder.h/.cpp` | Records ordered commands and charges recorder command/capture bytes | Record uploads, copies and barriers through the existing ordered command-list path. |
| `CommandRecordingRetirement` | Retains command/resource captures through same-queue marker completion; quarantines uncertain submissions | Own staging buffers, destination resources, source versions, copy footprints and callback contexts until completion is proven. |
| `DescriptorHeapTracker` / `DescriptorSubmissionLease` | Tracks descriptor generations, pins slots and captures resource references | Publish new immutable resource versions through tracked descriptor writes; old versions remain alive through every older lease. |

No current SixEra function calls `ID3D12Device::GetCopyableFootprints` or `ID3D12GraphicsCommandList::CopyTextureRegion`. The native upload path described below is therefore a design target, not an existing capability.

## 4. Ownership model

### 4.1 Generation-safe handle

A stream handle is a slot and generation pair:

```cpp
struct StreamTextureHandle
{
    uint32_t Slot = 0;
    uint32_t Generation = 0;
};
```

A lookup succeeds only when both values match a live record. Releasing a handle advances its generation before the slot can be reused. Every asynchronous read, staging completion and queued operation carries the complete handle plus a monotonically increasing change ID. Late work for an old generation/change is discarded without mutating a newer record.

The handle is not a GPU virtual address, descriptor handle, heap offset or pointer.

### 4.2 Texture record and version

A record owns:
- immutable validated logical description and per-plane `TextureLayout`;
- the currently published immutable resource version, if any;
- an ordered queue of pending changes;
- request-token and byte-coverage state for every required subresource;
- upload/copy completion tokens;
- active/cancelled/retiring logical state;
- accounting for incoming, staging, in-flight, resident and quarantined bytes.

A subresource key is `(plane, mip, arraySlice)`. A 3D texture has one D3D12 subresource per mip; its depth slices are part of that mip's footprint. Do not model each Z slab as an independent array subresource.

### 4.3 Immutable resource versions

The safe first implementation uses copy-on-write:
1. Keep the published version immutable while an older command list may read it.
2. Create a destination resource version for the change.
3. Copy forward untouched subresources only when the resource and format path has been validated.
4. Upload every required new subresource.
5. Wait for the upload/copy completion token.
6. Publish a new descriptor generation referring to the new resource version.
7. Let the old version retire only after all descriptor leases and queue captures that reference it have completed.

Do not update an in-use resource in place without an explicit all-queue exclusion and ownership proof. Copy-on-write may cost memory/bandwidth; optimize only after controlled measurement.

## 5. Orthogonal state domains

Do not collapse independent lifetimes into one status enum.

| Domain | States | Meaning |
|---|---|---|
| Data | AwaitingBytes, Complete, Failed, Cancelled | Every expected byte for each required subresource arrived exactly once. |
| Resource | NotCreated, Creating, Created, CreationFailed | A destination version exists and matches the validated host resource description. |
| Transfer | NotRecorded, Recorded, Submitted, Completed, Quarantined, Failed | Upload/copy work is pending, recorded, submitted, fence-complete or uncertain. |
| Visibility | Unpublished, Publishable, Published, Retiring | The version can be exposed through a descriptor, is visible, or is being retired. |

A change is publishable only when data is complete, the destination resource exists, all required upload/copy operations have been submitted successfully, and all completion dependencies for its final state have passed.

Changes for one handle remain ordered. A later update cannot become visible ahead of an earlier update unless it is a provably independent version/subresource transaction.

## 6. Byte-arrival and coverage contract

Validate all arithmetic before forming a pointer/span:
- `offset <= expectedBytes`;
- `length <= expectedBytes - offset`;
- non-empty ranges fit one registered staging lease;
- handle generation and change ID are still live;
- overlapping ranges are rejected unless a future API explicitly defines duplicate semantics;
- each request token completes or fails exactly once.

Maintain interval coverage per required subresource or explicitly defined packed staging region. A subresource is complete only when its full expected byte range is covered and every request hold succeeded. A dropped, short, cancelled or failed request does not count as complete.

A mip/slice may arrive in chunks, but no incomplete subresource may be uploaded or published. Partial availability is allowed only as an explicitly requested set of complete subresources; it is never inferred from a partially filled byte buffer.

Every asynchronous completion revalidates the complete generation/change ID before changing state. Released buffer addresses are never accepted as valid destinations.

## 7. Source-side TextureLayout eligibility matrix

This table is derived from the current `FormatLayoutOf()`, `TextureLayout::Create()`, `PlaneLayout::Create()` and `PlaneLayout::Addressable()` implementations on SixEra `main`. It describes what the CPU-side console layout code can currently describe, **not** what a host D3D12 adapter has been proven to create/copy.

| DXGI/source format IDs accepted by `FormatLayoutOf` | Source-side interpretation | TextureLayout element geometry |
|---|---|---|
| 1–4 | R32G32B32A32 family | 16 bytes, 1×1 texel |
| 9–18 | R16G16B16A16 and R32G32 families | 8 bytes, 1×1 |
| 19–22 | R32G8X24 / D32S8 family | 4-byte data plane plus a separate 1-byte stencil plane |
| 23–43 | R10G10B10A2, R11G11B10, RGBA8, R16G16 and R32 families | 4 bytes, 1×1 |
| 44–47 | R24G8 / D24S8 family | 4-byte data plane plus a separate 1-byte stencil plane |
| 48–59 | R8G8 and R16 families | 2 bytes, 1×1 |
| 60–65 | R8 and A8 families | 1 byte, 1×1 |
| 67 | R9G9B9E5 shared-exponent | 4 bytes, 1×1 |
| 70–72 and 79–81 | BC1 and BC4 | 8 bytes per 4×4 block |
| 73–78, 82–84 and 94–99 | BC2/BC3, BC5, BC6H and BC7 | 16 bytes per 4×4 block |
| 85–86 | B5G6R5 and B5G5R5A1 | 2 bytes, 1×1 |
| 87–93 | B8G8R8A8 / B8G8R8X8 and XR-bias family | 4 bytes, 1×1 |
| 115 | B4G4R4A4 | 2 bytes, 1×1 |
| 116–117 | Xbox R10G10B10 7E3/6E4 A2 float formats | 4 bytes, 1×1; no current host format conversion is established |
| 118–120 | Console D16S8 / depth-view / stencil-view formats | 2-byte depth/data plane plus separate 1-byte stencil plane; not byte-compatible with the desktop D24S8 stand-in |

The code intentionally rejects several groups, including 96-bit RGB formats 5–8, R1 (66), packed two-pixel formats 68–69, video/palettized formats 100–114 and planar video formats 130–132. Do not infer support from a nearby numeric DXGI value.

### 7.1 Addressable source swizzles

With the current address-pattern implementation and single-sample restriction, the addressable source modes are:
- linear (0);
- standard/display 256-byte (1, 2);
- standard/display 4 KiB (5, 6);
- standard/display 64 KiB (9, 10).

Pipe/bank-XOR modes (17–18 and 21–27) can produce layout metadata, but do not get a CPU address pattern; `Addressable()` is false. The current code also does not make multisampled tiled layouts addressable. Those modes cannot enter the first upload path merely because `TextureLayout::Create()` returned a value.

For 3D textures, `PlaneLayout::Create()` further restricts the legal modes. The current addressable intersection is linear, standard 4 KiB and standard 64 KiB. Display and XOR variants are not accepted as addressable 3D layouts.

### 7.2 Depth/stencil and console-only formats

`TextureLayout` represents the depth/data and stencil planes separately for the depth/stencil families. The custom console IDs 118–120 are mapped by `DesktopFormat()` to desktop IDs 45–47. That mapping changes the depth representation (16-bit console depth to 24-bit desktop depth); it is not a raw byte-copy rule. Any such upload requires an explicit, tested per-plane conversion before host footprint packing.

IDs 116–117 are recognized by the source-layout function but currently pass through `DesktopFormat()` unchanged. They have no validated host D3D12 resource/format conversion path in SixEra. Keep them outside the first host upload matrix until one is independently implemented and tested.

## 8. D3D12 copy-footprint intersection

### 8.1 Host footprint is a separate layout

For each candidate host resource description, call `ID3D12Device::GetCopyableFootprints` and store the returned:
- placed footprint/offset;
- unpadded row-size-in-bytes;
- row count;
- total upload-buffer byte requirement.

Use those returned values to pack the upload buffer. Do not copy `PlaneLayout::Pitch`, tiled byte offsets, mip-tail offsets or console slice pitch into `D3D12_SUBRESOURCE_FOOTPRINT`. Console detiling/conversion and host row-major footprint packing are separate steps.

The conservative D3D12 alignment contract is:
- placed subresource offset: 512-byte alignment;
- row pitch: 256-byte alignment.

Keep those alignments even when a newer device capability advertises relaxed buffer/texture copy pitch. Validate offset, row pitch, row count, depth, multiplication and final buffer range with checked arithmetic.

References:
- [ID3D12Device::GetCopyableFootprints](https://learn.microsoft.com/en-us/windows/win32/api/d3d12/nf-d3d12-id3d12device-getcopyablefootprints)
- [Uploading texture data through buffers](https://learn.microsoft.com/en-us/windows/win32/direct3d12/upload-and-readback-of-texture-data)
- [D3D12_PLACED_SUBRESOURCE_FOOTPRINT](https://learn.microsoft.com/en-us/windows/win32/api/d3d12/ns-d3d12-d3d12_placed_subresource_footprint)

### 8.2 Initial intersection/qualification table

| Candidate class | CPU source layout | Host D3D12 footprint/copy status | First milestone |
|---|---|---|---|
| Single-sample, non-depth colour formats with exact host DXGI identity | Eligible only if `FormatLayoutOf` accepts it and the swizzle is addressable | Obtain footprint at runtime; require host resource creation and a CopyTextureRegion/readback test for the exact format/dimension/flags | First candidate set |
| BC1/BC4 | 4×4 blocks, 8 bytes/block | Requires block-aware row size and copy-region alignment tests using returned footprints | Candidate after uncompressed path |
| BC2/BC3/BC5/BC6H/BC7 | 4×4 blocks, 16 bytes/block | Requires block-aware row size, mip-tail coverage and copy tests; do not infer support from BC7 alone | Candidate after BC1/BC4 |
| Depth/stencil 19–22 and 44–47 | Separate data/depth and stencil planes | Requires plane-subresource mapping, format-support checks, depth/stencil resource flags and full-subresource copy/readback tests | Excluded from first milestone |
| Console formats 118–120 | Separate console depth/stencil layout | Needs explicit 16-bit-to-24-bit depth conversion and per-plane tests; `DesktopFormat()` alone is insufficient | Excluded until conversion exists |
| Xbox-specific formats 116–117 | Source layout recognized | No host resource format mapping currently verified | Excluded |
| Multisampled layouts | Not addressable by current source layout routines | D3D12 multisampled texture copies require the whole subresource rectangle and matching sample counts | Excluded |
| XOR render/depth swizzles (17–18, 21–27) | Layout metadata may exist; CPU address routine reports Unsupported | No valid detile source for this path in current implementation | Excluded |

This is an eligibility plan, not proof that all entries in a row are supported. `GetCopyableFootprints` is documented as adapter-agnostic; its successful return is not proof that the selected adapter supports resource creation or the requested resource flags. Before admitting a format, validate the host resource description, query relevant `D3D12_FEATURE_FORMAT_SUPPORT` capabilities, create the resource on the selected adapter, execute the copy with the debug layer where available, and verify readback bytes. Maintain results per device/driver/path; WARP success is not MI50 qualification.

[CopyTextureRegion](https://learn.microsoft.com/en-us/windows/win32/api/d3d12/nf-d3d12-id3d12graphicscommandlist-copytextureregion) requires compatible formats and valid resource states. For depth/stencil or multisampled copies, the full subresource rectangle must be copied; for multisampled resources, source/destination sample counts must match. The first milestone avoids multisampled and depth/stencil resources rather than trying to infer a partial-copy rule.

### 8.3 Subresource mapping

For 1D/2D arrays and planar formats, compute native D3D12 subresource indices using the public D3D12 mip/array/plane ordering (or `D3D12CalcSubresource` where available). The console `TexturePlane` order, mip-tail storage and host D3D12 subresource indices are different representations; never assume they can be used interchangeably.

For 3D textures, each mip is one D3D12 subresource whose footprint includes its depth. The first milestone requires full-mip byte coverage and a full mip upload; it does not split a 3D mip into independently published Z-slice versions.

## 9. Transfer, completion and publication

### 9.1 Immutable upload batch

An upload batch owns:
- destination resource version;
- each staging resource/range and its CPU-side backing;
- source resource versions needed for copy-forward;
- host footprints, row counts, row sizes and checked buffer offsets;
- source console layout/mip/plane identity and validated conversion result;
- subresource indices and resource-state transitions/barriers;
- change ID and target handle generation.

### 9.2 Queue submission and completion

Use SixEra's native `CommandListRecording` and queue adapter. Queue admission pins the exact descriptor lease and captures all resources synchronously before native execution. The ticket's `QueueCompletionToken` identifies a queue and its internal fence value. Completion is established only after that queue's observed completed fence reaches the token.

A completion callback must be non-throwing, must not assume the callback context outlives its captured owner, and must retain that owner in `additionalCaptures`. PR #34 processes callbacks outside the retirement mutex, while the retired entry's captures remain alive. Do not publish from a local capture destructor and do not treat `ExecuteCommandLists` or a successful `Signal` call alone as completed GPU work.

The first implementation constrains uploads and the final resource transition to one queue. A later multi-queue design must retain a resource against every queue that can access it; a completion token from one queue cannot retire another queue's reads.

### 9.3 Descriptor publication

After the upload/copy token completes:
1. Select a descriptor slot that is not pinned by an older submission.
2. Publish the resource version through the tracked descriptor write path.
3. Bind/use it through a descriptor lease as normal.
4. Keep the old descriptor/resource version alive through all previously issued leases and queue captures.
5. Reuse the old slot/resource only after every relevant lease and queue completion point has retired.

Descriptor-slot generation and stream-handle generation are distinct. Never bypass `DescriptorHeapTracker` or its fail-closed behavior.

## 10. Cancellation and failure semantics

| Failure point | Required behavior |
|---|---|
| Invalid handle/generation, bounds or format/layout | Reject before allocating/writing; published version unchanged. |
| Read allocation or read failure | Fail the change; release only buffers not held by another outstanding read. |
| Partial coverage / missing request completion | Do not record upload; preserve published version. |
| Resource creation or footprint validation failure | Release unsubmitted staging; fail the change. |
| Upload recording/admission fails before native execution | Cancel the batch; local unsubmitted captures can be released. |
| Descriptor snapshot invalidates before submission | Reject the whole batch before Execute. |
| Execute may have reached the queue but marker signal fails | Quarantine all potentially GPU-visible captures; do not publish or reuse them. |
| Device removal / uncertain teardown | Preserve the existing fail-closed quarantine semantics. |
| Descriptor publication fails after transfer completion | Do not expose the new version; retire it only through explicit safe ownership. |

Cancellation after native submission means “do not publish when completion arrives.” It never means “free the memory now.”

## 11. Budgets and back-pressure

Gate 0 uses the existing 64 MiB device-wide command/capture budget with queue-retained descriptor/container charges from PR #34. It does not yet define texture subsystem byte limits.

The texture subsystem must have separate configurable/measured limits for:
- incoming/read buffers;
- staging bytes allocated;
- staging bytes submitted and still in flight;
- destination resource bytes;
- old/new versions overlapping during copy-on-write;
- host-retained or spilled bytes if a later cache is approved;
- quarantined bytes (tracked separately and not assumed reusable).

Use DXGI/D3D12 memory-budget evidence with adapter/driver/sample context where applicable. Apply conservative fail-closed back-pressure when a reservation cannot be obtained. Do not copy PengVIn block sizes, Vulkan memory-heap logic, AMD-specific GTT arithmetic, or VODKA/Darner numeric thresholds.

## 12. Implementation sequence

### Gate 0 — queue and descriptor ownership

- Current-main implementation is available in PR #34 and its four hosted CI gates passed on exact head `3229c987f28dfc157dfc1fc04aa6e7a896620f0b`.
- PR #34 still requires review and merge before the dependent texture runtime is based on `main`.
- No Windows D3D12 device qualification is claimed.

### Phase A — pure state model

1. Add generational handle records and ordered change IDs.
2. Add subresource request-token and exact interval-coverage tracking.
3. Test overlap, gap, duplicate, overflow, stale generation, late completion, cancellation and out-of-order reads.
4. Keep all tests independent of D3D12 objects/resources.

### Phase B — layout/footprint matrix and staging

1. Encode the format and swizzle eligibility rules from Sections 7 and 8 as data-driven tests.
2. Add an offline matrix test that compares `FormatLayoutOf`, `TextureLayout::Create` and `PlaneLayout::Addressable`.
3. On Windows test devices, query `GetCopyableFootprints` for each candidate host description and capture its row sizes, row count, depth, aligned pitch, placement offsets and total bytes.
4. Add bounded staging leases using the returned host footprints.
5. Begin with exact-host-format single-sample colour formats; add BC, then depth/stencil and console-specific conversions separately.
6. Prove no upload can observe incomplete byte coverage.

### Phase C — D3D12 upload and completion

1. Create destination versions and validated copy-forward operations.
2. Record copies/uploads/barriers through the existing command-list adapter.
3. Capture every resource and staging allocation in the queue ticket.
4. Advance transfer state to Completed only after the queue completion token is observed.

### Phase D — descriptor publication/retirement

1. Publish a new tracked descriptor generation only after transfer completion.
2. Retain old resource versions until every old lease and queue capture retires.
3. Test cancellation, invalidation, failed signal and device-removal quarantine end to end.
4. Prove descriptor-slot and texture-handle reuse cannot alias an older generation.

### Phase E — telemetry and measured optimization

Record pending/read/staging/upload/resident/retained/evicted/reused/failed/quarantined bytes and counts, plus time waiting on reads, upload completion and budget availability. Every structured telemetry stream must be configurable, opt-in/default-off and explicitly disableable. Only after baseline correctness should block pooling, content sharing, LRU or asynchronous upload scheduling be considered.

## 13. Required synthetic and device tests

Synthetic CI must cover:
1. stale generations and slot reuse;
2. concurrent/out-of-order read completion and exact coverage;
3. overlapping, duplicate, missing, short and out-of-bounds byte ranges;
4. cancellation before and after submission;
5. complete versus partially filled mip/slice;
6. 1D/2D arrays and 3D mip/depth mapping;
7. depth/stencil plane mapping where that class is enabled;
8. copy-forward preserving untouched subresources;
9. resource creation, footprint, staging and upload allocation failures;
10. recorded/not-submitted, submitted/not-complete and completed-token transitions;
11. failed marker signal and device-removal quarantine;
12. descriptor lease held across resource-version replacement;
13. queue-budget exhaustion and release only after retirement;
14. host footprint row/offset/total-byte overflow and alignment cases;
15. compressed block edge, row count and mip-tail cases.

Device integration must then exercise real D3D12 resource creation, copy footprints, copy/readback, resource-state transitions, queue/fence completion, descriptor lease lifetime and actual adapter format support. Host tests, WARP tests, mocked fences and synthetic buffers are not MI50 qualification.

No game package, executable, screenshot, shader dump, capture, proprietary SDK material or title-derived layout belongs in Git/CI. Use synthetic fixtures exclusively.

## 14. Non-goals for the first milestone

- No Vulkan backend or Vulkan heap-flag policy.
- No RDNA4/RTX/Intel/AMD-vendor-specific thresholds copied from donor projects.
- No guessed console structure, undocumented method slot, proprietary SDK sample or reverse-engineering-project ABI dependency.
- No title offsets, signatures, GTA VI assets or captures.
- No claim of sparse-resource support.
- No shared texture cache, host spill cache, block allocator or LRU before the basic lifecycle is correct and measured.
- No performance, title-compatibility or MI50 claim from synthetic CI.

## 15. Acceptance criteria

The design may move to runtime code only when:
- PR #34 is reviewed and merged, and the merge-based exact-main state remains green;
- the supported source-layout × host-footprint intersection is encoded in tests;
- every enabled host format/dimension/plane/mip class has an actual resource-create/copy/readback result on the target adapter;
- data coverage and generation/ordering tests pass;
- queue completion, descriptor publication and old-version retirement are tested end to end;
- any future source-code reuse from PengVIn is reviewed file by file for provenance and licence.

The first implementation is complete only when synthetic correctness tests pass and a physical Windows D3D12 device validates the resource/fence lifecycle. Host-only CI is not device qualification.
