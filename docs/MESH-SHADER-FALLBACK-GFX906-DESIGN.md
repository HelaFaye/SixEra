# Mesh-shader fallback for hosts without native mesh support

Status: design only. No mesh translator, fallback shader or runtime changes are included.
Target: Windows x64 D3D12 runtime, with eventual Wine/Proton + vkd3d-proton + RADV execution on RK3588/MI50.
Branch: `design/mesh-shader-fallback-gfx906-20261228`.
Source policy: public D3D12/HLSL/AMD ISA semantics and independently controlled tests only.

## 1. Problem and scope

The SixEra platform plan requires a mesh-shader fallback for the Vega 20 / GFX906 target. Current evidence from a sibling GFX906/RADV report indicates that the device family may not expose native mesh-shader support. This is adjacent-device evidence, **not a direct feature query from the user's MI50**. At runtime, the actual D3D12 device capability query must decide which path is available.

This proposal is about semantic compatibility, not performance. A compute-to-graphics fallback incurs additional global-memory traffic, an extra compute pass, and geometry-shader work. It may provide correct output at a low frame rate. Do not call it a performance optimization.

The proposal deliberately separates three questions:

1. Can the host D3D12 device execute a mesh pipeline?
2. Can SixEra independently decode/translate a given input mesh program into a normalized internal representation?
3. Can that program's observable output semantics be represented exactly by the fallback path?

A positive answer to one does not imply the others.

## 2. Current SixEra implementation audit

Reviewed against SixEra `main` at `1d8d58809c5946de43d99e9c2d374947064f3165`:

| Area | Current native state | Consequence |
|---|---|---|
| Pipeline stream adapter | `src/Graphics/ConsoleDevice.cpp` has a mesh pipeline subobject adaptation path and recognizes the corresponding host D3D12 mesh stage | Some mesh-pipeline state can be forwarded to a host device. This is not a mesh-shader translator or fallback. |
| Dispatch adapter | The same file forwards the console dispatch operation to `ID3D12GraphicsCommandList6::DispatchMesh` | On a host that cannot execute it, no compute/vertex fallback is synthesized. |
| Native stage model | `src/Graphics/Rdna2Translator.h` currently defines only Vertex, Pixel and Compute stages | No native Mesh or Amplification stage exists in the translator's stage model. |
| Native translation | `src/Graphics/ShaderTranslator.cpp` selects only Vertex, Pixel and Compute. Other program kinds return a translation failure. | A native mesh program does not currently produce translated DXIL through this path. |
| Pipeline failure disposition | An untranslatable native shader becomes an untranslated pipeline stand-in; work through that pipeline is skipped | A mesh dispatch can be skipped instead of rendered on a non-mesh host. |
| Feature detection | No `D3D12_FEATURE_D3D12_OPTIONS7` / `MeshShaderTier` query is present in the inspected native path | There is no explicit mesh-tier capability decision before choosing a pipeline route. |
| Shader compiler | `CompileHlsl` accepts a profile string, but the translator currently produces only vertex, pixel and compute shader programs | DXC's generic compile entrypoint does not supply the missing mesh-stage lowering or fallback. |

The current pipeline wrapper also has an internal user-data extraction table for selected translated stages. The Mesh and Amplification paths must not inherit Vertex/Pixel/Compute assumptions. Root signature visibility, application data, resource references, and the generated fallback's private buffers need a reviewed binding model.

No console-specific subobject numbers, interface IDs, vtable slots, calling conventions, program-kind values, title shader identifiers, or observed layouts are repeated or newly defined by this document. The existing wrapper is not authority to copy or extend undocumented interface data.

## 3. Public D3D12 capability selection

Query the actual device used by the runtime:

```cpp
D3D12_FEATURE_DATA_D3D12_OPTIONS7 options7{};
const HRESULT result = device->CheckFeatureSupport(
    D3D12_FEATURE_D3D12_OPTIONS7, &options7, sizeof(options7));

const bool nativeMeshAvailable =
    SUCCEEDED(result) &&
    options7.MeshShaderTier != D3D12_MESH_SHADER_TIER_NOT_SUPPORTED;
```

This uses the public `D3D12_FEATURE_D3D12_OPTIONS7` structure documented by Microsoft. When running under Wine/Proton and vkd3d-proton, the query made through the application's D3D12 device remains the authoritative capability result for that execution path. Do not infer support from the GPU name, PCI ID, Vulkan version string, or a sibling adapter.

