# SixEra porting plan

Date: 2026-12-19

## Goal
Build a GTA VI-focused optimization fork on OpenEra's Xbox GameCore compatibility runtime. Port eligible renderer/runtime engineering from Belobug/VIctory into the existing C++20 architecture, with clean-room provenance and reproducible correctness/performance evidence. The first milestone is an instrumented and testable runtime—not a promised frame-rate target or a claim GTA VI already runs.

## Fixed source baselines
- OpenEra: HelaFaye/OpenEra main, 4512c123b1c4330e91daa361ebd2cc5c04b63573 (2026-12-04), GPL-3.0, C++20 / Windows x64 / D3D12.
- Belobug reference: HelaFaye/Belobug-HUD-Audit-Handoff main, 8f27949d74de1da2caf8aa597fdcd328b85ea906 (2026-12-02), GPL-3.0-or-later, Rust workspace derived from VIctory.
- Belobug's RX 7900 XTX timings are reference observations from its own PC, not SixEra results.
- OpenEra PRs #1–#24 were open drafts at inspection and are not silently included; re-evaluate after review and exact-head CI.

## Workstreams
### 0. Fork foundation
Preserve OpenEra Git ancestry and license; document source provenance, asset rules, scope; reuse CMake and CI. Exit: import PR reviewed, CI green, no game-derived content tracked.

### 1. Instrumentation and replay
Extend OpenEra performance stats and run reports with per-frame/per-stage CPU/GPU times, queue waits, list preparation, shader/pipeline compile/cache misses, descriptor work, transfer bytes, memory budget/residency and device-loss markers. Add synthetic-only capture/replay and divergence tests first. Keep overlays opt-in and measure overhead.

### 2. Parallel submission and pipeline work
Map Belobug's thin list recording, worker translation, async submit preparation and joined preparation phases onto OpenEra's task queue and D3D12 list/queue abstractions. Preserve command order and resource-state/fence dependencies. Use bounded worker pools. Require stress tests and repeatable A/B gains.

### 3. Descriptor and memory coherence
Map descriptor mirroring, heap sync, aliased physical-page write tracking and shader-write landing onto OpenEra's user-data, GPU-address map, shader memory, unified memory and physical memory. Prove allocation lifetime, alias/remap invalidation, range ownership, concurrent writes and fence completion. Prefer dirty ranges/slots over whole-page/heap sweeps where safe.

### 4. GPU copies, texture coherence, residency
Evaluate card-side copy/fill, copy-queue uploads, delayed slot publication, GPU-written texture readback for CPU consumers and demand mip allocation. Verify D3D12 states, producer/consumer fences, mips/slices/row pitch, allocation generations, budget pressure and device removal with synthetic tests.

### 5. Shader translation and ray tracing
Reuse OpenEra's RDNA2 translator, DXC bridge and shader cache. Add focused instructions only from public AMD ISA/driver documentation and independent test programs. Add versioned shader warm-up and pipeline workers after cache correctness. Do not import Belobug's GTA VI BVH node/header layouts, descriptor bits, builder metadata or traversal assumptions derived from title data.

### 6. GTA VI integration
Only after the generic runtime is stable, introduce a separate versioned title profile and gated optimizations. Do not copy IDs, undocumented interfaces, memory structures, hook offsets or title mappings from VIctory/Belobug. Re-establish undocumented behavior from a title the user owns. Keep title-derived data and assets outside the repository.

## Priority order
1. Finish OpenEra baseline import and exact-head CI.
2. Check OpenEra PR #22/#23/#24 and sync only reviewed, CI-backed work.
3. Add synthetic per-frame/per-stage metrics and capture/replay.
4. Port one bounded scheduling/coherence feature with stress tests.
5. Port GPU-side texture/data transfer and shader warm-up.
6. Establish independently sourced ray-tracing instruction support.
7. Start controlled GTA VI build/profile integration.

## Acceptance
No optimization is accepted from one run. Require correctness tests, repeated identical workloads, median and spread, memory cost, regressions and explicit machine/driver conditions. Keep optimizations opt-in until a correctness/stability window justifies defaults.
