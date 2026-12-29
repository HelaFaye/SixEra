# Mesh-shader fallback handoff — 2026-12-28

Status: design only; no runtime code.
Branch: `design/mesh-shader-fallback-gfx906-20261228`
Base: current SixEra `main` at review.
Design: `docs/MESH-SHADER-FALLBACK-GFX906-DESIGN.md`

## Current implementation correction

SixEra already has a limited mesh pipeline stream adapter and a `DispatchMesh` forwarding wrapper in `src/Graphics/ConsoleDevice.cpp`. This does not amount to native mesh support on every D3D12 host, nor to a fallback.

The current `ShaderStage` model and `ShaderTranslator.cpp` stage selection cover only Vertex, Pixel and Compute. The native shader translator does not yet produce a Mesh-stage translation. When an input native shader cannot be translated, the pipeline may become an untranslated stand-in and associated work is skipped. The wrapper does not query `D3D12_FEATURE_D3D12_OPTIONS7` / `MeshShaderTier`, nor synthesize compute + classic graphics work.

The design therefore treats three capabilities separately: host mesh-tier support, independent native mesh-stage translation, and output-semantic equivalence of the fallback.

## Design decisions

1. Query the actual application's D3D12 device using public `D3D12_FEATURE_D3D12_OPTIONS7` and branch on `MeshShaderTier`. Never infer support from GPU name, PCI ID or Vulkan version.
2. Convert a normalized Mesh program to compute with fixed per-group output slots, preserving group/local IDs, wave/shared-memory behaviour and the public output-count contract.
3. Use stable compaction in public rasterization order; do not append workgroups through a global atomic and assume dispatch order.
4. Reconstruct a classic graphics pipeline through a generated point-list Vertex/Geometry Shader path. The Geometry Shader is the candidate stage for preserving explicit `SV_PrimitiveID`, per-primitive values, viewport/render-target routing, and primitive culling. This remains a hypothesis until tests prove equivalence.
5. Treat direct and indirect dispatch separately. Do not reinterpret mesh indirect commands as standard dispatch/draw commands.
6. Keep Amplification/task pipelines outside the first implementation until their public payload, parent/child grouping and partial-order semantics have an independently validated normalized representation.
7. Fail closed for every semantic outside the proven fallback subset; never drop geometry silently.
8. Retain compute output buffers and generated pipeline state through the ordered command recorder and same-queue completion/retirement owner. The queue contract is currently under review in PR #34.

## Clean-room and qualification constraints

This design is based on public Microsoft D3D12/HLSL documentation and Khronos' public Vulkan extension description. It does not copy VIctory's mesh fallback implementation, title-specific shader inventory, program identifiers, subobject numbers, memory layouts, offsets, or other reverse-engineering observations. The source pin remains unchanged.

A Vega 20/GFX906 sibling-device RADV report motivates this work but does not prove the user's MI50 capability. The exact device's D3D12 feature query through the chosen FEX/Proton/vkd3d-proton path is the acceptance source. WARP is only an oracle when its own feature query reports native mesh support.

## Next gates

- **A (implemented 2026-12-29, branch `feat/mesh-route-selection-20261229`):** `src/Graphics/MeshRoute.h/.cpp`, the section 3 routing table as `SelectMeshRoute`, the public `D3D12_FEATURE_D3D12_OPTIONS7` query as `QueryMeshCapability`, and the four diagnostic reasons. `tests/MeshRouteTests.cpp` covers every row of the table. Nothing routes pipelines through it yet. One case the table leaves open, Auto on a mesh-tier host whose native translation failed, follows section 8: a qualified fallback, otherwise fail closed with "native shader translation unavailable". Written from this design and the public D3D12 API only; no VIctory, Belobug or victory-rx580 code.
- **B:** define the normalized Mesh IR and clean-room stage metadata provenance gate.
- **C:** implement a single synthetic mesh fixture translated as compute and test count/output bounds.
- **D:** implement the generated VS/GS reconstruction with stable compaction and full semantic fixtures.
- **E:** integrate direct dispatch as one ordered command-list operation with queue capture lifetime.
- **F:** implement indirect mesh dispatch separately.
- **G:** validate on the exact MI50 / RK3588 / FEX / Proton / vkd3d-proton / RADV route.

No gameplay, performance, title compatibility, or MI50 support claim is made by this handoff.