Initial routing policy:

| Requested route | Host MeshShaderTier | Translation and semantics | Result |
|---|---|---|---|
| Auto | Tier 1 or higher | Native mesh translation and PSO validation pass | Use native mesh path |
| Auto | Not supported | Fallback translation and every required semantic pass qualification | Use compute + classic graphics fallback |
| Auto | Not supported | Fallback is incomplete or a required semantic is unsupported | Fail/mark pipeline unsupported; never silently drop geometry |
| Force fallback (test control) | Any | Fallback qualification passes | Use fallback so native/fallback outputs can be compared |
| Force native (test control) | Not supported | Any | Fail clearly; never issue an unsupported mesh pipeline |
| Any | Feature query fails | Unknown | Treat native support as unavailable; use fallback only if fully qualified, otherwise fail closed |

The diagnostic reason must distinguish `feature query failed`, `mesh tier unavailable`, `native shader translation unavailable`, and `fallback semantic unsupported`.

The initial runtime selector should not add a persistent telemetry stream. Any structured counts/timings introduced later must be configurable, opt-in/default-off, and explicitly disableable.

## 4. Public mesh-stage contract to preserve

The fallback must implement the public D3D12/HLSL mesh-stage contract, not a donor project's assumptions.

### 4.1 Workgroup execution and outputs

A D3D12 Mesh Shader runs in threadgroups, has compute-like local/group IDs and groupshared storage, and writes a collection of vertices, primitive indices, and optional per-primitive attributes. There is no input-assembler vertex-fetch stage in the mesh pipeline. The program is responsible for obtaining or generating input geometry.

The shader calls `SetMeshOutputCounts` once, before writing any output arrays. The count is uniform for the threadgroup: the first active invocation supplies the accepted values. A path that returns without calling it exports no mesh. This behavior must remain true in the compute translation.

D3D12's required mesh-shader limits include:
- no more than 128 threads in a mesh threadgroup;
- no more than 256 output vertices or 256 output primitives per threadgroup;
- no more than 32 KiB of mesh output data per threadgroup, including the specified alignment accounting;
- no more than 16 KiB amplification payload when an Amplification Shader is used.

These are D3D12 public API requirements, not guesses about a console implementation. Every converted program must pass the corresponding compile/validation constraints. If its normalized metadata exceeds the applicable public limits, reject it rather than truncating output.

### 4.2 Output interfaces

The internal normalized program representation must keep the following separate:

- per-vertex attributes and their interpolation modes;
- per-primitive attributes, which are uniform for a primitive and must be delivered to the pixel shader as non-interpolated values;
- the primitive index list and topology;
- the dynamic vertex and primitive counts;
- optional culling and system-value outputs;
- an optional explicit `SV_PrimitiveID` value for each primitive;
- threadgroup dimensions, group IDs, groupshared memory and synchronization behavior.

Mesh-to-pixel signature linkage is by semantic name and semantic index, not merely by packed register location. Vertex and primitive attributes have distinct packing rules. The generated classic graphics stages must produce a pixel-shader input signature with the same semantic names, indices, scalar types, component widths and interpolation behaviour.

### 4.3 Rasterization ordering

The public D3D12 specification defines ordering that the fallback must respect:

- Within each mesh threadgroup, primitives retire in the order they were specified.
- Without an Amplification Shader, threadgroups from a single mesh dispatch retire in defined flattened group order (X varies fastest, then Y, then Z).
- With an Amplification Shader, ordering is only partial: parent amplification groups retain their defined order, while child mesh groups of one parent may retire in any order.
- Pixel shader invocation order itself is not guaranteed; the ordering guarantees apply to resulting render-target/depth/stencil accesses. Ordered pixel-shader UAV access still requires the applicable ROV semantics.

A compute dispatch does not execute groups in rasterization order. Therefore, the fallback must not append group outputs using an unconstrained global atomic counter and assume that allocation order is dispatch order. Use explicit group-indexed output slots followed by a deterministic flatten/compaction pass, or another design with a tested ordering proof.

### 4.4 Important system values and edge cases

