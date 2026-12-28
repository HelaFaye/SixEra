# SixEra porting decisions and provenance

Last updated: 2026-12-22

## Source roles

| Source | Exact revision | Role in SixEra | Boundary |
|---|---|---|---|
| HelaFaye/OpenEra | `4512c123b1c4330e91daa361ebd2cc5c04b63573` | Native C++20 base and primary product architecture | OpenEra's original CONTRIBUTING applies to OpenEra only and remains unchanged. |
| HelaFaye/Belobug-VIctory | `7048b758c18635fecec685ab2fcfcc0c5d68fd41` | Full VIctory feature reference, pinned as submodule `vendor/VIctory` | Private repository; access required. Workspace declares GPL-3.0-or-later. Preserve all source notices. |
| Marvisak/VIctory, fxceless, DexNom and other credited contributors | Exact source commits are recorded in the pinned repository history and per-feature records | Upstream code provenance | Preserve upstream credits, commit attribution and licence for each file/port. |

## Core decision

SixEra is not a conservative general-purpose subset and is not a second engine launcher. Its target is the VIctory feature set implemented on OpenEra's C++ foundation. All general platform features and GTA VI-specific optimizations are in scope for parity. VIctory is kept as an immutable source reference while the native C++ modules are ported and tested.

## Current source-admissibility rule

The full-parity objective and the private source repository's asset policy do not override SixEra's main-branch clean-room rules. Do not copy or translate undocumented reverse-engineered GUIDs, interface/vtable layouts, calling conventions, game-specific memory structures, shader identifiers, runtime mappings, hook offsets, title build identities, signatures, title-derived BVH layouts, builder metadata, or traversal assumptions from VIctory/Belobug or another reverse-engineering project. Generic algorithms and public API/ISA semantics may be implemented independently from public references with synthetic tests. Establish undocumented title behavior only through public sources or controlled observation of a title the user owns. Keep source facts, observations, inference, and unknowns distinct. The BCPack table exclusion remains in force; no source-project policy exception transfers to SixEra.

## Feature disposition

| VIctory feature family | SixEra disposition |
|---|---|
| Loader, PE inspection, profiling, module loading, crash reporter, TLS/unwind | Port complete capability parity into the native C++ loader; preserve OpenEra implementation where stronger and add parity tests. |
| HLE/runtime services: kernel, memory, files, storage/DirectStorage, XMem, GameInput, audio, Gaming Runtime, async | Full parity; adapt each module into OpenEra shim boundaries. |
| D3D12 backend, D3D12.X objects, queue/list lifecycle, descriptors, memory, texture/sparse paths | Full parity; native C++ port, with explicit fences/ownership/lifetime tests. |
| Thin recording, parallel list translation, async submit/joined preparation | Port as first-class performance features; preserve ordering and bounded workers. |
| Write guards, descriptor journal/mirroring, shader-write landing/relay, card-side steps | Port full semantics; compare with OpenEra memory/physical-memory/GPU-address maps. |
| Shader IR/SSA, flow structuring, EXEC/wave semantics, descriptor-resource tracing, DXIL emitter, shader/pipeline cache and warm-up | Full parity; preserve shader correctness tests and add independent synthetic fixtures. |
| GTA build profiles, Series S/X options, output sizing, renderer patch switches, frame interval, ambient settling, texture streaming | Port all licensed feature behaviour into isolated profile/config controls. Never use source defaults without measurement. |
| GTA keyboard/mouse and controller mapping | Port, then validate against GTA VI specifically; the source documents a GTA V-style preset, which must not be assumed correct for VI. |
| Ray tracing/BVH/indirect lighting and visual workarounds | Independently implement generic algorithms from public specifications and synthetic fixtures. Do not copy title-derived BVH layouts, builder metadata, traversal assumptions or shader identifiers from VIctory/Belobug. Actual-title validation is a separate gate. |
| FSR/FidelityFX integration | Port bridge and capability logic; SDK binaries remain external unless redistribution rights are verified. |
| Frame capture/replay, pass timing, shader variants, diagnostics and HUD | Full parity; synthetic CI only, real title traces outside Git. |
| Asset-policy guard, runtime path guard, hooks and CLI workflows | Adapt into SixEra's native repository and C++/PowerShell conventions. |

