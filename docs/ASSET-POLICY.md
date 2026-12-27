# SixEra asset, source and data policy

## Source code

- The native base derives from OpenEra (GPL-3.0).
- The pinned VIctory reference submodule derives from a GPL-3.0-or-later workspace. Preserve the upstream LICENSE, file headers, credits and history reference.
- Review per-file copyright and licence before moving code from the submodule into the native tree. Check external crates, SDK bridges, generated code and any separately licensed assets independently.
- The VIctory source repository is private. Do not embed credentials in `.gitmodules`, scripts, Actions workflow files or documentation. Authorized engineers must authenticate using their own approved access or a narrowly scoped CI secret.

## Explicit known exception

Belobug's `docs/asset-policy.md` states that `crates/victory-formats/src/bcpack-tables.bin` (77,982 bytes) is not covered by its repository licence. Therefore:
- Do not copy this file into SixEra's own Git tree.
- Do not include it in SixEra release archives, packages or binaries.
- Do not build/link a SixEra executable that embeds it.
- Do not claim the remaining BCPack decoder works with a missing built-in table. A licensed replacement or independent lawful source is required.
- Keep this blocker visible in CI and handoffs until resolved.

## Game and platform data

Never store or send through Git, CI, issues or PRs:
- game executables, package contents, decrypted files, models, textures, audio, video, scripts, dialogue, text or other assets;
- screenshots, captures containing game pixels, shader dumps, memory dumps, converted assets or title-generated tables;
- proprietary Microsoft system binaries, console firmware, private SDK headers/libraries/samples, keys or certificates.

User-supplied title files, converted data, shader cache, captures, replay traces, logs and reports remain outside the repository. Use synthetic fixtures in CI. Runtime outputs must be guarded against writing into the Git worktree.

## VIctory-derived and title-specific implementation

The private source repository's policy does not override SixEra's repository policy. Do not copy or translate undocumented title identities, GUIDs, interface/vtable layouts, calling conventions, memory structures, shader identifiers, runtime mappings, hook offsets, signatures, title-derived BVH layouts, builder metadata, or traversal assumptions from VIctory/Belobug or another reverse-engineering project. Public API/ISA semantics and generic published algorithms may be implemented independently with attribution and synthetic tests. Establish undocumented title behavior only through public sources or controlled observation of a title the user owns. Profile-gate independently established title behavior, record its evidence/provenance, and do not imply that it is eligible for OpenEra.

## External runtime components

FidelityFX/FSR runtime DLLs and any proprietary upscaler binaries stay external user-supplied files unless their licence explicitly allows redistribution. Do not package Microsoft's proprietary runtime DLLs or SDK binaries.

## Enforcement

Add a deterministic repository allowlist and generated-output-path guard. Inspect submodule preparation, staged files, CI artifacts, and release archives for prohibited data. A discovered prohibited file must be handled through a reviewed history-removal procedure, not merely deleted in a later commit.
