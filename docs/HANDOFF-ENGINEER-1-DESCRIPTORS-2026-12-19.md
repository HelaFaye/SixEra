# Engineer 1 handoff — native descriptor runtime integration

Date: 2026-12-19  
Owner: Engineer 1 — D3D12 descriptor/runtime integration  
Repository: [HelaFaye/SixEra](https://github.com/HelaFaye/SixEra)

## Mission

Turn the two already-tested descriptor primitives into a working native D3D12 descriptor tracking/mirror path. Own the descriptor lifecycle, descriptor-write detection, generation validity and draw-time synchronization. This is a runtime integration task, not another isolated data-structure port.

## Exact starting state

- SixEra integration PR [#1](https://github.com/HelaFaye/SixEra/pull/1), branch `integration/victory-full-port-20261219`, previous integration head `f4387dd8b425611125d7dd6171ca29f04f8ec7de` passed all four gates in [#50535541057](https://github.com/HelaFaye/SixEra/actions/runs/50535541057). Subsequent commits have changed handoff/status docs only; the latest observed docs-tip validation [#50536443247](https://github.com/HelaFaye/SixEra/actions/runs/50536443247) was in progress.
- Descriptor dirty-set PR [#2](https://github.com/HelaFaye/SixEra/pull/2), head `554a9948f2740594c6e01b689a8be1b2d314e88f`; [workflow #50532841793](https://github.com/HelaFaye/SixEra/actions/runs/50532841793) passed all four jobs.
- Descriptor-record PR [#3](https://github.com/HelaFaye/SixEra/pull/3), head `3495633fc40acd235141db044571499626d8696d`; [workflow #50533414407](https://github.com/HelaFaye/SixEra/actions/runs/50533414407) passed all four jobs. PR #3 is stacked on PR #2.
- Source reference: private submodule `vendor/VIctory`, pinned to `8f27949d74de1da2caf8aa597fdcd328b85ea906`. Authorized submodule access is required.

Do not amend or force-push PR #2 or #3. Develop a successor branch from the PR #3 feature head once the owner has reviewed the stack; suggested branch: `feat/descriptor-mirror-runtime-20261219`. Keep PR #2 → #3 → descriptor integration as a reviewable sequence. PRs remain drafts; do not merge them on behalf of maintainers.

## Authoritative reading

Read before coding:

- `AGENTS.md`
- `docs/SIXERA-PORTING-PLAN.md`
- `docs/SIXERA-PORTING-PROGRESS.md`
- `docs/ENGINE-INTEGRATION.md`
- `docs/VICTORY-FEATURE-PARITY.md`
- `docs/PORTING-DECISIONS.md` and `docs/ASSET-POLICY.md`
- Pinned VIctory: `crates/victory-gpu/src/descriptor.rs`, `descriptor/host.rs`, `shadow.rs`, `book.rs`, `port_descriptors.rs`, and `port_journal.rs`

Inspect current SixEra D3D12 heap, descriptor write/copy, command-list and resource-release paths before choosing integration points. Reuse or extend the existing OpenEra-derived architecture; do not create a parallel descriptor subsystem without documenting why.

## Owned implementation scope

1. Define a native descriptor mirror/heap-tracking owner that composes the existing `DescriptorDirtySet` and `DescriptorRecordTable`.
2. Connect descriptor heap creation and destruction to tracking state, with explicit heap identity and generation/lifetime handling.
3. Detect descriptor writes and descriptor copies at the actual native API boundary. Mark every affected destination slot dirty; ensure overlapping copies and range edges are correct.
4. Invalidate or advance slot generations when descriptors/heap slots are replaced, freed or reused. Stale records must never resolve to newly reused slots.
5. Consume dirty slots at the correct command-list/root-table synchronization point before the corresponding D3D12 submission. Preserve D3D12 ordering and the relationship between descriptor contents, command recording and queue execution.
6. Add the descriptor journal/mirror path and title descriptor-store interception only after the basic heap/write/copy/draw path is correct.
7. Coordinate the pre-submit hook with Engineer 2. Engineer 1 owns the descriptor synchronization contract and the descriptor-specific hook API. Engineer 2 owns the queue/submission scheduler and its invocation point. Agree on a small interface in writing before both branches touch integration code.

## Required invariants and tests

- A write dirties exactly the affected slots; repeated writes coalesce safely.
- Copy operations preserve source/destination range semantics and mark all destination slots correctly, including overlaps and boundary lengths.
- Generation changes invalidate stale records on slot reuse; empty, out-of-range and unallocated slots fail closed.
- Concurrent descriptor updates and dirty-set drains cannot lose changes or publish a partially updated record.
- Draw-time descriptor snapshots correspond to the generation and contents that the submitted command list is intended to observe.
- Descriptor/heap/resource destruction is deferred until all relevant GPU work has completed; do not free or recycle a descriptor still referenced by in-flight commands.
- Exercise lock ordering, fence ordering, device-removal/error paths and cleanup after partial failure.
- Add deterministic unit tests using a fake descriptor heap/backend where useful, plus Windows D3D12 integration tests where the workflow can exercise them. Do not make CI depend on a live game or user asset.

## Non-goals and boundaries

- Do not port VIctory's whole renderer or submission scheduler in this workstream.
- Do not change the pinned source submodule.
- Do not add GTA VI assets, shader dumps, memory dumps, proprietary binaries, SDK material, keys or certificates.
- Preserve GPL-3.0-or-later source notices and record exact source file/revision, licence, native destination and semantic adaptations.
- This SixEra work is not automatically eligible for OpenEra. Do not backport title-specific/undocumented VIctory layouts; OpenEra's original `CONTRIBUTING.md` remains authoritative.
- Do not claim a performance improvement from passing host tests. Benchmark only after runtime wiring is correct, using identical title build, scene, settings, hardware and run protocol.

## Deliverables

- One focused SixEra PR after PR #3, with the descriptor heap/mirror path, tests and source-provenance notes.
- A parity-matrix update that distinguishes data structures from runtime-integrated descriptor behavior.
- Exact-head results for MSVC + C++ Core Check/CTest, Clang-CL/CTest, clang-format/clang-tidy and compatibility documentation.
- Progress notes with exact commits, test evidence, unresolved runtime assumptions and the interface agreed with Engineer 2.

## Coordination

- Engineer 1 owns descriptor heap/mirror and descriptor-specific tests.
- Engineer 2 owns command-list recording and submission scheduling.
- Do not independently edit the same shared queue/command-list files. Agree on the hook API, then isolate implementation files and use a small adapter change where needed.
- Raise conflicts or architectural changes in the SixEra integration PR discussion; do not change OpenEra main or its contribution policy.
