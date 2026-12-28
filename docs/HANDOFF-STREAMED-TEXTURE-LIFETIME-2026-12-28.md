# Streamed-texture lifetime handoff — 2026-12-28

Status: current-main design refresh; design only.
Dependent queue foundation: [PR #34](https://github.com/HelaFaye/SixEra/pull/34).
Branch: `design/streamed-texture-lifetime-current-main-20261228`.
Base branch: `feat/queue-capture-budget-current-main-20261228`.
Base commit: `3229c987f28dfc157dfc1fc04aa6e7a896620f0b`.

## What changed from the legacy PR #17

The old [PR #17](https://github.com/HelaFaye/SixEra/pull/17) remains untouched on its December 22 stale integration base. This branch re-expresses its design on top of the current-main queue budget/completion implementation, and adds the missing TextureLayout × D3D12 footprint inventory. It contains documentation only; it does not introduce texture runtime code or copy PengVIn implementation.

The RFC is `docs/STREAMED-TEXTURE-LIFETIME-DESIGN.md`.

## Gate 0 validation

The dependency [PR #34](https://github.com/HelaFaye/SixEra/pull/34) is directly based on current `main` at `1d8d58809c5946de43d99e9c2d374947064f3165`. Its exact-head run [#52256145534](https://github.com/HelaFaye/SixEra/actions/runs/52256145534) completed successfully on `3229c987f28dfc157dfc1fc04aa6e7a896620f0b`:

- MSVC + C++ Core Check build and tests — passed.
- Clang-CL build and tests — passed.
- clang-format and clang-tidy — passed.
- Compatibility documentation — passed.

PR #34 remains a draft pending review. Therefore Gate 0 has a green exact-head hosted CI result, but it is not yet merged into `main`. Keep this texture RFC stacked on the PR #34 branch until the dependency is accepted. Do not call the texture runtime implementation-ready solely because CI passed.

## New format/footprint inventory

The RFC now derives its source-side eligibility set from the current SixEra `FormatLayoutOf()`, `TextureLayout::Create()`, `PlaneLayout::Create()` and `PlaneLayout::Addressable()` implementations. It records:

- accepted DXGI ID families and their element/block geometry;
- the recognized-but-unaddressable XOR swizzles and the single-sample constraint;
- the 3D layout mode restriction;
- split depth/stencil planes and the conversion needed for console format IDs 118–120;
- Xbox-only source formats 116–117 that currently have no validated desktop host mapping;
- unsupported packed/video/palettized formats that are deliberately rejected.

The D3D12 side is treated as a separate layout. The design calls `GetCopyableFootprints` for host footprints and uses its row sizes, row counts, offsets and total byte count. It keeps the conservative 256-byte row pitch and 512-byte placement alignments, and requires independent host resource creation/copy/readback checks. A successful footprint query is not treated as proof of adapter format support.

Official API references:
- [ID3D12Device::GetCopyableFootprints](https://learn.microsoft.com/en-us/windows/win32/api/d3d12/nf-d3d12-id3d12device-getcopyablefootprints)
- [Uploading texture data through buffers](https://learn.microsoft.com/en-us/windows/win32/direct3d12/upload-and-readback-of-texture-data)
- [ID3D12GraphicsCommandList::CopyTextureRegion](https://learn.microsoft.com/en-us/windows/win32/api/d3d12/nf-d3d12-id3d12graphicscommandlist-copytextureregion)
- [DXGI_FORMAT enumeration](https://learn.microsoft.com/en-us/windows/win32/api/dxgiformat/ne-dxgiformat-dxgi_format)

## Next implementation sequence

1. Complete review and merge of PR #34, then base the texture implementation on the resulting current `main`.
2. Add data-driven tests for `FormatLayoutOf`, addressable swizzles, dimension/sample constraints and rejected format groups.
3. Enumerate per-adapter host resource/format creation and `GetCopyableFootprints` results, starting with exact-host-format, single-sample colour formats.
4. Implement the pure generational-handle/change/byte-coverage state model with deterministic synthetic tests. Do not create D3D12 resources in this phase.
5. Add bounded staging leases only after exact coverage and footprint tests pass.
6. Add D3D12 resource creation, uploads, completion-token consumption and descriptor publication as later separately gated phases.

Depth/stencil, BC formats, Xbox-only formats, XOR swizzles and multisampling do not silently join the first milestone. Each needs its own source/host compatibility evidence and focused tests.

## Boundaries and non-claims

- The frozen VIctory submodule pin is unchanged.
- OpenEra code and its original CONTRIBUTING rules are unchanged.
- PengVIn remains a design reference; no PengVIn code is copied.
- No GTA VI data, captures or proprietary SDK content is included.
- No host CI result establishes Windows GPU, Proton, FEX, RK3588 or MI50 texture-upload qualification.
- Structured runtime telemetry remains configurable, opt-in/default-off and explicitly disableable.
