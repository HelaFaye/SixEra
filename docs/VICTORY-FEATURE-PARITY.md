# VIctory → SixEra feature parity matrix

> **Source-policy gate:** This matrix is a capability inventory, not permission to copy all reference implementations or observations. SixEra does not copy undocumented reverse-engineered GUIDs, interface/vtable layouts, calling conventions, game-specific memory structures, shader identifiers, title identities/mappings, signatures, hook offsets, or title-derived BVH layouts/builder/traversal metadata from VIctory/Belobug or another RE project. Implement generic algorithms and public API/ISA behavior independently; establish undocumented title behavior only from public sources or controlled observation of a title the user owns. See `AGENTS.md`, `docs/PORTING-DECISIONS.md`, and `docs/ASSET-POLICY.md`.

Pinned VIctory reference: HelaFaye/Belobug-HUD-Audit-Handoff at 7048b758c18635fecec685ab2fcfcc0c5d68fd41 (GPL-3.0-or-later).
OpenEra source baseline: 4512c123b1c4330e91daa361ebd2cc5c04b63573 (C++20, Windows x64, D3D12).
Inventory audit: 2026-12-19. The pinned source tree has 272 tracked files and 333 tree entries.

This matrix is the work tracker for full VIctory feature parity. A source pin or a plan is not an implementation. Each row must end in tested native C++ parity, a retained superior OpenEra implementation, or a concrete blocker/deprecation decision.

For competing implementations, parity tests are only the correctness gate. Use [the comparative evaluation protocol](COMPARATIVE-EVALUATION-PROTOCOL.md) to compare admissible candidates against the same oracle/workload and select the fastest correct approach with repeatable evidence. No candidate is selected from PortWatch rank, donor defaults, or a single benchmark. Keep performance qualification and GTA VI title verification distinct from host CI status.

## Status vocabulary

- Not started: source behaviour inventoried; no native implementation yet.
- In progress: native implementation or review PR exists, but it is not fully tested/accepted.
- Ported / CI: native C++ implementation has regression coverage and relevant CI passes.
- GTA VI verified: exercised on a user-owned GTA VI build with reproducible evidence.
- Blocked: a concrete technical or licensing blocker is recorded.
- Retain / enhance: OpenEra already owns the feature; compare semantics and implement missing VIctory behaviour without duplicating the subsystem.

## Repository-wide source and build

| VIctory source | Responsibility | Native SixEra destination | Disposition |
|---|---|---|---|
| Cargo.toml, Cargo.lock, rust-toolchain.toml, .cargo/config.toml | Rust 2024 workspace, dependency and toolchain pins | Root native CMake tree; files remain in pinned source submodule | Reference only. SixEra must not ship two independent runtime products. |
| LICENSE, file headers, credits, commit history | GPL-3.0-or-later source provenance | Per-file native attribution and vendor/VIctory source pin | Preserve every original notice and credit for each port. |
| AGENTS.md, .githooks/pre-commit, xtask, .github/workflows/ci.yml | Policy and automation | SixEra root AGENTS, tools, root CI | Adapt into SixEra root conventions. Do not execute the nested upstream workflow from the consumer. |
| victory.example.toml, scripts/play.ps1 | Runtime config and PowerShell launch | src/App/Settings.* and launcher | Port config semantics and launcher options, not Rust binary invocation. |
| tests/fixtures/hle-probe | Synthetic stand-in title | tests/Fixtures and CMake | Recreate synthetic PE/HLE probes in native tests. |

## Crate-level parity

