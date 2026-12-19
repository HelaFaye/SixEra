# SixEra porting progress

Last updated: 2026-12-19

## Mission and architecture

SixEra is the GTA VI-focused VIctory implementation on the OpenEra C++20 / Windows x64 / D3D12 foundation. The goal is full viable VIctory feature parity, including GTA VI-specific renderer/runtime work. It is not a narrow subset of general-purpose optimizations, and it is not intended to ship two unrelated runtimes.

OpenEra remains a separate general GameCore project governed by its original CONTRIBUTING.md. SixEra-only VIctory-derived work is not automatically eligible for OpenEra.

## Source and repository state

- OpenEra base: 4512c123b1c4330e91daa361ebd2cc5c04b63573.
- History-preserving SixEra import commit: 99f2075ceb2d66d86c1924bacd3a960df9c348de; its second parent is the exact OpenEra base.
- VIctory reference: private submodule vendor/VIctory pinned to HelaFaye/Belobug-HUD-Audit-Handoff commit 8f27949d74de1da2caf8aa597fdcd328b85ea906.
- Engineers and CI need explicit read access to the private source repo. The unauthenticated Actions clone failed; the working strategy is to use the source submodule pin and provide authorized access to engineers/CI.
- The submodule is a pinned, immutable source reference during ports. The final product is one native C++ runtime, not a Rust engine launched alongside OpenEra.

## Documentation now present

- AGENTS.md — SixEra-specific operational and clean-room rules.
- docs/SIXERA-PORTING-PLAN.md — full parity workstreams and sequencing.
- docs/ENGINE-INTEGRATION.md — crate-to-native C++ architecture crosswalk.
- docs/VICTORY-FEATURE-PARITY.md — file/module/command parity tracker.
- docs/PORTING-DECISIONS.md — licence/provenance and source dispositions.
- docs/ASSET-POLICY.md — game data, source rights, BCPack and external runtime restrictions.
- docs/HANDOFF-2026-12-19.md — engineer-facing task handoff.

## Native implementation PRs

| PR | Branch / exact head | Scope | Exact-head CI |
|---|---|---|---|
| [#1](https://github.com/HelaFaye/SixEra/pull/1) | integration/victory-full-port-20261219 / a447bd2625090eac5cd31ac8501b3aa1e20f1157 | OpenEra ancestry, SixEra policy, VIctory source pin and full parity roadmap/matrix | Run 50533659428 is in progress on this updated documentation head. Earlier base-head run 50530775935 passed all four jobs. |
| [#2](https://github.com/HelaFaye/SixEra/pull/2) | feat/descriptor-dirty-set-20261219 / 554a9948f2740594c6e01b689d2a960df9c348de | Atomic descriptor dirty-slot bitmap: mark/remove, masked scans, partitions and atomic drain | Run 50532841793 passed all four jobs: MSVC + C++ Core Check build/CTest, Clang-CL build/CTest, clang-format/clang-tidy, compatibility docs. |
| [#3](https://github.com/HelaFaye/SixEra/pull/3) | feat/descriptor-record-table-20261219 / 3495633fc40acd235141db044571499626d8696d | Generation-keyed per-slot records and 16,384 striped locks | Run 50533414407 passed all four jobs: MSVC + C++ Core Check build/CTest, Clang-CL build/CTest, clang-format/clang-tidy, compatibility docs. |

PR #3 is deliberately stacked on PR #2's current head. The descriptor primitives are small, synthetic-testable native ports, but they are not yet wired into D3D12 heap writes/copies/draw-time mirroring. They establish data structures only; no performance gain has been measured.

## Cross-repository handoff PRs

- OpenEra boundary handoff: [OpenEra PR #25](https://github.com/HelaFaye/OpenEra/pull/25), branch docs/sixera-boundary-handoff-20261219, head 28255ca0e96d3265b65d918ccb9c0f27cc5437e7. CI run 50530863873 passed all four OpenEra jobs. No OpenEra source code or CONTRIBUTING policy was changed.
- Belobug source handoff: [Belobug PR #9](https://github.com/HelaFaye/Belobug-HUD-Audit-Handoff/pull/9), branch docs/sixera-source-handoff-20261219, latest head d184b11db6e709234a394e8f7e26c211549b803f. Runs 50530906986, 50533747359, and 50534044666 all failed in Default tests, Diagnostics tests, Clippy, and check. The connected GitHub log download returned BlobNotFound; exact causes remain unknown. A note is recorded in the PR conversation. Do not infer that the docs caused these failures.

## Licence and clean-room constraints

- OpenEra's original CONTRIBUTING.md remains authoritative for OpenEra changes: compatible licence and attribution do not authorize copying undocumented console interface layouts from another reverse-engineering project.
- SixEra can port compatible GPL-3.0-or-later VIctory code with source commit/path/author/licence provenance. Such code remains SixEra-only unless independently accepted under OpenEra's original policy.
- Belobug explicitly states that crates/victory-formats/src/bcpack-tables.bin (77,982 bytes) is not covered by its repository licence. SixEra must not redistribute or link it into a binary absent separate verified permission or a lawful replacement.
- No game executables, assets, shader dumps, memory dumps, screenshots, proprietary platform binaries, private SDK material, firmware, keys or certificates belong in Git/CI.
- FSR runtime binaries remain external unless their licences expressly allow redistribution.

## Verification limits

- SixEra PR #1 verifies the imported OpenEra C++ base and repository documentation only.
- SixEra PR #2/#3 verify the two new C++ primitives under host CI only.
- The private Rust submodule was not fetched/tested in Actions; CI access remains a setup requirement.
- No full VIctory runtime parity port is complete.
- No GTA VI title boot, rendering, ray tracing, input, visual correctness, frame time, memory use or performance improvement has been demonstrated by SixEra.
- No physical hardware test has been performed.

## Recommended review/merge sequence

1. Review and merge SixEra #1 after the current exact-head workflow 50533659428 completes successfully.
2. Merge SixEra #2 into the integration branch.
3. Merge SixEra #3 after #2, because #3 is based on the #2 head.
4. Keep OpenEra #25 as an independent documentation-only PR; it does not belong in SixEra.
5. Keep Belobug #9 open until the source maintainers inspect the failed source CI runs; it is a separate private-source documentation handoff.

## Next engineering milestones

1. Wire dirty-slot tracking and generation records into descriptor heap lifecycle, write/copy interception, draw-time table synchronization and descriptor/resource destruction. Add ordering, reuse, generation, concurrency and host-handle lifetime tests.
2. Port full descriptor journal/mirror and title descriptor-store interception.
3. Port thin command-list recording, bounded worker translation, async submit and joined preparation with explicit D3D12 fence/order tests.
4. Port physical/unified memory write guards, alias tracking, shader-write relay/landing, AVX2 compare and card-side steps.
5. Port texture upload/readback, delayed slot publication, sparse streaming, residency and CPU-consumed shader-written textures.
6. Complete shader feature parity, pipeline/shader caches, scan/warm, replay and pass timeline.
7. Port all GTA VI build profiles, renderer patches and settings, input mapping, ray-tracing/ambient path and FSR bridge with title-specific evidence.
8. Extend VICTORY-FEATURE-PARITY.md for every remaining source API, test, switch and CLI path; do not silently omit or mark unverified work as complete.