The normalized representation and fallback need explicit handling for:
- `SV_Position`, clip distance and cull distance;
- per-primitive `SV_RenderTargetArrayIndex` and `SV_ViewportArrayIndex`;
- `SV_CullPrimitive`, including its per-view behaviour;
- `SV_PrimitiveID`: a Mesh Shader does not receive a system-generated primitive ID from the rasterizer. A mesh program may output its own value for each primitive;
- barycentric and vertex-at-vertex reads;
- view instancing and `SV_ViewID`;
- line versus triangle output topology;
- primitives with no output, partially written but unused vertices, duplicate vertices and arbitrary output indices;
- wave operations, barriers and groupshared memory.

These are independent semantic axes. The fallback is not considered complete merely because a triangle fixture renders.

## 5. Candidate fallback architecture

This is a design proposal to test; it is not yet selected as the final implementation.

### Phase A — mesh program to compute

Translate the normalized Mesh program into a compute shader with the same threadgroup dimensions, local IDs, group IDs, wave behaviour, groupshared memory and barriers.

Replace the special mesh output interface with bounded, group-indexed UAV slots:
- one slot for the group's vertex attributes;
- one slot for its primitive indices;
- one slot for its per-primitive attributes;
- one count/validity record carrying the accepted vertex and primitive counts.

The slots are addressed by the group ID derived from the public dispatch dimensions, not by an inter-thread scheduling counter. The storage layout is generated from the normalized output signature. Arithmetic for slot size, group count, base offsets and total buffer size must be checked before allocating or recording the operation.

The compute variant must preserve the one-time, uniform `SetMeshOutputCounts` semantics. Output writes made before a valid count are not accepted. If the path cannot prove correct group output bounds or array initialization, it must reject the shader.

### Phase B — deterministic flatten and compaction

A second compute pass reads group slots in the public rasterization-order key and creates a compacted primitive record stream. Each record contains:
- the three output vertex indices;
- the original primitive output attributes;
- the original primitive ID, if the pixel shader consumes it;
- viewport/render-target routing data;
- the primitive's culling/view mask decision.

Compaction must be stable: records preserve required primitive order and the relative order of surviving primitives. A two-pass prefix-sum or an equivalent stable method is acceptable; a global atomic append without a deterministic order proof is not.

This pass also creates draw arguments for exactly the surviving primitive-record count. An empty output produces a zero draw, not a dummy triangle.

### Phase C — classic graphics pipeline

Candidate raster path:

1. Draw one point per compacted primitive record.
2. A generated Vertex Shader forwards the primitive-record index to a generated Geometry Shader.
3. The Geometry Shader loads the record's three vertex indices and per-vertex/per-primitive data, then emits the triangle using the original output signature.
4. The Geometry Shader emits the original `SV_PrimitiveID` value when required, forwards render-target/viewport routing, and emits no primitive for a cull decision.
5. The original pixel shader runs with its matched semantic signature.

This design uses the Geometry Shader because the public HLSL contract permits the Geometry Shader to output `SV_PrimitiveID`, and because it is a stage where per-primitive routing values can be emitted. A pure vertex-pulling Vertex Shader path is not assumed equivalent: a Vertex Shader cannot independently represent every per-primitive/system-value behaviour that a mesh pipeline can express.

The generated geometry stage is a candidate, not proof of parity. It requires tests for output ordering, interpolation, provoking-vertex behaviour, system-value propagation, culling and depth/stencil/blend results. If any required pixel input or rasterizer semantic cannot be represented, the pipeline is outside the fallback's qualified subset and must be rejected.

### Phase D — direct and indirect dispatch

For a direct mesh dispatch, the intended command sequence is:

```text
compute(mesh-as-compute)
  -> UAV barrier
  -> compute(stable compaction + draw arguments)
  -> UAV/indirect-argument barriers
  -> classic point-list draw through generated VS/GS
```

The entire sequence must be one ordered command-list operation. It must not be partially deferred or interleaved with title commands. Preserve descriptor snapshots, root bindings, resource states and all staging/output-buffer captures until queue completion.

Indirect mesh dispatch is a separate phase. It requires a GPU-side conversion of the mesh indirect arguments into compute-dispatch and draw arguments, with bounds validation and a deterministic split/batch policy. Do not reinterpret a mesh indirect command as an ordinary draw or dispatch. Until this path is implemented and tested, an indirect mesh pipeline is explicitly unsupported on a no-mesh host.

### Phase E — bounded ring and batching

Output memory is bounded by the already validated per-group output signature and the existing device memory budget. Large dispatches are divided into contiguous group-index ranges. Batches must be retired/drawn in an order proven equivalent to the public mesh ordering contract.