## Explicit exclusions / blockers

- The Belobug asset policy says its 77,982-byte `bcpack-tables.bin` is not covered by that repository's licence. Do not copy or distribute it and do not link it into a SixEra binary without a separate written licence/permission. A replacement must be lawfully sourced and independently validated.
- Do not redistribute the game's executable, package data, models, textures, sounds, video, text, shader dumps, screenshots, memory dumps or other proprietary assets.
- No proprietary GDK headers, samples, libraries, SDK dumps, console firmware, certificates, keys or Microsoft system binaries.
- Third-party libraries and assets bundled or referenced by the VIctory tree require separate licence/provenance review before copying into the native SixEra distribution.
- Runtime SDK/DLL files for FidelityFX/FSR stay external unless redistribution is explicitly licensed.

## OpenEra backport rule

**Only changes that independently comply with OpenEra's original `CONTRIBUTING.md` may be backported.** Each proposed backport requires a separate review of source admissibility, clean-room evidence, behavior/layout provenance, retained attribution and notices, regression tests, and all applicable OpenEra CI gates. GPL compatibility alone does not establish eligibility. If a change's compliance cannot be demonstrated, it remains SixEra-only or is omitted.

## Port record template

For every subsystem port, record:
- source repo + immutable commit + paths;
- file-level original author/notices/licence;
- destination C++ files and architecture adaptation;
- differences in threading, ownership, synchronization, errors and persistence;
- tests added and exact CI run;
- actual-title/driver/hardware benchmark evidence or explicit "not run".

## D3D12 descriptor integration decisions (2026-12-19 review)

These are integration constraints derived from the public D3D12 contract, not permission to copy undocumented console layouts from another project.

- Descriptor handles identify opaque driver-defined descriptors. Never dereference handles or inspect/serialize descriptor bytes. A handle does not retain its descriptor heap, and descriptor contents do not retain the referenced resource for the application; SixEra must own those lifetimes.
- CPU-timeline `CopyDescriptors` range totals must match, while source and destination range segmentation can differ. Null range-size pointers mean one descriptor per range. Heap types must match, and source ranges must be from non-shader-visible heaps.
- CPU descriptor copies whose source and destination ranges overlap are invalid and have undefined results. They are not memmove operations. Reject overlap before tracker or metadata publication. Reject malformed bounds and conflicting destination writes without partially changing tracker state.
- CPU descriptor APIs are free-threaded only when accesses do not conflict. Synchronize CPU writes with in-flight GPU reads of the same descriptor locations using the appropriate queue/fence model. Multi-queue use requires completion of every relevant queue.
- `SetDescriptorHeaps` replaces all previously bound heaps. Descriptor-table state is undefined after a heap change until rebound. Track heap identity and root-table bindings with the root signature's range and volatility semantics.
- The current SixEra console shim's mapped write methods include SRV/UAV/RTV/DSV/sampler. CBV mapping is not present in the inspected slot table and remains an explicit evidence-driven audit item. Do not invent a console-only vtable slot.
- GPU-timeline descriptor copying is separate from the currently mapped CPU device-copy methods. Check SDK/device-interface availability and record its status separately.
- `DescriptorDirtySet::Take()` exchanges words individually, and `DescriptorRecordTable::Get()` reads only the atomic key. The runtime owner must use guarded per-slot state and a documented publication/drain protocol; neither primitive provides a heap-wide coherent snapshot.

