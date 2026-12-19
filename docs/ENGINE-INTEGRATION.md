# SixEra engine integration design

Last revised: 2026-12-19

## End state

SixEra is one C++20 Windows x64 product on the OpenEra source foundation, with VIctory's complete compatible runtime, shader, renderer, GTA VI profile, diagnostic and optimization behaviour ported into it. It is not intended to launch an unrelated Rust runtime as a second product.

The VIctory submodule is the pinned source of truth for feature behaviour, provenance and comparison while native C++ ports are implemented. Keep the submodule immutable during a port; changes to the source reference are separate reviewed pin updates.

## Module crosswalk

| VIctory crate / app | OpenEra / SixEra native destination | Integration approach |
|---|---|---|
| `victory-core` | `src/Core`, `src/App/Settings` | Port config semantics, structured logging, repository output-path guard and asset policy into existing Core abstractions. |
| `victory-pe` | `src/Loader/PeReader`, `src/Core/ByteReader` | Compare supported PE/COFF forms, errors and parser edge cases; keep existing bounds-checked C++ parser and port missing semantics/tests. |
| `victory-loader` | `src/Loader` | Port preparation, profile selection, map/bind/start behaviour, TLS, crash reporting and import policy; preserve OpenEra tested order and C++/Windows error contracts. |
| `victory-hle` | `src/Kernel`, `src/Loader/HostModules` | Map every HLE module and export to an existing shim or a new module. Preserve import resolution precedence and pseudo-handle semantics. |
| `victory-gpu` | `src/Graphics`, plus queue support in `src/Kernel` | Port D3D12 object/command execution, descriptor state, memory tracking, write guards, submission scheduling, texture transfers and device diagnostics. |
| `victory-shader` | `src/Graphics/Rdna2Translator`, `NativeProgram`, `ShaderTranslator` | Port IR/SSA, structural transforms, resource tracing and DXIL emission. Compare instruction coverage and preserve exact semantic tests. |
| `victory-formats` | `src/Graphics/TextureLayout`, `TextureComputer`, future format/audio modules | Port texture tiling/conversion, compression and codec semantics. BCPack built-in tables are blocked by their explicit source-policy exception. |
| `victory-pipeline` | `src/Graphics/ShaderCache`, `src/App` pipeline/bake commands | Port content-addressed conversion caches, versioning, invalidation and pipeline warm-up. |
| `victory-game` | new `src/Game` or `src/Title` module | Port GTA VI profiles, build identities and title-specific patch control, with exact file-level provenance. |
| `apps/victory` | `src/App` | Port CLI commands, options, config, logs, run/census/inspect/translate/warm/replay flows to one SixEra executable. |
| `xtask` | `tools`, root CI and policy scripts | Port source policy, output-path validation, developer hooks and CI gates. |

## Integration rules

1. Inventory all exports, modules, commands, feature flags and tests in the pinned VIctory workspace. Keep a row for every item.
2. For each row, record the current OpenEra behaviour and gaps before editing.
3. Pick one owner per behaviour. Do not leave duplicate C++ paths with subtly different synchronization or persistence semantics.
4. Port source-derived algorithms with file-level provenance. Preserve author notices and source licence.
5. Translate Rust concurrency and ownership into explicit C++ RAII/lifetime/lock/fence rules. Do not mechanically translate syntax.
6. Add synthetic tests before enabling the path in the runtime.
7. Keep per-build GTA behaviour behind explicit profile selection. Generic titles must not receive GTA VI patches.
8. Run the C++ gates from OpenEra CONTRIBUTING and the new tests. Keep reference Rust checks separate and access-gated because the submodule is private.

## First parity milestones

- Loader/HLE/API parity matrix and runnable native SixEra launcher.
- D3D12 command/list/queue execution and descriptors.
- Shader compiler feature coverage and persistent cache.
- Fine-grained memory/descriptor write tracking, submission scheduling and GPU copies.
- Texture uploads/readback, sparse textures, indirect work and residency.
- GTA VI profiles and all renderer optimization switches.
- Ray tracing, ambient settling, FSR bridge, keyboard/mouse and replay/performance tooling.

## Non-goals

- Shipping the Rust and C++ engines side by side as independent products.
- Copying proprietary game assets or system binaries.
- Importing BCPack's expressly unlicensed built-in table.
- Backporting undocumented RE mappings from SixEra into OpenEra without independent OpenEra-compliant evidence.
