# PortWatch VI upstream review and ARM64/gfx906 adaptation

Date: 2026-12-21  
Status: source triage and adaptation plan; **no upstream code has been copied or synchronized by this review**.

## Target and decision rule

The target is the Orange Pi 5 Plus (RK3588, 16 GiB system RAM) with an AMD Instinct MI50 (32 GiB, GFX906/Vega 20) over OCuLink. Hardware mismatch is an adaptation requirement, not a reason to reject a useful upstream feature. Review code for behavior, invariants, algorithms, tests and provenance; then adapt to the ARM64/Linux + Wine/Proton + Vulkan/RADV execution path and the MI50's actual feature set.

All title-specific work remains SixEra-only unless a separate review proves it independently satisfies OpenEra's original `CONTRIBUTING.md`. Preserve every source commit, path, author notice and licence. Never use a DMCA-blocked re-upload as a substitute for an unavailable upstream source.

## PortWatch snapshot quality

The checked-in PortWatch VI `data/community.json` and `data/tracker.json` snapshots were last updated on 2026-12-11 (UTC), so their scores are historical signals, not a live 2026-12-21 ranking. The community snapshot's leading entries were VODKA 92.1, LarpCity/CNF 90.4, MiniXS 90.3, larp-amd 88.1, larp-xmem 86.9, victory-bogdy 84.8, ReVictory-RDNA3 83.0, ReVIctory 80.8, JustCity 80.8, VIctory-xmem 80.5, Kestrel-Next 75.0 and victory-rx580 72.0.

Direct source checks on 2026-12-21 found:

| Source | Latest relevant upstream state checked | Availability / disposition |
|---|---|---|
| [VODKA](https://github.com/skuza-oss/vodka) | `da4549a766325faecbd58d7c0b830b1614d2b44b`, v0.8.1, 2026-12-19 | Public, active, GPL-3.0. Strong Linux/Proton packaging and runtime-adaptation donor; not a direct VIctory update. |
| [JustCity](https://github.com/JustNowaa/JustCity) | `448a2a8c4d30c0520d79aebd9e34be2e2d3b2740`, 2026-12-07 | Public, GPL-3.0. High-value mip residency/texture streaming donor. |
| [Kestrel-Next](https://github.com/niansi12580/kestrel-next) | `77f9755ef5ad6fb7831cf7a73f0bad4c299ab17c`, v0.20.9 code release 2026-12-19; 2026-12-21 latest commit only changes its PortWatch icon | Public, GPL-3.0-or-later. Useful memory-budget, allocator-lease and pager-window designs. |
| [VIctory RX580 / Old Wolf](https://github.com/bymsec/victory-rx580) | `533901a4adc77b69e80072069e4e6e82f380f445`, 2026-12-09 | Public, GPL-3.0. Useful format/parser and allocation diagnostics; isolate title-specific and table assets. |
| [VIctory AMD-XEN](https://github.com/GeoKuz/victory-amd-xen) | `5fcbfc3f7eb4af4297ca8e99bb6ea795d20a53aa`, 2026-12-03 | Public, GPL-3.0. Memory soft limits and low-mip-first behavior are candidates; README targets Windows x64 / RDNA2+. |
| [PengVIn](https://radicle.network/nodes/iris.radicle.network/rad%3Az2K8fticzSEZb5PF9YDFk2GHY3V3b) | Official Radicle project ID `rad:z2K8fticzSEZb5PF9YDFk2GHY3V3b`; backup mirror exposed unstable source snapshot `ca1766ea8a49` dated 2026-12-21 05:36 UTC | Official source is Radicle. Mirror is explicitly a backup and is not the source of truth. Useful feature donor; not a drop-in binary. |

Several projects high on the 2026-12-11 scoreboard are no longer available from their original GitHub endpoints. In particular, `iceboerg00/larp-amd` and `DekompileDisDih/larp-xmem` return HTTP 451 DMCA blocks dated 2026-12-16. Other high-ranked names are missing or not resolvable through the public GitHub API. These are marked unavailable; no re-upload or mirror is being substituted.

## Highest-value feature donors

### 1. VODKA — Linux/Proton execution path

VODKA is a GPL-3.0 fork of Larp, itself an Xbox Series compatibility layer. Its Linux guide runs the Windows x64 runtime through umu-launcher plus Proton or a configured Wine prefix; D3D12 is provided by vkd3d-proton and DXGI by DXVK. It has a native Tauri launcher, path/environment translation, prefix setup, verified shader-compiler installation, package allowlisting and Linux test workflows.

Important limits in the current upstream implementation:

- `linux/build.sh` cross-builds `x86_64-pc-windows-msvc` with `-C target-cpu=x86-64-v3`; `linux/build-native.sh` explicitly requires `Linux x86_64`; `linux/package.py` only accepts an ELF64 x86-64 launcher. The current distribution is not ARM64-native.
- The README requires an x86-64-v3/AVX2 CPU, Vulkan, and NVIDIA RTX or Radeon RX 6000+ / RDNA2+ with at least 8 GiB VRAM. AMD support is labelled experimental. This does not describe MI50/GFX906 support.
- `.github/workflows/linux.yml` checks shell syntax/ShellCheck, launcher fixtures, portable archive packaging, selected Rust crates and a native Tauri launcher smoke test under Xvfb/DBus. It does not perform a real game/GPU test on Linux.
- Open VODKA PR #204 is a Linux/Proton support report with an RTX 5070 Ti and GE-Proton 11-17. It is useful precedent but is not MI50 evidence.

Adapt the runtime/runner and environment-handling concepts, not the Tauri launcher wholesale. SixEra's product should remain one coherent runtime. A thin ARM64 launcher can select FEX/Wine/Proton, set up the guest rootfs and Vulkan thunk, translate paths, and capture hardware/driver identity without introducing a second engine.

### 2. FEX + Wine/Proton + vkd3d-proton — candidate ARM64 bridge

[FEX](https://github.com/FEX-Emu/FEX) is an ARM64 Linux user-mode emulator for x86 and x86-64. Its documentation describes AVX/AVX2 translation, use with Wine/Proton, and forwarding Vulkan API calls to host system libraries. The FEX Proton guide describes running Steam Proton inside its x86-64 environment. This suggests a testable route:

`ARM64 Linux host → FEX x86-64 rootfs → x86-64 Wine/Proton → SixEra/VIctory Windows x64 process → vkd3d-proton → FEX Vulkan thunk → ARM64 Mesa RADV → MI50`

This is a hypothesis to qualify, not a proven stack for this device. FEX documentation and Fedora's FEX notes specify a 4 KiB host page-size requirement for general support; confirm the actual kernel with `getconf PAGE_SIZE` on the Orange Pi. Verify the x86-64 rootfs, AVX2 instructions, Proton launch, Vulkan forwarding and device selection separately before attempting a full game.

Relevant upstream references: [FEX repository](https://github.com/FEX-Emu/FEX), [FEX Proton guide](https://wiki.fex-emu.com/index.php/Proton), [FEX overview](https://fex-emu.com/), [Fedora FEX notes](https://fedoraproject.org/wiki/Changes/FEX).

### 3. GFX906 / RADV feature adaptation evidence

Mesa documents RADV as a Vulkan driver for GCN/RDNA hardware, with GFX8 and newer supported by Vulkan 1.4. That establishes a plausible Vulkan userspace driver family for Vega 20, but actual extensions/features must be queried on the MI50.

A separate ProjectLeonida hardware report for a **Radeon Pro Vega II, Vega 20 / GFX906**, on Mesa RADV 26.0.8 and Vulkan 1.4.335 recorded:

- default/min/max subgroup size 64/64/64 (native wave64);
- no `VK_EXT_mesh_shader` and no `VK_KHR_fragment_shader_barycentric`;
- geometry shaders available;
- 6 mesh-shader fixtures skipped and 4 native-barycentric fixtures skipped in its GPU suite; its geometry fallback passed those four barycentric fixtures.

This is a sibling GFX906 product (PCI ID `1002:66a3`), not the user's MI50 (`1002:66a1`). Treat it as strong architecture-level evidence, not an exact MI50 device qualification. A separate ProjectLeonida report also documents a synthetic Windows x64 D3D12 compute test passing under Wine 11.0 + vkd3d-proton 3.1 + Mesa RADV VEGA20. That is valuable validation precedent for the D3D12-to-Vulkan path, not GTA VI compatibility.

Consequences for SixEra:

- Make wave64 a first-class target. Do not require wave32; keep wave32 shader semantics as translation/emulation tests where appropriate.
- Provide a non-mesh path. Convert suitable mesh tasks/shaders to compute plus vertex/geometry or another tested classic-pipeline fallback. Keep output and ordering deterministic; do not simply disable mesh-dependent rendering.
- Provide a barycentric fallback (e.g. geometry or derivative-based interpolation where semantically correct) and test perspective-correct interpolation. Native barycentric-only shader code must not be assumed available.
- Treat hardware ray tracing as unavailable until the MI50/RADV extension probe proves otherwise. Preserve a software BVH/compute route for applicable effects rather than importing RDNA2/4-only RT assumptions.
- Probe descriptor indexing, subgroup capabilities, storage formats, synchronization and robustness at runtime; do not infer them from the Vulkan version alone.

Evidence: [RADV supported hardware/API](https://docs.mesa3d.org/drivers/radv.html), [GFX906 RADV hardware record](https://git.gtahub.st/github/ubiquitarianism--leonida/pulls/2238), [full report summary](https://git.gtahub.st/mirror/Leonida/src/branch/main/gpu-test-results/RadeonProVegaII-RADV.txt), [Wine/vkd3d-proton Vega20 synthetic test](https://gf.openbay.app/ProjectLeonida/mandy/pulls/2686).

### 4. JustCity — mip retention and streamed texture residency

At `JustNowaa/JustCity@448a2a8c4d30c0520d79aebd9e34be2e2d3b2740`, `crates/darner-gpu/src/larpmips.rs` documents a budgeted cache of returned mip ranges and in-place mip levels. It tracks outstanding async reads and their landed byte ranges; avoids freeing a range while a read may still write into it; retains content under a content identity; and reuses matching retained levels without disk read, decode or GPU upload when their prior bytes/copy remain valid. It also uses LRU/budget accounting and reports broken assumptions.

High-value algorithm, but not a drop-in module: the donor replaces title mip allocation functions and assumes its own virtual-memory/resource model. Port the state machine and invariants behind SixEra's own memory abstraction. Re-derive the budget for a 32 GiB MI50 with a PCIe Gen3 x4 link; do not copy the donor's 1 GiB default or RTX 4050 measurements.

### 5. Kestrel-Next / RX580 / AMD-XEN — further donors

- Kestrel-Next `crates/kn-gpu/src/cardmem.rs`: memory pool classes, target/headroom accounting, cache-drop ordering and atomic reservation tests. `crates/kn-gpu/src/allocators.rs`: move-only command-allocator leases that prevent reset while lists still use an allocator. `crates/kn-gpu/src/streamed.rs`: tear-free pager-window snapshots via a seqlock. Port the invariants, not Windows D3D12 types or tested thresholds.
- RX580 `crates/victory-formats/src/bcpack.rs`: thread-local scratch-buffer reuse; `xma.rs`: bulk packet-byte extraction and optimized bit peeks; `victory-gpu/src/allocwatch.rs`: attribution of GPU allocations to call sites. The latter is a Windows COM/vtable implementation and needs a Linux/Vulkan equivalent. Do not copy or embed the unlicensed `bcpack-tables.bin` exception from VIctory/Belobug/JustCity.
- AMD-XEN `crates/victory-gpu/src/resource.rs` and `draw.rs`: soft host-copy budgets, release of shown copies and low-mip-first selection. The current project is Windows D3D12/RDNA2+; re-derive all policy values for GFX906 and the actual PCIe topology.

## Ordered adaptation and verification work

1. **Host/CPU gate:** on the Orange Pi, record kernel page size, FEX version/rootfs identity, ARM CPU flags, and whether FEX can execute an x86-64-v3 AVX2 test binary. Verify a minimal x86-64 Wine/Proton Windows program before adding SixEra.
2. **Vulkan gate:** on native ARM64, identify the MI50 RADV device by PCI ID, query Vulkan extensions/features/subgroup size and test that FEX's Vulkan forwarding selects the MI50 rather than the Mali iGPU or software renderer.
3. **D3D12 bridge gate:** run a synthetic Windows D3D12 compute/graphics test under FEX + Wine/Proton + vkd3d-proton on the MI50. Capture validation output, exact driver/Mesa/VKD3D/FEX versions and readback comparisons. Keep proprietary game data out of CI.
4. **Runtime gate:** launch the SixEra Windows x64 binary through the same stack, first without a title, then with synthetic resource/shader fixtures. Validate shader-cache writes and runner path translation.
5. **GFX906 feature gates:** native wave64, mesh fallback, barycentric fallback, shader compiler coverage, texture formats/detiling, descriptor indexing, memory-budget/eviction, PCIe upload/download behavior and device-loss recovery.
6. **Title gate:** only on the user-owned local game files and real Orange Pi + MI50. Record Xbox build identity, Series profile, display/resolution, CPU/GPU, kernel, Mesa/RADV, FEX, Wine/Proton, VKD3D/DXVK, driver, shader-cache state and repeatable scene evidence.

System RAM is 16 GiB while the GPU has 32 GiB VRAM; this does not mean the title can use the GPU's full memory as host RAM. Series S profile, bounded caches, paging pressure and upload traffic need explicit measurement. VODKA's Linux guide starts with Series S and disables frame generation; use conservative settings until the target's memory/driver behavior is measured.

## Porting and synchronization policy

- Keep `HelaFaye/VIctory`'s private source pin unchanged until a candidate commit is reviewed against source provenance, licence, asset policy and SixEra tests.
- Use PortWatch scores to find candidates, then use actual source commits and diffs. The 2026-12-11 scoreboard is not a substitute for current repository state.
- Port useful algorithms to SixEra with file-level attribution and tests. OpenEra remains governed by its original clean-room `CONTRIBUTING.md`; none of these VIctory-derived or GTA-specific candidates is automatically eligible for OpenEra.
- No third-party game files, shaders, title-derived tables, proprietary binaries or unlicensed BCPack tables may be copied into the repository, test fixtures, CI or releases.

## Source references

- [PortWatch VI repository](https://github.com/4lwayz/portwatch-vi) — checked-in community/tracker JSON snapshot dated 2026-12-11.
- [VODKA current source](https://github.com/skuza-oss/vodka), [Linux guide](https://github.com/skuza-oss/vodka/blob/main/linux/README.md), [Linux checks](https://github.com/skuza-oss/vodka/blob/main/.github/workflows/linux.yml), [Linux support PR #204](https://github.com/skuza-oss/vodka/pull/204).
- [JustCity mip state machine](https://github.com/JustNowaa/JustCity/blob/main/crates/darner-gpu/src/larpmips.rs).
- [Kestrel-Next card memory](https://github.com/niansi12580/kestrel-next/blob/main/crates/kn-gpu/src/cardmem.rs), [allocator leases](https://github.com/niansi12580/kestrel-next/blob/main/crates/kn-gpu/src/allocators.rs), [streamed pager](https://github.com/niansi12580/kestrel-next/blob/main/crates/kn-gpu/src/streamed.rs).
- [Old Wolf/RX580](https://github.com/bymsec/victory-rx580), [AMD-XEN](https://github.com/GeoKuz/victory-amd-xen).
- [PengVIn official Radicle identity](https://radicle.network/nodes/iris.radicle.network/rad%3Az2K8fticzSEZb5PF9YDFk2GHY3V3b); [backup mirror release `ca1766ea`](https://git.gtahub.st/Panzanella/PengVIn/releases/tag/unstable-20261221-ca1766ea) is only an index/fallback, not authoritative source.

## Xbox PresentX ABI and plane-lifetime review — 2026-12-21

The current desktop shim now uses an explicitly typed PresentX entry point rather than the previous generic five-`uint64_t` function shape. The signature is `PresentX(UINT planeCount, const D3D12XBOX_PRESENT_PLANE_PARAMETERS*, const D3D12XBOX_PRESENT_PARAMETERS*)` after `this`. The plane structure uses a 0x48-byte x64 layout; the `ppResources` pointer is at 0x10, source rectangles at 0x18, color space at 0x28, and flags at 0x40.

Evidence and provenance:
- [Microsoft Xbox-GDK-Samples, DeviceResources.cpp](https://github.com/microsoft/Xbox-GDK-Samples/blob/b1e77b6ac10f95b07296025fda171ca2ddc42dbe/Samples/xCloud/CustomResolution/DeviceResources.cpp) (MIT): constructs two planes for the scene and UI render targets and calls `PresentX(2, planeParameters, params)`.
- [Ebiten Microsoft GDK bindings](https://github.com/hajimehoshi/ebiten/blob/7ddf20ab2c55e74254d06e33e135eae55608b5ac/internal/graphicsdriver/directx/d3d12_windows.go) (Apache-2.0): independently defines the PresentX and plane parameter layouts, including the full 0x48-byte record.
- [Wine Scarlett PresentX parity test](https://github.com/19h/wine-scarlett/blob/24e28a7219f697c3c0c3666c2ac8c238995e4521/tools/xs-replay/xs-present-parity.c) (LGPL-2.1): uses queue slot 32 with the three-argument PresentX signature and validates one- and two-plane calls.

The shim currently unwraps the first plane's single resource and presents it through the desktop swap chain. When the title provides additional planes, it logs that they are not yet composited; it does not silently treat the UI plane as part of the scene. Zero-plane blank presentation, source/destination rectangles, scaling filters, color-space conversion and UI alpha composition remain unimplemented.

The asynchronous desktop copy previously relied on the queue's `Shown` member to keep the source alive. A subsequent queue Execute could replace that COM reference before the copy fence completed. The new `Presentation::SourceRetirement` owner retains the plane-0 resource against the presentation's own same-queue fence. The owner is reserved before native Execute, committed only after a successful fence signal, and quarantined after a failed signal or device-removal sentinel. Queue teardown retains the Presentation object itself if any source capture remains in flight or quarantined.

Host tests cover source capture lifetime before/after the fence and the failed-signal quarantine case. The work still needs a Windows D3D12 runtime test, and the new plane ABI/resource handling is not yet title-qualified.


## PengVIn Radicle inspiration review — 2026-12-21

### Identity, provenance and compatibility

- Canonical Radicle identity: [PengVIn, rad:z2K8fticzSEZb5PF9YDFk2GHY3V3b](https://radicle.network/nodes/iris.radicle.network/rad%3Az2K8fticzSEZb5PF9YDFk2GHY3V3b).
- The node page exposed commit `bd66bedcb0c35edd55cee7e90a3a0a9e207dce47` and a Rust workspace with `Cargo.toml`, `LICENSE`, and `THIRD-PARTY.md`. The workspace manifest declares `GPL-3.0-or-later`.
- The README's stated target is Linux with an AVX2-capable CPU and AMD RDNA 2/3/4 (mostly optimized for RDNA4); it says Windows is unsupported and NVIDIA support is future work. This is not the RK3588 + MI50 target: RK3588 is ARM64 without native AVX2, and MI50 is gfx906/Vega 20, pre-RDNA. PengVIn's GPU backend cannot be assumed to work on this hardware.
- The requested direct clone URL was attempted from the engineering environment, but DNS resolution for `iris.radicle.network` failed. No local `PengVIn` checkout was created. Source review used the official Radicle project page and its raw source view; this is not a local build or independent source-object verification.
- No PengVIn source, binaries, game data, shaders, font or image assets were copied into SixEra or OpenEra.

### Architecture and ideas worth adapting independently

1. **Separate platform and GPU layers.** The workspace splits core/PE/loader/HLE/game logic, Linux/Win32 platform services, a D3D12X-facing GPU layer, Vulkan host backend, shader/formats crates, and GUI/apps. SixEra should preserve explicit API/driver boundaries and keep target-specific behavior behind backend seams; do not reproduce the Rust crate layout or import its implementation.
2. **Opt-in boundary profiling.** `pengvin-probe` is feature-gated and describes import, D3D12X, Vulkan and library boundaries, with span/mark/gauge/tally/wait categories. `pengvin-profile` owns a run-recording format and reader. For SixEra, the useful concept is optional low-overhead counters and tracepoints at title→shim, queue/fence, shader, Vulkan and presentation boundaries, with a stable run report; build on the existing `PerformanceStats` / `RunReport` rather than porting profiler code.
3. **Fail closed when observation coverage is incomplete.** PengVIn's slot-map code only enables slot-based reclamation when both resource frees and all table-writer sources are observed; missing either disables that reclamation rule. This is directly relevant as a review invariant for SixEra's descriptor leases: never reclaim a descriptor/resource solely from partial telemetry. Our tracker should continue requiring complete writer/free coverage, generation validation and same-queue fence retirement, with uncertain state quarantined.
4. **Explicit texture residency and cache accounting.** Its streamed-texture layer separates device-local card allocations from host-spilled retained content, consults Vulkan heap budgets/headroom, exposes footprint/trim operations and stages work through a dedicated worker. The design idea is useful for a future SixEra texture/mip cache, but every budget, eviction threshold and concurrency rule must be independently measured on GFX906 with the 16 GiB host / 32 GiB MI50 and PCIe Gen3 x4 constraints. Do not copy RDNA4 budgets or timing assumptions.
5. **Report actual state, not requested state.** PengVIn's frame-generation status distinguishes an active/served effect from a requested or refused feature. Apply this reporting discipline to SixEra's optional GPU paths: report runtime-confirmed enablement separately from configuration intent.

### Licensing and reuse boundary

PengVIn is GPL-3.0-or-later at workspace level and has a mixed third-party inventory. `THIRD-PARTY.md` identifies, among other sources, MIT, CC BY 4.0 and GPL-derived components, plus attribution requirements for some upstream material. It also explicitly notes unclear licensing for Pricedown-derived glyph images. A repository-level GPL declaration does not clear every embedded dataset or asset for independent reuse. Treat all of PengVIn as reference material only for this review; no source or asset copying is authorized by this engineering assessment. Any future reuse requires file-level provenance, dependency/license review and explicit project-boundary review. OpenEra remains governed by its original `CONTRIBUTING.md`; this review does not make any VIctory- or title-specific work eligible for OpenEra.

### Follow-up priority

- First: keep the present descriptor-lease and per-queue retirement path fail-closed, then add explicit memory accounting for retained descriptor snapshots.
- Next: design a SixEra-owned opt-in boundary profiler that records queue/fence waits, descriptor generations, resource lifetime and texture residency without making instrumentation a release-build default.
- Later: build a target-specific streamed texture/mip residency manager only after Vulkan/Mesa/RADV GFX906 capability and memory-pressure measurements exist.