Public references:
- [Direct3D 12 Resource Binding Functional Specification](https://microsoft.github.io/DirectX-Specs/d3d/ResourceBinding.html)
- [ID3D12Device::CopyDescriptors](https://learn.microsoft.com/en-us/windows/win32/api/d3d12/nf-d3d12-id3d12device-copydescriptors)
- [ID3D12Device::CopyDescriptorsSimple](https://learn.microsoft.com/en-us/windows/win32/api/d3d12/nf-d3d12-id3d12device-copydescriptorssimple)
- [ID3D12GraphicsCommandList::SetDescriptorHeaps](https://learn.microsoft.com/en-us/windows/win32/api/d3d12/nf-d3d12-id3d12graphicscommandlist-setdescriptorheaps)
- [Creating Descriptor Heaps](https://learn.microsoft.com/en-us/windows/win32/direct3d12/creating-descriptor-heaps)

### Descriptor API integration status — 2026-12-19

The PR #5 successor extends existing SixEra D3D12 stand-in methods for mapped SRV/UAV/RTV/DSV/sampler writes and CPU descriptor copies. API operations and generation publication share tracker access transactions; multi-range copies preserve independent source/destination segmentation and reject overlapping source/destination slot sets before native execution. The tracker stores resource ownership/version metadata, not opaque descriptor memory bytes. Full descriptor mirror population, CBV support if independently verified, direct title-memory write-watch, root-table capture and queue/fence retirement remain unimplemented. No OpenEra backport is implied.

### Descriptor API integration checkpoint — 2026-12-19

PR #5 at `b4fb617c3586d78b19f661a7f8830af18f6770f2` now tracks native heap lifetime and mapped API descriptor writes/copies through existing SixEra stand-in entry points. Native writes/copies are serialized with metadata publication; the tracker records generation and resource lifetime metadata without inspecting descriptor bytes. CPU copy range expansion follows the documented D3D12 contract and rejects overlapping source/destination ranges. Exact-head [workflow #50548904528](https://github.com/HelaFaye/SixEra/actions/runs/50548904528) is in_progress/pending. Build and test (MSVC + Core Check): completed/failure; Build and test (Clang-CL): in_progress; clang-format and clang-tidy: completed/failure; Compatibility docs: completed/success CBV remains explicitly unaudited/unmapped in the observed console slot table; direct title-memory writes and full root-table semantics remain separate evidence-driven gates. No OpenEra backport is implied.

## Descriptor write-watch evidence — 2026-12-20

Draft SixEra PR #5 is at [`32bf77c5fd64b5e2f551f525527d33463c9f06dd`](https://github.com/HelaFaye/SixEra/commit/32bf77c5fd64b5e2f551f525527d33463c9f06dd), stacked on the PR #3 descriptor record-table head. The native descriptor path now includes mapped API writes/copies, root-signature/table capture, static/volatile descriptor-generation validation, move-only multi-heap leases and write-watch observation for direct writes into translated title descriptor allocations. The write-watch probe is per allocation; pre-submit lease preparation polls/resets each referenced heap; XMem get/reset write-watch shims also notify the tracker. Dirty pages conservatively invalidate all intersecting slots; a dirty write reported against an active lease poisons that heap. Unwatchable translated allocations fail closed.

The observer does not inspect, decode or populate native desktop descriptor bytes. OS page granularity may invalidate neighboring descriptor slots, and write-watch does not prevent CPU writes racing after a poll. Root-signature `DATA_*` resource-data semantics remain unenforced. The lease is not connected to the common queue execute/signal path, so queue/fence attachment, retirement and quarantine remain Engineer 2 work. This is not complete descriptor parity and is not GTA VI runtime qualification.

Exact-head [workflow #50563798306](https://github.com/HelaFaye/SixEra/actions/runs/50563798306) is queued; no green result is claimed until all required jobs pass. No OpenEra backport is implied.

<!-- current-descriptor-handoff:2768f62cd263d9ca481f3dbfe220510fd1a774c9 -->
### Descriptor write-watch and lease decision — current checkpoint 2768f62cd263d9ca481f3dbfe220510fd1a774c9

Keep write-watch as a conservative invalidation signal only. Probe each title-provided descriptor allocation; do not infer `MEM_WRITE_WATCH` from the XALLOC callback or allocation attributes. If the allocation cannot be observed, reject submission for that heap. Dirty OS pages invalidate every intersecting descriptor slot; if a slot is pinned, poison the heap. Page granularity can conservatively invalidate neighboring descriptors.

Do not read or guess undocumented descriptor-byte layouts. The current tracker stores generations and opaque resource-lifetime references; it is not a populated native descriptor-byte mirror. Do not claim write-watch prevents a raw CPU write racing after the poll. A separate synchronization/ownership contract is needed before treating a prepared lease as atomic against title CPU writes.

Root-signature descriptor flags are retained and static descriptor generations are validated; resource-data `DATA_*` promises are not yet enforced. Direct heap indexing remains rejected. Queue/fence attachment is not implemented. PR #5 exact-head run #50564569532 has Clang-CL and compatibility docs passing, with MSVC/Core Check and clang-tidy failing; see the current Engineer 1 handoff. No OpenEra backport is implied.

## Port record: `v_cvt_rpi_i32_f32` exact half-up rounding — 2026-12-22

- **Source:** HelaFaye/Belobug-VIctory (now Belobug-VIctory) commit `5e57c766895964aaf3b3d3fac1d7107e2c3b8a6b`, `crates/victory-shader/src/emit/lower.rs` (the `v_cvt_rpi_i32_f32` arm), merged to that repository's `main` by PR #5 (`de8b4eff0`). That commit ports larpcity/larp `d09d7bbb` (#2095). Licence: GPL-3.0-or-later (workspace `Cargo.toml`). In the pinned `vendor/VIctory` revision since `7048b75` (2026-12-22).
- **What was taken:** the fact only. `v_cvt_rpi_i32_f32` is `floor(src + 0.5)` on the exact value (AMD RDNA2 ISA); adding 0.5 in f32 first rounds `0.49999997` to 1 and moves odd integers in [2^23, 2^24) up by one. No Rust code was translated: the HLSL helper `RoundHalfUp` is written fresh, the same change as OpenEra PR #28, so it is eligible for OpenEra on its own terms.
- **Destination:** `src/Graphics/Rdna2Translator.cpp` (preamble helper and the opcode's expression). No threading, ownership, synchronization, error or persistence change.
- **Tests:** `v_cvt_rpi_i32_f32 rounds the exact value half up` in `tests/NativeShaderRenderTests.cpp` (WARP). CI ran on Windows and passed both new tests on WARP (MSVC + Core Check and Clang-CL, run 51049059840 on PR #15's final head `adafebf`, 378 of 378; PR #18's run 51047426678 passed too). (This record first said CI was blocked by billing; that was never checked, and only the private Belobug repository is blocked.) WARP is not a Radeon driver. On Linux: the translator built with MinGW and run under Wine translates the test program fully; the old and new formulas evaluated in f32 give 1/8388610 and 0/8388609 on the two discriminating inputs; clang-format 22.1.8 is clean.

## Port record: `v_mov_b32` abs/neg as sign-bit operations — 2026-12-22

- **Source:** HelaFaye/Belobug-VIctory (now Belobug-VIctory) commit `5e57c766895964aaf3b3d3fac1d7107e2c3b8a6b`, `crates/victory-shader/src/emit/lower.rs` (`modified_src_bits`, `src_unmodified`), merged to that repository's `main` by PR #5 (`de8b4eff0`). That commit ports larpcity/larp `d09d7bbb` (#2095). Licence: GPL-3.0-or-later (workspace `Cargo.toml`). In the pinned `vendor/VIctory` revision since `7048b75` (2026-12-22).
- **What was taken:** the behaviour only: VOP3 `v_mov_b32`'s `abs` clears bit 31 and `neg` flips it, on the raw bits. The translation had dropped both modifiers. No Rust code was translated; the HLSL (a `b` source type in `TypedSource`) is written fresh, the same change as OpenEra PR #31.
- **Evidence and limits:** the hardware behaviour is larp's reading; it has not been checked on an RDNA card. On the owner's Vega iGPU, Belobug's earlier float-based lowering flushed `-|0x00000001|` to `0x80000000`, which is why this uses bit operations.
- **Destination:** `src/Graphics/Rdna2Translator.cpp`. No threading, ownership, synchronization, error or persistence change.
- **Tests:** `v_mov_b32 applies abs and neg to the sign bit alone` in `tests/NativeShaderRenderTests.cpp` (WARP; expects `1, 1, 0, 1`, the old translation gives `0, 1, 1, 1`). CI ran on Windows and passed both new tests on WARP (MSVC + Core Check and Clang-CL, run 51049059840 on PR #15's final head `adafebf`, 378 of 378; PR #18's run 51047426678 passed too). (This record first said CI was blocked by billing; that was never checked, and only the private Belobug repository is blocked.) WARP is not a Radeon driver. On Linux: the translator built with MinGW and run under Wine now emits the bit operations for the test program and translates it fully; clang-format 22.1.8 is clean.
- **Title/hardware evidence:** not run.

## VIctory pin moved to `7048b75` — 2026-12-22

- **From** `8f27949d74de1da2caf8aa597fdcd328b85ea906` **to** `7048b758c18635fecec685ab2fcfcc0c5d68fd41`, Belobug's `main` after its PR #17. 48 commits, 31 files (2,589 insertions, 72 deletions), all GPL-3.0-or-later. Approved by the owner on 2026-12-22, as `AGENTS.md` requires.
- **What the range brings** (Belobug's `docs/upstream-review.md` records each port's source): PR #5, translator fixes and AMD branch rewrites ported from larpcity/larp and skuza-oss/vodka, the AMD glass-prepass fallback, and the Wine/Proton test harness; PR #16, rectangle-list vertex ranges summed in u64 (MrEikka/jaxe `82b5623`) and a fixed glass adapter test; PR #17, 16-bit rectangle corners rounded to nearest even with NaNs kept (jaxe `735b23a`) and a UAV barrier keeping a depth texture's twin (jaxe `c3a9cd2`); PRs #12 to #15, documentation and Belobug's CI (now run only by hand).
- **Nothing is ported by this change.** The submodule is a reference, not built into SixEra. The two translator fixes SixEra already has (#15, #18) were written fresh from the same facts; the jaxe fixes have no counterpart in SixEra's C++ (no CPU rectangle-list expansion, no CPU half conversion, no depth twins).
- Dated handoffs and design documents still name `8f27949`: they record what was pinned when they were written.

## Port record: 16-bit float results rounded as the RDNA2 ISA does — 2026-12-23

- **Source:** the same change as HelaFaye/OpenEra PR #33 (`26a152d`, `3f17fb0`), written fresh for OpenEra's HLSL translator, which SixEra shares. The facts: AMD's RDNA2 ISA rounds `v_cvt_f16_f32` and other 16-bit float results as the MODE register says (to nearest even by default) and `v_cvt_pkrtz_f16_f32` toward zero; HLSL's `f32tof16` may round either way, and WARP truncates (measured in Belobug-VIctory's Windows CI, PR #19, and in OpenEra's CI on `26a152d`). Belobug's Rust lowering (`f16_nearest`, behind `VICTORY_F16_NEAREST`) was not translated; the HLSL here is new.
- **Destination:** `src/Graphics/Rdna2Translator.cpp` (`ToH` rounds to nearest even on the bits; new `ToHZ` truncates, for `v_cvt_pkrtz_f16_f32`); `src/Graphics/ShaderCache.h` (translation folder `Dxil3` → `Dxil4`, since the output changes; #15 and #18 also changed it without a rename, and this covers them).
- **Tests:** `16-bit float conversions round as the ISA says` in `tests/NativeShaderRenderTests.cpp` (WARP). In OpenEra's CI it failed before the fix and passes with it (330/330). `ToH` and `ToHZ`, ported line for line to Python, match IEEE references on 499,206 f32 values.
- **Title/hardware evidence:** not run. Unlike Belobug, there is no switch: every 16-bit float result now costs a few integer instructions more than `f32tof16`.

## Decision: where a future BCPack port starts — 2026-12-23

- **Not ported yet.** SixEra has no BCPack decoder (`docs/ENGINE-INTEGRATION.md` lists it under `victory-formats`), and OpenEra's DirectStorage shim refuses BCPack requests (`src/Kernel/StorageShims.cpp`, "not decoded yet").
- **Start from Belobug-VIctory `74afeed` or later, not the pinned `7048b75`.** Two decoder fixes landed after the pin, both checked against Ahmet-Dedeler/bcpack-rs `95da8ca` (MIT OR Apache-2.0), an independent decoder whose README reports matching a reference decoder on 85.8 M retail blocks:
  - Belobug PR #23 (`fb91afb`): BC7 dictionary indices read as Microsoft's decoder (`BCPack.dll`) reads them, after bymsec/victory-rx580 `d0a965d`; Belobug's switch `VICTORY_BC7_INDEX_FIX=0` restores the old reading. Before it, 13,281 of 121,007 BC7 blocks differed from bcpack-rs; after it, none.
  - Belobug PR #25 (`74afeed`): a lane that has decoded its symbols asks for no more input, as in bcpack-rs `rans::phase1` (after Microsoft's `mdu_minirans.v`). Before it, Belobug refused every stream with a one-symbol fragment.
  - With both, Belobug and bcpack-rs agree on all six formats over bcpack-rs's synthetic streams (Belobug's `docs/upstream-review.md`, 2026-12-23).
- **Tables.** Belobug's built-in table stays excluded (no licence). bcpack-rs ships its own tables (`data/*.json`) under MIT OR Apache-2.0, but its findings say some were filled "from the format's tables as carried by a reference decoder": check that provenance before taking them.
- **Not verified:** how either fix looks in the title.


## Port record: descriptor dirty-slot and generation-record primitives — 2026-12-26

- **Source:** HelaFaye/Belobug-VIctory (formerly HelaFaye/Belobug-HUD-Audit-Handoff), commit `8f27949d74de1da2caf8aa597fdcd328b85ea906`, `crates/victory-gpu/src/descriptor/host.rs`; workspace licence GPL-3.0-or-later.
- **What was ported:** the reusable atomic dirty-slot bitmap / masked scans / partitioning / drain semantics and generation-keyed slot-record / striped-lock data structures. These are generic host-side synchronization primitives. The port does not copy title-specific descriptor layouts, undocumented console interface mappings, or proprietary descriptor bytes.
- **Destination:** `src/Graphics/DescriptorDirtySet.cpp/.h`, `src/Graphics/DescriptorRecordTable.cpp/.h`, with synthetic tests in `tests/DescriptorDirtySetTests.cpp` and `tests/DescriptorRecordTableTests.cpp`.
- **Integration:** the primitives are incorporated into the native descriptor tracking and queue-retirement work. Combined descriptor/queue integration passed exact-head run [#51038716094](https://github.com/HelaFaye/SixEra/actions/runs/51038716094) across MSVC + Core Check, Clang-CL, clang-format/clang-tidy and compatibility docs. That is host/synthetic evidence, not real D3D12 device or GTA VI qualification.
- **Boundary:** preserve source notices and provenance. The OpenEra contribution policy remains stricter and independently governs any proposed OpenEra backport.


## Decision — DirectStorage access telemetry, 2026-12-28

- Collection is controlled by `diagnostics.access_stats`, default `false`; no implicit profiling, automatic repacking, or prefetch is enabled.
- Instrument only existing DirectStorage file-source reads and explicit memory-source copies. This is not a general CPU/GPU profiler and does not cover ordinary Win32/C-runtime file I/O or shader loads.
- Preserve `exact`, `source_span`, and `address_only` provenance. Do not infer exact file offsets for transformed or unmapped memory.
- Each admitted request holds an operation lease over its source read/copy and provenance publication. Shutdown closes new admissions, drains admitted requests, and only then freezes the report.
- Keep real access reports local. CI and review fixtures use synthetic paths/counters only; no title files, profile output, traces, or captures belong in GitHub.
- This SixEra implementation is reviewed independently. OpenEra PR #26 remains governed by OpenEra's original contribution policy; no OpenEra merge or backport is implied.
