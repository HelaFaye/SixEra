# SixEra porting decisions and provenance

Last updated: 2026-12-19

## Source roles

| Source | Exact revision | Role in SixEra | Boundary |
|---|---|---|---|
| HelaFaye/OpenEra | `4512c123b1c4330e91daa361ebd2cc5c04b63573` | Native C++20 base and primary product architecture | OpenEra's original CONTRIBUTING applies to OpenEra only and remains unchanged. |
| HelaFaye/Belobug-HUD-Audit-Handoff | `8f27949d74de1da2caf8aa597fdcd328b85ea906` | Full VIctory feature reference, pinned as submodule `vendor/VIctory` | Private repository; access required. Workspace declares GPL-3.0-or-later. Preserve all source notices. |
| Marvisak/VIctory, fxceless, DexNom and other credited contributors | Exact source commits are recorded in the pinned repository history and per-feature records | Upstream code provenance | Preserve upstream credits, commit attribution and licence for each file/port. |

## Core decision

SixEra is not a conservative general-purpose subset and is not a second engine launcher. Its target is the VIctory feature set implemented on OpenEra's C++ foundation. All general platform features and GTA VI-specific optimizations are in scope for parity. VIctory is kept as an immutable source reference while the native C++ modules are ported and tested.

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
| Ray tracing/BVH/indirect lighting and visual workarounds | Port licensed source implementation with attribution, optional switch and known limitations; do not claim correctness until actual-title tests. |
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

A change implemented in SixEra is SixEra-only by default. Do not backport it to `HelaFaye/OpenEra` unless a separate, per-change review demonstrates compliance with the unchanged original OpenEra `CONTRIBUTING.md`. A compatible source licence is necessary but not sufficient. Every structure, constant and API behaviour must be grounded in public documentation or runtime observations from titles the contributor owns; do not copy undocumented console layouts or other reverse-engineered mappings from VIctory/Belobug or any other reverse-engineering project. Preserve required attribution and pass every applicable OpenEra compiler, test, clang-tidy and documentation gate before proposing a backport. If any condition is unknown or unsupported, keep the change in SixEra and record the reason.

## Port record template

For every subsystem port, record:
- source repo + immutable commit + paths;
- file-level original author/notices/licence;
- destination C++ files and architecture adaptation;
- differences in threading, ownership, synchronization, errors and persistence;
- tests added and exact CI run;
- actual-title/driver/hardware benchmark evidence or explicit "not run".
