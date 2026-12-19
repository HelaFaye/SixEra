# VIctory → SixEra feature parity matrix

Pinned VIctory reference: HelaFaye/Belobug-HUD-Audit-Handoff at 8f27949d74de1da2caf8aa597fdcd328b85ea906 (GPL-3.0-or-later).
OpenEra source baseline: 4512c123b1c4330e91daa361ebd2cc5c04b63573 (C++20, Windows x64, D3D12).
Inventory audit: 2026-12-19. The pinned source tree has 272 tracked files and 333 tree entries.

This matrix is the work tracker for full VIctory feature parity. A source pin or a plan is not an implementation. Each row must end in tested native C++ parity, a retained superior OpenEra implementation, or a concrete blocker/deprecation decision.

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
| victory-gpu | D3D12 backend, command lists, descriptors, memory coherence, texture transfers, ray tracing, replay and timing | src/Graphics/*, src/Kernel/TaskQueue.*, src/App/PerformanceStats.* | In progress. PR #2/#3 descriptor data structures are staged. Draft PR #4 adds a host-testable bounded worker/coordinator primitive (exact-head CI pending); per-list command recording/replay, D3D12 queue/fence adapter, fence-safe retirement, descriptor heap mirror and runtime wiring remain unimplemented. |
| victory-shader | Native shader decode, SSA/IR, control-flow structure, resource tracing, DXIL emission, wave semantics and BVH/intersection | src/Graphics/NativeProgram.*, Rdna2Translator.*, ShaderTranslator.*, ShaderCompiler.* | Retain / enhance. Compare semantic coverage and add missing emit/resource/wave behaviour with synthetic tests. |
| victory-formats | Texture tiling, BC formats/BCPack, XMA/Opus and zlib | src/Graphics/TextureLayout.*, TextureComputer.*, kernel audio/format modules | Not started for full parity. Built-in BCPack table is blocked by its source licence notice. |
| victory-pipeline | Content-addressed conversion cache, cache versioning and validation | src/Graphics/ShaderCache.*, native pipeline/bake commands | Retain / enhance. Port cache keys, versioning, deterministic invalidation and warm-up. |
| victory-game | GTA build identity, SGD5/title formats and per-build hooks/profile | New src/Game/* or src/Title/* plus profile settings | Not started. Port source-authorized GTA VI logic with exact provenance, profile gating and no game data in Git. |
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
| descriptor.rs, descriptor/host.rs, shadow.rs, book.rs, port_descriptors.rs, port_journal.rs | Descriptor shadow/mirror, generation keys, dirty bitmap and journal | New descriptor heap/mirror components plus ConsoleDevice.cpp | In progress: PR #2 dirty bitmap and PR #3 generation-key record table; not yet wired into heap writes/copies/draw. |
| list.rs, list/thin.rs, queue.rs, queue/behind.rs, host/send.rs, host/card_steps.rs, host/rec.rs, host/place.rs, host/spans.rs, host/upq.rs, cores.rs | Thin list recording, async submission, joined work and worker partitioning | New D3D12 submission scheduler and per-list recorder | In progress: draft PR #4 adds the isolated bounded worker/coordinator primitive. Initial CI found two compiler defects corrected in `e5d39a6`; that commit has no exact-head CI result yet and clang-format remains failing. Per-list command recording/replay, D3D12 queue/fence adapter, cross-queue dependency wiring and fence-safe retirement remain unimplemented. |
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
| bvh.rs, emit/intersect.rs | BVH/intersection and ray tracing | Optional native ray tracing path | Not started; licensed implementation may be ported with provenance; never import game assets |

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
| [SixEra #1](https://github.com/HelaFaye/SixEra/pull/1) | integration/victory-full-port-20261219 / `1a6170b34add5c65ccaa0e028c467a1f6682b8e7` | OpenEra source import, policy, source pin, full parity plan and delegated handoffs | Exact-head CI [#50536613267](https://github.com/HelaFaye/SixEra/actions/runs/50536613267) passed all four jobs. No full VIctory runtime port in this PR. |
| [SixEra #2](https://github.com/HelaFaye/SixEra/pull/2) | feat/descriptor-dirty-set-20261219 / 554a9948f2740594c6e01b689a8be1b2d314e88f | Atomic descriptor dirty-slot set | Run 50532841793 passed all four CI jobs. |
| [SixEra #4](https://github.com/HelaFaye/SixEra/pull/4) | `feat/async-command-submit-20261219` / `b6503893d8a970abf6758eef35775af42ab96963` | Bounded worker-preparation and FIFO submit primitive with tests | Draft; exact-head checks absent. Last available run `#50545144978` on older `da88a76` failed builds and clang-format; compatibility docs passed. PR is dirty against integration (32 ahead/4 behind). Not a D3D12 queue adapter or completed runtime integration. |
| [SixEra #3](https://github.com/HelaFaye/SixEra/pull/3) | feat/descriptor-record-table-20261219 / 3495633fc40acd235141db044571499626d8696d | Generation-keyed descriptor records and striped locks | Base for draft PR #5; descriptor implementation remains separate. |

## Blockers and acceptance gates

1. Source repo is private; developers and CI need authorized read access to the pinned submodule.
2. Belobug says crates/victory-formats/src/bcpack-tables.bin is not covered by its repository licence. No SixEra package/binary may embed it absent separate permission or a lawful replacement; decoder must fail clearly while unresolved.
3. FSR DLL redistribution requires separate licence verification.
4. No row becomes GTA VI verified without a user-owned title run, build identity, machine/driver/settings, scene/replay identity, correctness checks and reproducible evidence.
5. OpenEra backports must independently comply with OpenEra's original CONTRIBUTING.md; no blanket backport of title-specific mappings or undocumented layouts.

The port is incomplete until every VIctory source module, API, command, title-specific switch and test family has a native disposition and supporting evidence.

## Descriptor and scheduler validation refresh — 2026-12-19

| PR | Exact branch/head | Current scope | Verified status |
|---|---|---|---|
| [SixEra #4](https://github.com/HelaFaye/SixEra/pull/4) | `feat/async-command-submit-20261219` / `b6503893d8a970abf6758eef35775af42ab96963` | Bounded worker-preparation and FIFO ordered submit primitive | Draft; exact-head CI absent; integration branch diverged 32 ahead / 4 behind and GitHub reports dirty merge state. No D3D12 runtime/fence integration. |
| [SixEra #5](https://github.com/HelaFaye/SixEra/pull/5) | `feat/descriptor-mirror-runtime-20261219` / `0af01708e4f287670c9f9c8b13f03a358cd6b84d` | Tracked heap lifetime, selected native descriptor writes, simple and segmented CPU descriptor copies, explicit-slot lease primitive | Draft. Exact-head run [#50548150278](https://github.com/HelaFaye/SixEra/actions/runs/50548150278) failed MSVC, Clang-CL and clang-format; compatibility docs passed; clang-tidy/tests skipped. No command-list `Acquire` or queue/fence retirement. |

PR #5 now covers general `DeviceCopyDescriptors` segmentation and adds multi-heap batch-copy tests, but the current branch still lacks CBV interception and command-list/root-table lease acquisition. See the Engineer 2 handoff for exact compiler/format diagnostics and the cross-engineer queue/fence contract.