| VIctory crate / application | Source areas | Native OpenEra/SixEra destination | Status |
|---|---|---|---|
| victory-core | config.rs, logging.rs, policy.rs, lib.rs | src/Core/Config.*, Logger.*, app settings and a native asset/output-path guard | Retain / enhance. Add policy guard and verify config precedence/logging semantics. |
| victory-pe | PE32+ parser and import-library/census analysis | src/Loader/PeReader.*, src/Core/ByteReader.* | Retain / enhance. Compare malformed-image, import/export, bounds and error behaviour. |
| victory-loader | prepare, map/bind, profile, TLS, crash/unwind, module lifecycle | src/Loader/*, src/App/TitleLauncher.* | Not started for full parity. Port missing profile selection, crash module+RVA reporting, unwind/TLS and startup behaviour. |
| victory-hle | kernel, files, storage, async, D3D12X, input, audio and runtime services | src/Kernel/*, src/Loader/HostModules.*, src/Graphics/* | Not started for full parity. Every module/export needs a parity row and synthetic tests. |
| victory-gpu | D3D12 backend, command lists, descriptors, memory coherence, texture transfers, ray tracing, replay and timing | src/Graphics/*, src/Kernel/TaskQueue.*, src/App/PerformanceStats.* | In progress. PR #2 dirty-slot and PR #3 record-table primitives are staged; heap mirror and runtime wiring are not implemented yet. |
| victory-shader | Native shader decode, SSA/IR, control-flow structure, resource tracing, DXIL emission, wave semantics and BVH/intersection | src/Graphics/NativeProgram.*, Rdna2Translator.*, ShaderTranslator.*, ShaderCompiler.* | Retain / enhance. Compare semantic coverage and add missing emit/resource/wave behaviour with synthetic tests. |
| victory-formats | Texture tiling, BC formats/BCPack, XMA/Opus and zlib | src/Graphics/TextureLayout.*, TextureComputer.*, kernel audio/format modules | Not started for full parity. Built-in BCPack table is blocked by its source licence notice. |
| victory-pipeline | Content-addressed conversion cache, cache versioning and validation | src/Graphics/ShaderCache.*, native pipeline/bake commands | Retain / enhance. Port cache keys, versioning, deterministic invalidation and warm-up. |
| victory-game | GTA build identity, SGD5/title formats and per-build hooks/profile | New src/Game/* or src/Title/* plus profile settings | Not started. Use public sources or independently observed behavior from a title the user owns; do not copy title identities, undocumented formats, hook offsets, mappings, or signatures from RE sources. |
| apps/victory | census, inspect, run, shader, translate, warm, replay, fsr_4k | src/App/Main.cpp, launcher/settings/reports and future commands | Not started for full command parity. Keep one SixEra executable. |

## HLE module inventory

Source directory: crates/victory-hle/src/modules/.

| Source module | Feature area | Native destination | Status |
|---|---|---|---|
| kernel.rs | Base kernel and Win32-style HLE | src/Kernel, ShimModule.* | Not started for full parity |
| files.rs, storage.rs | Virtual title drive, path routing and persistent local storage | FileRouting.*, TitleFileSystem.*, FileShims.*, StorageShims.* | Retain / enhance |
| dstorage.rs | DirectStorage queue, requests, decompression and completion | StorageShims.* and new storage queue | Not started |
| xmem.rs | XMem allocation and memory APIs | MemoryShims.*, PhysicalMemory.* | Retain / enhance |
| xasync.rs | Console async callbacks and work | Async.*, TaskQueue.* | Retain / enhance |
| gameinput.rs | GameInput devices and controller state | GameInputShims.* | Retain / enhance; validate title input behaviour |
| audio.rs, audio/capture.rs, apu.rs, dsp.rs | Audio endpoints, XMA/Opus decoding, capture/DSP | AudioShims.* and native decoder modules | Not started for full parity |
| d3d12x.rs | D3D12.X objects and command methods | ConsoleDevice.cpp, GraphicsShims.cpp | In progress; broad API parity remains |
| xg.rs | Graphics format/layout helpers | ConsoleFormats.*, TextureLayout.* | Retain / enhance |
| xgameruntime.rs, xgame.rs, xgamesave.rs, xgameui.rs | Gaming Runtime, metadata, local saves, UI services | RuntimeInterfaces.*, GameRuntimeShims.* | Retain / enhance; verify all exports |
| lifecycle.rs | Process/title lifecycle | TitleLauncher.*, ModuleManager.* | Not started |
| display.rs, media.rs, speech.rs | Display, media, speech | app/render/audio service modules | Not started |
| fidelityfx.rs | FSR provider and version/capability bridge | Native graphics settings and runtime bridge | Not started; runtime DLLs stay external absent redistribution rights |
| net.rs, rpcrt4.rs, xnetworking.rs, xuser.rs, xstore.rs, xpackage.rs, xsystem.rs | Offline network/RPC/user/store/package/system services | New native HLE modules under src/Kernel | Not started; preserve explicit offline semantics |

## GPU source inventory

Source directory: crates/victory-gpu/src/. The GPU port must preserve lifetime, fences, visibility, invalidation and fallback rules; a fast path is not complete without these.

| VIctory files / group | Behaviour | Native destination | Status |
|---|---|---|---|
| object.rs, device.rs, console.rs, dxgi.rs, queue.rs, fence.rs, root.rs, signature.rs, sampler.rs | Core objects, device, queues, fences and root signatures | ConsoleDevice.cpp, GraphicsShims.cpp and new D3D12 wrappers | Not started for full parity |
| descriptor.rs, descriptor/host.rs, shadow.rs, book.rs, port_descriptors.rs, port_journal.rs | Descriptor shadow/mirror, generations, dirty bitmap and journal | `DescriptorHeapTracker` plus native `ConsoleDevice.cpp` integration | PR #2/#3 primitives remain separately CI-verified. PR #5 current head [`d0aa3d21cfc7ff0738981e93f038d201e3383d20`](https://github.com/HelaFaye/SixEra/commit/d0aa3d21cfc7ff0738981e93f038d201e3383d20) covers native heap lifetime/capacity, mapped API writes and CPU descriptor copies, transactional generation publication, root-signature 1.0/1.1/1.2 table parsing, graphics/compute heap/table capture, GPU handle resolution, static-range generation validation, volatile-range pre-submit snapshots and move-only multi-heap lease preparation. Exact-head [workflow #50558047728](https://github.com/HelaFaye/SixEra/actions/runs/50558047728) is in progress; compatibility docs passed and code/style jobs remain pending. Resource-data `DATA_*` semantics, opaque mirror storage/versioning, direct title-memory write-watch and queue/fence lease retention/retirement remain open. |
| list.rs, list/thin.rs, queue.rs, queue/behind.rs, host/send.rs, host/card_steps.rs, host/rec.rs, host/place.rs, host/spans.rs, host/upq.rs, cores.rs | Thin list recording, async submission, joined work and worker partitioning | TaskQueue.* plus new D3D12 submission scheduler | Stage 1 bounded preparation/FIFO scheduler is implemented in draft [PR #7](https://github.com/HelaFaye/SixEra/pull/7) at `206692a93bd2a41f0c715a0085be5eb9e6813b38`; normal merge-forward synchronized it to integration tip `18526081d4600b3cce4c10b0a47a6e5fccb02d6a`. Exact-head [workflow #50568516149](https://github.com/HelaFaye/SixEra/actions/runs/50568516149) passed all four jobs. Still not wired to title list recording, native D3D12 queue/fence operations, cross-queue dependencies, descriptor lease invocation or GPU resource retirement; no full VIctory parity/runtime claim. |
| memory.rs, watch.rs, faultbook.rs, popwatch.rs, land.rs, titlewrite.rs, titlewrite/decode.rs, inplace.rs, safecopy.rs | Memory visibility, write guards, dirty ranges, shader-write landing | UnifiedMemory.*, PhysicalMemory.*, GpuAddressMap.* and new memory watch modules | Not started |
| upload.rs, texback.rs, texlate.rs, texstore.rs, tiles.rs, texture.rs, texture/ahead.rs, copystat.rs, residency.rs, resource.rs | Texture upload/readback, sparse updates, store, tiling and residency | TextureComputer.*, TextureLayout.*, UnifiedMemory.* and new transfer manager | Not started |
| draw.rs, indirect.rs, indirect/batch.rs, indirect/bench.rs, primitive.rs, compose.rs, ab.rs, picked.rs | Draw/dispatch, indirect command handling and batching | ConsoleDevice.cpp and translator/command-list wrappers | Not started |
| pipeline.rs, pipeline/host.rs, pipeline/known.rs, pipeline/known/writer.rs, pipeline/library.rs, pipeline/make.rs, shader_cache.rs | Pipeline creation/library and shader cache | ShaderCache.*, ShaderCompiler.* and native pipeline manager | Retain / enhance |
| capture.rs, replay/*, timeline.rs, timeline/hooks.rs, timeline/record.rs, timeline/report.rs, frame.rs, host/stamps.rs | Frame capture/replay, timing, pixel/variant divergence | PerformanceStats.*, RunReport.* and new synthetic replay system | Not started |
| ambient.rs, lightprobe.rs, host/indirects.rs | Ambient settling, lighting probe and indirect light work | New GTA VI profile-gated renderer/lighting modules | Not started |
| tdr.rs, host/panel.rs, host/traffic.rs, host/upcheck.rs, external.rs, switch.rs, pool.rs, host/aside.rs, host/awake.rs, host/torn.rs | Device removal, diagnostics, tuning switches and worker pool | DeviceDiagnostics.*, PerformanceOverlay.* and native settings | Not started for parity |

## Shader/compiler inventory

Source directory: crates/victory-shader/src/.

| Source files | Feature | Native target | Status |
|---|---|---|---|
| io.rs, native.rs, dxbc.rs, dxil.rs, gfx10/fields.rs, gfx10/opcodes.rs, gfx10/sp3.rs | Shader container/ISA parse and decode | NativeProgram.*, Rdna2.*, Rdna2Opcodes.inc | Retain / enhance |
| ir.rs, structure.rs, resource.rs, spill.rs | SSA/IR, control flow, register/EXEC and descriptor/resource tracing | Rdna2Translator.*, ShaderTranslator.* | Not started for VIctory parity; compare semantic coverage |
| emit/*.rs, emit/bitcode/*.rs, wave/threading/host/sampler/intersect/rect helpers | DXIL emitter, wave/EXEC semantics, resource access and optimization | Rdna2Translator.cpp, ShaderCompiler.cpp | Retain / enhance; add opcode/feature parity tests |
| bvh.rs, emit/intersect.rs | BVH/intersection and ray tracing | Optional native ray tracing path | Not started. Generic published algorithms may be independently implemented; title-derived BVH layouts, builder metadata and traversal assumptions are excluded. |

## CLI and workflow inventory

Source directory: apps/victory/src/.

| Source file | Command / capability | Native destination | Status |
|---|---|---|---|
| main.rs | Root CLI/config/dispatch | src/App/Main.cpp | Retain / enhance |
| run.rs | Run selected user-owned title/profile | TitleLauncher.* | Retain / enhance |
| census.rs | PE/import census without running | PeReader.* and future SixEra census command | Not started |
| inspect.rs | Image/title inspection | PeReader and reports | Not started |
| shader.rs, shader/scan.rs | Scan, translate and cache shaders | ShaderTranslator.*, ShaderCache.* and CLI | Not started |
| translate.rs, translate/host_wave.rs | Offline shader translation and wave probe | Shader translator and tests | Not started |
| warm.rs | Pipeline/shader warm-up | Native pipeline warm command | Not started |
| replay.rs | Capture/replay control | Native replay tooling/runtime | Not started |
| fsr_4k.rs | FSR presets/input/output sizing | Native FidelityFX/FSR settings | Not started |

## Delegated owners and active implementation work

| Owner | Work package | SixEra destination | Dependency / acceptance |
|---|---|---|---|
| Engineer 1 | Descriptor runtime/mirror integration | New descriptor mirror/heap owner plus D3D12 descriptor lifecycle/write/copy/draw hooks | Builds on PR #2 DescriptorDirtySet and PR #3 DescriptorRecordTable. Must cover generations, slot reuse, dirty drain, descriptor mirror/journal, fence-safe lifetime and concurrent draws. |
| Engineer 2 | Thin command recording, bounded parallel preparation and asynchronous submission | Native command-list/queue scheduler integrated with existing TaskQueue/Async/D3D12 queue wrappers | Independent branch from integration head. Must preserve title submission order, queue/fence semantics, error propagation and shutdown; invokes Engineer 1's pre-submit descriptor hook. |
| Engineer 2 | Pinned-source baseline and Belobug PR #9 CI triage | Belobug source handoff/progress and SixEra provenance notes | Diagnose repeated Default tests, Diagnostics tests, Clippy and check failures at exact revisions; do not change SixEra's submodule pin until source revision is reviewed and tested. |

These work packages are separate from OpenEra. The OpenEra main policy and source tree are not part of the SixEra implementation task.

## Current PR implementation entries

| PR | Current branch/head | Scope | Verified status |
|---|---|---|---|
| [SixEra #1](https://github.com/HelaFaye/SixEra/pull/1) | integration/victory-full-port-20261219 / current head is documentation-only beyond tested content `f4387dd...` | OpenEra source import, policy, source pin, full parity plan and delegated handoffs | Tested content head passed all four jobs [#50535541057](https://github.com/HelaFaye/SixEra/actions/runs/50535541057). Newer handoff updates are docs-only; latest observed docs-tip validation [#50536443247](https://github.com/HelaFaye/SixEra/actions/runs/50536443247) was in progress. No full VIctory runtime port in this PR. |
| [SixEra #2](https://github.com/HelaFaye/SixEra/pull/2) | feat/descriptor-dirty-set-20261219 / 554a9948f2740594c6e01b689a8be1b2d314e88f | Atomic descriptor dirty-slot set | Run 50532841793 passed all four CI jobs. |
| [SixEra #3](https://github.com/HelaFaye/SixEra/pull/3) | feat/descriptor-record-table-20261219 / 3495633fc40acd235141db044571499626d8696d | Generation-keyed descriptor records and striped locks | Run 50533414407 queued at this inventory update. Earlier runs on older heads are superseded; latest code needs exact-head CI. |

## Blockers and acceptance gates

1. Source repo is private; developers and CI need authorized read access to the pinned submodule.
2. Belobug says crates/victory-formats/src/bcpack-tables.bin is not covered by its repository licence. No SixEra package/binary may embed it absent separate permission or a lawful replacement; decoder must fail clearly while unresolved.
3. FSR DLL redistribution requires separate licence verification.
4. No row becomes GTA VI verified without a user-owned title run, build identity, machine/driver/settings, scene/replay identity, correctness checks and reproducible evidence.
5. **Only backport changes that independently comply with OpenEra's original `CONTRIBUTING.md`.** Each candidate requires a separate source-admissibility, clean-room, provenance/attribution, regression-test and OpenEra-CI review. GPL compatibility or a passing SixEra workflow does not waive this requirement; keep unproven work SixEra-only or omit it.

The port is incomplete until every VIctory source module, API, command, title-specific switch and test family has a native disposition and supporting evidence.

## Descriptor write-watch evidence — 2026-12-20

Draft SixEra PR #5 is at [`32bf77c5fd64b5e2f551f525527d33463c9f06dd`](https://github.com/HelaFaye/SixEra/commit/32bf77c5fd64b5e2f551f525527d33463c9f06dd), stacked on the PR #3 descriptor record-table head. The native descriptor path now includes mapped API writes/copies, root-signature/table capture, static/volatile descriptor-generation validation, move-only multi-heap leases and write-watch observation for direct writes into translated title descriptor allocations. The write-watch probe is per allocation; pre-submit lease preparation polls/resets each referenced heap; XMem get/reset write-watch shims also notify the tracker. Dirty pages conservatively invalidate all intersecting slots; a dirty write reported against an active lease poisons that heap. Unwatchable translated allocations fail closed.

The observer does not inspect, decode or populate native desktop descriptor bytes. OS page granularity may invalidate neighboring descriptor slots, and write-watch does not prevent CPU writes racing after a poll. Root-signature `DATA_*` resource-data semantics remain unenforced. The lease is not connected to the common queue execute/signal path, so queue/fence attachment, retirement and quarantine remain Engineer 2 work. This is not complete descriptor parity and is not GTA VI runtime qualification.

Exact-head [workflow #50563798306](https://github.com/HelaFaye/SixEra/actions/runs/50563798306) is queued; no green result is claimed until all required jobs pass. No OpenEra backport is implied.


## Orange Pi 5 Plus / MI50 platform parity — 2026-12-21

Target: RK3588 ARM64 Linux, 16 GiB system RAM, AMD Instinct MI50 32 GiB (Vega 20 / GFX906) over OCuLink. This is a new cross-platform execution workstream, not a claim that the current Windows x64 runtime already runs there.

| Required capability | Candidate implementation path | Current disposition / acceptance |
|---|---|---|
| Run current Windows x64 SixEra/Victory process on ARM64 | FEX x86-64 rootfs and AVX2 translation, Wine/Proton, FEX host-library/Vulkan forwarding | Not started. Verify 4 KiB kernel page size, rootfs identity, x86-64-v3 instruction coverage, Wine/Proton startup and Vulkan forwarding on RK3588. |
| D3D12 host API on Linux | vkd3d-proton + DXVK/DXGI + native ARM64 Vulkan loader/ICD | Not started. Use synthetic Windows D3D12 compute/graphics fixtures and readback under FEX + Wine/Proton. Never infer game compatibility from a Vulkan version string. |
| MI50 graphics driver | Mesa RADV for GFX906/Vega 20 | Not qualified on the exact MI50. Verify device PCI ID, Vulkan extension/feature chain, memory budget, subgroup size, format support and synchronization. ROCm/HSA compute support is a separate layer, not the D3D12-to-Vulkan graphics path. |
| Wave/subgroup semantics | Native wave64 on GFX906; retain explicit wave32 translation/emulation tests as needed | In progress as shader-port design. The checked Vega 20/GFX906 RADV report is fixed 64/64/64 and has no native wave32. Validate on the exact MI50. |
| Mesh/task shader features | Emulate suitable mesh/task work through compute and a classic vertex/geometry path | Required fallback; the checked Vega 20/GFX906 report lacks `VK_EXT_mesh_shader`. Do not disable affected geometry or rely on RDNA mesh support. |
| Fragment barycentrics | Native use only if device exposes the extension; otherwise geometry/derivative fallback where semantically correct | Required fallback; sibling GFX906 report lacks `VK_KHR_fragment_shader_barycentric`; geometry fallback passed four synthetic fixtures there. Add SixEra-specific correctness tests. |
| Ray tracing | Runtime capability detection and software/compute fallback | Not qualified. Do not assume hardware RT on MI50/GFX906 or import RDNA2/4-only ray-tracing defaults. |
| Texture residency and streamed memory | Budgeted mip retention, low-mip-first scheduling, LRU caches, async-read tracking, host-copy accounting | Adapt JustCity/Kestrel/AMD-XEN algorithms behind SixEra's memory abstraction. Derive budget from 16 GiB host RAM, 32 GiB VRAM and actual PCIe throughput; donor defaults are not accepted. |
| Linux launch/configuration and diagnostics | Adapt VODKA Linux/Proton runner scripts and preflight concepts | Not started. Keep one SixEra runtime; no duplicate Tauri/Windows engine. Host runner, prefix, paths, environment and hardware logs must be reproducible. |

Donor source commits and platform evidence are catalogued in [PORTWATCH-UPSTREAM-REVIEW-2026-12-21.md](PORTWATCH-UPSTREAM-REVIEW-2026-12-21.md). The evidence includes a Windows x64 synthetic D3D12 compute test under Wine + vkd3d-proton + RADV VEGA20, but this is not an Orange Pi run and not GTA VI validation.

Acceptance sequence: (1) FEX + AVX2 x86-64 smoke on RK3588; (2) FEX Vulkan forwarding to the MI50 RADV ICD; (3) D3D12 synthetic compute and graphics readback through Wine/Proton/vkd3d-proton; (4) SixEra runtime startup and synthetic workload; (5) wave64, mesh, barycentric, descriptor, texture-residency and device-loss gates; (6) user-owned GTA VI run on the exact hardware. Keep all title files, game-derived shaders, captures and logs outside Git and CI.