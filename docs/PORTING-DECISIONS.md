# Porting decisions and provenance

Date: 2026-12-19

## Sources
| Source | Pinned revision | License / role |
|---|---|---|
| HelaFaye/OpenEra | 4512c123b1c4330e91daa361ebd2cc5c04b63573 | GPL-3.0; C++20 parent runtime |
| HelaFaye/Belobug-HUD-Audit-Handoff | 8f27949d74de1da2caf8aa597fdcd328b85ea906 | GPL-3.0-or-later Rust VIctory fork and audit reference |
| Marvisak/VIctory and listed forks | Pin exact commit per feature | Upstream lineage; inspect commit/path/license per port |

## Classification
| Reference feature | SixEra treatment | Required evidence / target |
|---|---|---|
| Frame timeline, per-pass timing, diagnostic HUD | Adapt | Extend OpenEra performance stats/run reports; measure overlay overhead. |
| Capture/replay and divergence | Adapt in stages | Synthetic command/resource captures first; real captures stay outside Git. |
| Thin command-list recording / parallel translation | Adapt | Map to C++ task queue and D3D12 lifecycle; test ordering. |
| Async submit preparation / joined parallel phases | Adapt | Prove dependencies, fences, lifetime and bounded worker use. |
| Descriptor mirroring / per-submit heap sync | Adapt | Reuse OpenEra abstractions; test aliasing, lifetime and stale slots. |
| Fine-grained memory guards / shader-write landing | Adapt | Use unified/physical memory; verify aliases, remaps and completed fences. |
| GPU copies/fills, copy-queue uploads, texture readback | Adapt | Test D3D12 states, mips, slices, row pitch, generations and ordering. |
| Demand mip allocation / residency budgeting | Adapt | Test budget pressure, lifetime and device removal. |
| Shader warm-up, pipeline workers, versioned cache | Adapt | Use OpenEra DXC/cache; key by source hash, translator version, compiler and flags. |
| RX 7900 XTX tuning values / published timings | Do not import | Hypotheses only; benchmark SixEra on its actual workload/hardware. |
| GTA keyboard/mouse mappings | Re-establish | Do not assume GTA V/VI inputs are identical; observe/test independently. |
| Title-derived BVH node/header formats, descriptor bits, builder structures, offsets and traversal conventions | Exclude | Do not copy title-derived or undocumented reverse-engineering observations. |
| Generic ray/AABB and ray/triangle math | Eligible for independent implementation | Published algorithm/public driver/ISA source plus synthetic tests; not a console instruction mapping by itself. |
| Ambient lighting stand-in | Defer | Depends on title-specific probe semantics; could obscure missing native ray tracing. |
| FidelityFX/FSR bridge | Adapt later | Do not store AMD SDK binaries; preserve redistribution terms and adapter capability checks. |
| Rust workspace/lock/ownership details | Re-express | Port semantics into C++, not the Rust workspace wholesale. |

## Explicit exclusions
No title executables or sections, DLLs, models, textures, audio/video/text, shader dumps, screenshots, game captures, memory dumps, converted assets, proprietary binaries, firmware, SDK material, keys or certificates. No undocumented IDs, interfaces, vtables, calling conventions, structures, runtime maps or hook offsets copied from VIctory/Belobug. SixEra does not inherit the BCPack binary-table exception.

## Port attribution
For every future port, record immutable source repo/commit/path, original author and notices, license, destination files, copied versus independently reimplemented behavior, material deviations, tests, CI and benchmark evidence.
