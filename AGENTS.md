# AGENTS.md

These rules apply throughout SixEra. Read the plan, progress, porting decisions, engine integration design, asset policy, and current handoff before substantial changes. Also read the nested VIctory source instructions at `vendor/VIctory/AGENTS.md`.

## Project boundary
- SixEra is the GTA VI-focused implementation of the VIctory feature set on the OpenEra C++20 / Windows x64 / D3D12 foundation.
- OpenEra remains a general GameCore project. Its own `CONTRIBUTING.md` remains authoritative for changes proposed to OpenEra; do not relax or bypass it through SixEra.
- SixEra may port compatible GPL-3.0-or-later VIctory/Belobug code, including title-specific implementation, where the exact source, licence, notices and provenance are recorded. This permission is for SixEra; it does not make that code eligible for OpenEra.
- The VIctory submodule is pinned to `HelaFaye/Belobug-HUD-Audit-Handoff` commit `7048b758c18635fecec685ab2fcfcc0c5d68fd41`. It is private. Developers need authorized read access to that repo to initialize the submodule.
- The intended product is one coherent C++ SixEra runtime based on OpenEra with VIctory feature parity. The submodule is an immutable source reference for porting, not a second engine to ship alongside the C++ runtime.

## Porting and provenance
- Preserve the VIctory submodule commit until a reviewed source update is approved. Do not rewrite or patch the source repository from SixEra.
- For every port, record source repository, immutable commit, paths, authors/notices, licence, destination files, semantic changes, tests and benchmark evidence.
- Preserve upstream copyright and SPDX/license headers. Do not remove credits or relicense code under terms inconsistent with its source.
- Port semantics deliberately into OpenEra's architecture: C++20, RAII, CMake, D3D12 resource/fence lifetimes, existing shims and Catch2 tests. Do not blindly translate Rust ownership or concurrency patterns.
- Keep all VIctory/GTA VI-specific features in SixEra unless a specific change independently passes OpenEra's original `CONTRIBUTING.md`. **Only backport to OpenEra changes that comply with that original policy.** Every proposed backport requires a separate source-admissibility, clean-room evidence, provenance/attribution, test and OpenEra-CI review. GPL compatibility alone does not make a VIctory-derived change eligible. If any requirement is uncertain or unmet, keep the change SixEra-only or omit it.
- Never use leaked SDK/source, Microsoft GDK headers/libraries/samples, decompiled Microsoft binaries, proprietary system modules, firmware, keys or certificates.

## GTA VI and data policy
- SixEra's goal includes the full viable title-specific feature set from the pinned VIctory source: GTA build profiles, renderer workarounds, pipeline/shader paths, input, replay, FSR integration, ray tracing, and optimization controls. Do not omit a feature merely because it is title-specific; classify it, port it, or document a concrete reason it cannot be used.
- Do not put game executables, game assets, packages, shader dumps, memory dumps, screenshots, captures containing game pixels, converted assets or proprietary binaries in Git, CI, issues or pull requests.
- Belobug documents `bcpack-tables.bin` as not covered by its repository licence. Do not copy, embed, redistribute or link it into a SixEra binary until a separately verified licence grant exists. Do not invent substitute table data.
- The private upstream asset policy permits certain authored build identities, offsets and signatures. If SixEra ports them, preserve the exact author/source commit, policy basis and path; do not assume this relaxes OpenEra's policy for OpenEra.
- Keep user-supplied title folders, generated captures, shader caches, reports and converted data outside the repository.

## Engineering and tests
- Preserve correctness and ordering before speed. For D3D12, verify command-list ordering, queue ownership, barriers, fences, descriptor lifetime, memory residency/budget and device removal.
- Keep optimizations configurable and off/conservative until tests and controlled A/B measurements establish safe behavior. Do not blindly import `VICTORY_*` defaults.
- Use synthetic fixtures for routine CI. Never upload proprietary title data to CI.
- Performance claims require exact title build/profile, scene or replay identity, patch set, settings, resolution, CPU/GPU, driver, OS, build commit, warm-up, repeated runs, median and spread. A build/test pass is not a game compatibility or performance result.
- Verify exact commit heads. Report passed, failed, skipped and unverified checks separately.

## Workflow and handoff
- Preserve active branches and worktrees; never reset, clean, force-checkout, force-push, or overwrite parallel work.
- Keep the SixEra plan, progress, decisions, integration design, asset policy and handoff synchronized.
- Before closing a substantial task, inspect the full diff and tracked file list for accidental assets, omitted attribution and stale claims.
