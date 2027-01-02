# AGENTS.md

These rules apply throughout SixEra. Follow inherited OpenEra CONTRIBUTING.md, README, COMPATIBILITY.md, and the SixEra documentation.

## SixEra product boundary and source pin
- SixEra is the GTA VI-focused implementation of the VIctory feature set on the OpenEra C++20 / Windows x64 / D3D12 foundation. The product target is one coherent native C++ runtime; the Rust VIctory submodule is an immutable implementation reference, not a second engine to ship.
- The native baseline is OpenEra commit `4512c123b1c4330e91daa361ebd2cc5c04b63573`. The private source reference is `vendor/VIctory`, pinned to HelaFaye/Belobug-VIctory commit `7048b758c18635fecec685ab2fcfcc0c5d68fd41`. Preserve that pin until a separately reviewed source update is approved.
- The feature-parity matrix is an inventory and engineering target, not permission to import restricted reverse-engineering observations. Every source-derived change remains subject to the clean-room and source-admissibility rules below and OpenEra's original CONTRIBUTING.md for any proposed OpenEra backport.
- Before substantial work, also read `docs/ENGINE-INTEGRATION.md`, `docs/VICTORY-FEATURE-PARITY.md`, and the current `docs/HANDOFF-2026-12-19.md`.

## Purpose and repository boundaries
- SixEra is the GTA VI-focused optimization fork of OpenEra. Keep generally useful GameCore fixes in OpenEra; keep title-specific profiles, renderer experiments, benchmarks, and patches here.
- Preserve the exact OpenEra source baseline and record every later upstream sync.
- Before substantial work, read this file, docs/SIXERA-PORTING-PLAN.md, docs/SIXERA-PORTING-PROGRESS.md, docs/PORTING-DECISIONS.md, and docs/ASSET-POLICY.md.
- Preserve existing branches, PRs, and worktrees. Never reset, clean, force-checkout, force-push, or overwrite parallel work.

## Clean-room and source provenance
- Follow OpenEra's CONTRIBUTING.md. Use public documentation, synthetic probes, observable behavior from a title the user owns, and compatible open-source code.
- GPL-3.0-or-later code from Belobug/VIctory may be considered because it is compatible with this GPL-3.0 codebase. For each port, record source repo, immutable commit, path, original author/notices, license, destination, modifications, tests, and CI.
- Do not copy or translate undocumented reverse-engineered GUIDs, interface layouts, vtable slots, calling conventions, game-specific memory structures, shader identifiers, runtime mappings, hook offsets, or other title observations from VIctory/Belobug or another RE project. Independently establish undocumented behavior through public sources or controlled observation of a title the user owns.
- No leaked SDK/source, private SDK material, proprietary system binaries, firmware, keys, certificates, or decompilation of Microsoft system binaries.
- Separate public ISA/API semantics, title-observed behavior, inference, and unknowns.

## Game content
- No game executable/sections, DLLs, models, textures, audio, video, text, packages, shader dumps, screenshots, game-pixel captures, memory dumps, converted assets, or other game-derived content in Git, issues, PRs, or plaintext CI storage. The protected encrypted CI exception in `docs/ASSET-POLICY.md` is the only permitted path for real-title test inputs.
- Keep title files, plaintext caches, captures, replay traces, logs and reports containing game data outside the repository. Synthetic fixtures remain the default; real-title CI use requires the exact policy approval, encrypted handoff, separate key release, protected job, and cleanup gates in `docs/ASSET-POLICY.md`.
- SixEra does not inherit Belobug's BCPack binary-table exception. No binary exception is approved.
- See docs/ASSET-POLICY.md.

## Implementation and verification
- Preserve OpenEra's C++20, Windows x64, CMake, naming, formatting, and test conventions; do not transplant the Rust workspace wholesale.
- Make narrow ports with tests. Establish resource lifetime, ordering, lock/fence, aliasing, and invalidation invariants before wiring new paths into runtime paths.
- For D3D12 changes, verify command-list/resource states, queue ownership, descriptor lifetimes, fences, memory budget/residency, and device removal. Never remove required synchronization for a timing result.
- For shader work, use public AMD ISA/driver sources and independently authored fixtures. Do not copy Belobug's title-derived BVH node layouts, builder metadata, or traversal assumptions.
- Keep experiments disabled or conservative until correctness and controlled A/B tests pass. Do not copy VICTORY_* environment variables blindly.
- Performance claims require the same title build/profile, scene/replay, settings, resolution, GPU/CPU, driver, OS, build commit, warm-up, run count, median and spread. Separate GPU-bound and CPU-bound changes.
- A host build, mock, unit test, or synthetic shader does not establish compatibility, visual correctness, performance, or physical-device behavior.

## CI and documentation
- Reuse inherited OpenEra workflows. Run format, MSVC + C++ Core Check build/CTest, Clang-CL build/CTest, clang-tidy, and compatibility-doc checks as applicable.
- Verify the exact head and inspect failed job logs; queued or skipped jobs are not passes.
- Use CI for lightweight tasks and tests (format, builds, CTest, clang-tidy, doc checks), and for custom batched runs after a repack. Run heavy work locally: long builds, GPU suites, benchmarks and title runs.
- Keep the SixEra plan, progress, porting decisions, asset policy, and handoff current. Review final diff and tracked files for provenance and policy violations.

## Branches

- Name a branch `<kind>/<topic>-<YYYYMMDD>` for what it changes, with the date it was started: `feat/`, `fix/`, `test/`, `docs/`, `design/` (proposals), `ci/` or `integration/` (branches that combine others). For example `fix/rdna2-cvt-rpi-exact-half-20261222`. Do not name one after a session, tool or agent ID.

## Tool economy and cost control

- Before choosing a tool or external service, assess whether it consumes a finite quota, metered credits, paid compute, or other billable resources. Prefer methods that avoid recurring or finite usage costs when they can achieve the same result reliably.
- Prefer existing local capabilities, cached artifacts, built-in integrations, direct APIs, and free/public resources where appropriate. Use metered browser automation or paid external services only when the required interaction or capability is genuinely unavailable through lower-cost methods.
- Do not use a costly or quota-limited capability for routine work when an equivalent lower-cost method is available. Batch related read operations, avoid redundant polling and searches, reuse verified results, and keep test matrices and validation runs proportionate to the question being answered.
- Do not incur charges, purchase credits, enable paid services, start paid compute, or change billing plans without the repository owner's explicit approval. If a required operation has a material or uncertain cost, stop and explain the cost/benefit before proceeding.
- Never trade away correctness, security, provenance, or required validation merely to save cost. Record when a lower-cost check is only partial, synthetic, or otherwise weaker than the required qualification.
