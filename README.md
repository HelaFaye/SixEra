# SixEra — VIctory rebuilt on the OpenEra foundation

SixEra is the GTA VI-focused implementation of the VIctory runtime and optimization feature set on the OpenEra C++20 / Windows x64 / D3D12 foundation. The objective is full viable VIctory feature parity—including its title-specific renderer, shader, memory, submission, texture, replay, ray-tracing, input and diagnostics work—not a limited generic subset.

OpenEra remains a separate general GameCore project governed by its original [CONTRIBUTING.md](CONTRIBUTING.md). SixEra's VIctory-derived code is not automatically suitable for OpenEra.

> [!IMPORTANT]
> This is an integration workstream, not a claim that GTA VI currently boots, renders correctly or reaches a particular frame rate under SixEra. The native C++ port is not complete.

## Architecture and source pins

- Native product base: [HelaFaye/OpenEra](https://github.com/HelaFaye/OpenEra), source commit `4512c123b1c4330e91daa361ebd2cc5c04b63573`.
- VIctory feature reference: private Git submodule `vendor/VIctory`, pinned to [Belobug source commit](https://github.com/HelaFaye/Belobug-VIctory/commit/7048b758c18635fecec685ab2fcfcc0c5d68fd41). Engineers need read access to that repository.
- The VIctory source remains a pinned reference while its complete viable behaviour is ported into the native C++ runtime. SixEra is not intended to ship two unrelated compatibility engines.

## Engineering documents

- [Porting plan](docs/SIXERA-PORTING-PLAN.md)
- [Progress](docs/SIXERA-PORTING-PROGRESS.md)
- [Comparative evaluation protocol](docs/COMPARATIVE-EVALUATION-PROTOCOL.md)
- [Comparative experiment record v1](docs/COMPARATIVE-EVALUATION-RECORD-V1.md)
- [Engine integration crosswalk](docs/ENGINE-INTEGRATION.md)
- [VIctory feature-by-feature parity matrix](docs/VICTORY-FEATURE-PARITY.md)
- [Porting decisions and provenance](docs/PORTING-DECISIONS.md)
- [Asset policy](docs/ASSET-POLICY.md)
- [Engineering handoff](docs/HANDOFF-2026-12-19.md)

## Clean separation

OpenEra's original clean-room contribution rules remain unchanged. OpenEra only accepts changes that meet its own policy. SixEra may port compatible GPL-licensed source code with notices and provenance, but licence compatibility does not authorize copying undocumented reverse-engineering observations. Do not copy or translate undocumented GUIDs, interface/vtable layouts, calling conventions, game-specific memory structures, shader identifiers, runtime mappings, hook offsets, title-derived BVH layouts, or builder/traversal metadata from VIctory/Belobug or another reverse-engineering project. Re-establish undocumented behavior from public sources or controlled observation of a title the user owns. Any OpenEra backport must independently satisfy OpenEra's original CONTRIBUTING.md.

No game assets, proprietary binaries, SDK contents, firmware, keys or certificates belong in Git or CI. Belobug specifically records its BCPack table as outside its repository licence; it is not to be redistributed or linked into SixEra binaries without separately verified permission.

## Build baseline

The native OpenEra-derived product uses the inherited Windows 10/11 x64, MSVC/Clang-CL, CMake/Ninja and CTest toolchain documented in [CONTRIBUTING.md](CONTRIBUTING.md). The pinned Rust VIctory source requires its own Rust toolchain and authorized private-submodule access. See the handoff for exact commands and current verification gaps.