Use SixEra's shared budget and same-queue retirement ownership (the queue foundation currently under review in [PR #34](https://github.com/HelaFaye/SixEra/pull/34)) for retained command captures and output-buffer lifetimes. Do not release/reuse a ring segment until its queue completion token is complete. Uncertain execution or failed fence signalling quarantines that segment.

Do not hardcode a ring size or output pool size from VIctory, PengVIn, another GPU, or a particular title. Derive and cap it from normalized program metadata, actual host memory budget and tested batch size. If a budget cannot be reserved, reject or split before submission.

## 6. Amplification/task stage policy

The first implementation must not assume that no task/amplification stage exists. A public Mesh + Amplification pipeline uses a payload and can create child mesh threadgroups with partial ordering guarantees.

Before accepting such a pipeline, SixEra must independently establish:
- whether an Amplification Shader is present;
- its public stage semantics and payload signature;
- how child group counts and parent-to-child relationships are represented in the normalized IR;
- which ordering guarantees apply to its output records;
- whether task payload, group-shared state, culling and indirect child dispatch can be preserved.

Until the path has its own translated stage, stable output mapping and tests, pipelines with Amplification Shader work on a host without mesh support are unsupported. They must not silently skip the Amplification Shader and run a single Mesh dispatch.

No title-specific assertion about whether a title uses task/amplification shaders is made by this document.

## 7. Clean-room input and metadata gate

The new translator must consume a normalized program representation whose inputs are supported by public documentation or controlled observation of a title the owner possesses.

The following are hard gates before native Mesh-stage decoding is implemented:
- identify a public, independently supportable source for the stage discriminator and its register/resource metadata, or establish those details through controlled observation of a user-owned title;
- keep public RDNA ISA semantics separate from any title-observed metadata;
- preserve unknown or unsupported instructions as explicit errors, not no-ops;
- do not copy or translate VIctory/Belobug program-kind values, console pipeline subobject numbers, vtable slots, interface IDs, calling conventions, memory layouts, shader identifiers, build offsets or title shader inventories;
- do not put game-derived shader bytecode, hashes, output signatures, captures, screenshots or other title data into Git, CI or PR comments.

SixEra's existing wrapper's presence is not permission to add or change undocumented values. No such value is restated in this RFC.

## 8. Runtime selection and pipeline cache

The native/fallback choice must be part of the pipeline compilation identity. At minimum, the translation/pipeline cache key must account for:
- translator version;
- host MeshShaderTier and any additional queried rasterizer capability used by the fallback;
- selected mode (`auto`, forced-native test, forced-fallback test);
- output topology and normalized vertex/primitive signatures;
- view-instancing/barycentric/system-value capabilities;
- fallback version and generated VS/GS signature.

A cached native mesh PSO must not be reused on a host that only supports the fallback. A cached fallback pipeline must not hide a missing native translation or an unsupported semantic.

Default mode is `auto`: use a qualified native route when available; otherwise use a qualified fallback; otherwise fail closed with a specific diagnostic. Force modes are test controls, not performance profiles.

## 9. Synthetic tests and acceptance

### Translator tests

- normalized mesh IR to compute HLSL preserves group size, local/group IDs, wave operations, barriers and groupshared storage;
- count output defaults to zero; valid uniform count writes dominate all output writes;
- out-of-range vertex/primitive/index writes fail validation;
- output array indexing, topology and semantic signatures are preserved;
- per-vertex interpolation and per-primitive non-interpolation are matched;
- explicit primitive IDs and per-primitive routing fields are forwarded;
- unsupported task/amplification, view-instancing, barycentric and system-value cases are rejected until qualified.

### GPU equivalence tests

On a device where `MeshShaderTier` is available:
- run the native mesh path;
- force the fallback path on the same adapter;
- compare color, depth, stencil and readback results for overlapping triangles, blend/depth ties, culling, zero-output groups, varying output counts, nontrivial indices and per-primitive attributes;
- test explicit `SV_PrimitiveID`, viewport/render-target routing, clip/cull distances, barycentric use and the supported topology subset;
- test group ordering and parent/child ordering when amplification is supported.

WARP may be used only after querying its actual MeshShaderTier. Do not assume every WARP version supports Mesh Shaders. If the test adapter does not support native mesh shaders, it cannot serve as the native-vs-fallback oracle.

On devices without native mesh support:
- verify that no host mesh PSO or `DispatchMesh` is issued for a fallback-selected pipeline;
- verify compute -> barriers -> generated graphics ordering;
- test direct dispatch first, then indirect argument transformation separately;
- verify output-ring reuse only after queue completion and quarantine after uncertain submission/device removal.

### Target qualification

The eventual Orange Pi route requires:
- the actual MI50 D3D12 feature query through the chosen FEX + Wine/Proton + vkd3d-proton + RADV stack;
- the exact adapter/driver version, feature query result and test configuration;
- synthetic readback equivalence and actual resource/fence lifetime tests on that stack.

A sibling Vega 20 report, a WARP result, or a host compiler build is not MI50 qualification. No GTA VI boot, visual correctness, performance, or playability claim follows from synthetic tests.

## 10. Structured diagnostics

The diagnostic summary should distinguish:
- native mesh tier and feature-query result;
- native stage translation status;
- fallback eligibility/rejection reason;
- per-phase allocation/budget refusal;
- direct versus indirect fallback path;
- queue completion and quarantine outcome.

No high-rate telemetry is enabled by this design. Any structured performance or memory telemetry later added must remain configurable, opt-in/default-off, and explicitly disableable. Normal diagnostic logging is separate from structured telemetry.

## 11. Implementation order

1. **Gate A — capability and pipeline audit:** add a public `D3D12_OPTIONS7` query and synthetic tests for supported/unsupported/failed-query routing. Do not alter translation or dispatch yet.
2. **Gate B — normalized-stage design:** specify a clean-room Mesh IR, source-stage evidence requirements, user-data layout and a public-instruction support table. No native stage discriminator is added until its provenance is acceptable.
3. **Gate C — compute translation:** implement one independently supported mesh IR fixture as compute, with exact output-count and bounds semantics. Add HLSL/DXIL compile tests.
4. **Gate D — geometry reconstruction:** implement the generated VS/GS output path and stable compaction. Test semantic linkage, primitive IDs, culling, viewport/RT routing and output order.
5. **Gate E — direct dispatch integration:** turn the dispatch call into one ordered recording boundary; retain all resources using the queue retirement token; gate on PR #34 being merged and current main refreshed.
6. **Gate F — indirect dispatch:** add the independent argument transformation and bounded batch tests.
7. **Gate G — physical-device qualification:** run the synthetic suite through the exact target FEX/Proton/vkd3d-proton/RADV stack, then report target-owned title behaviour separately.

Do not enable a partially supported fallback in Auto mode. A missing feature must produce an explicit unsupported result, not silently remove geometry.

## 12. Non-goals

- No title-derived shader inventory, title program identifiers, offsets, mappings or memory layouts.
- No imported VIctory mesh fallback implementation or code translation.
- No requirement to support task/amplification in the first fallback milestone.
- No attempt to emulate mesh shading faster than native mesh hardware.
- No removal of mesh workloads, pixel shaders, geometry, or render targets as a workaround.
- No GPU-specific ring size, LRU, VRAM threshold or telemetry overhead selected without measurement.
- No source pin update and no OpenEra backport.

## 13. Public references

- [DirectX Mesh Shader specification](https://microsoft.github.io/DirectX-Specs/d3d/MeshShader.html): output arrays/counts, group limits, primitive attributes, rasterization order, native/indirect dispatch and mesh PSO rules.
- [D3D12_OPTIONS7 feature structure](https://learn.microsoft.com/en-us/windows/win32/api/d3d12/ns-d3d12-d3d12_feature_data_d3d12_options7): authoritative `MeshShaderTier` query result for the application D3D12 device.
- [D3D12_FEATURE enumeration](https://learn.microsoft.com/en-us/windows/win32/api/d3d12/ne-d3d12-d3d12_feature): `D3D12_FEATURE_D3D12_OPTIONS7` query selector.
- [HLSL system-value semantics](https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/dx-graphics-hlsl-semantics): `SV_PrimitiveID`, `SV_RenderTargetArrayIndex` and `SV_ViewportArrayIndex` stage rules.
- [Geometry shader stage](https://learn.microsoft.com/en-us/windows-hardware/drivers/display/geometry-shader-stage): geometry-stage primitive input/output model.
- [Khronos VK_EXT_mesh_shader feature description](https://docs.vulkan.org/features/latest/features/proposals/VK_EXT_mesh_shader.html): cross-API context only; not a substitute for the D3D12 device feature query used by this runtime.

No external implementation code is copied by this RFC.
