#pragma once

#include <cstdint>
#include <string_view>

struct ID3D12Device;

namespace OpenEra::Graphics
{
// How a pipeline with a mesh stage is to run (docs/MESH-SHADER-FALLBACK-GFX906-DESIGN.md,
// section 3). Gate A of that design: the selection alone, from the public D3D12 mesh-shader tier.
// Nothing routes pipelines through it yet, and the fallback does not exist yet.

// The route a caller asks for. Auto is the default; the Force modes are test controls.
enum class MeshRouteRequest : uint8_t
{
    Auto,
    ForceNative,
    ForceFallback,
};

// The host's answer to D3D12_FEATURE_D3D12_OPTIONS7, as the application's own device gives it.
struct MeshCapability
{
    bool QuerySucceeded = false;
    // D3D12_MESH_SHADER_TIER: 0 is D3D12_MESH_SHADER_TIER_NOT_SUPPORTED.
    uint32_t MeshShaderTier = 0;
};

// What the translator could provide for this pipeline.
struct MeshTranslation
{
    // The mesh stage translated as a native mesh shader and its PSO validated.
    bool NativeAvailable = false;
    // The compute + classic-graphics fallback translated and every semantic the pipeline uses
    // passed qualification.
    bool FallbackQualified = false;
};

enum class MeshRoute : uint8_t
{
    Native,
    Fallback,
    Unsupported, // Fail closed: mark the pipeline unsupported; never drop geometry silently.
};

// Why a route was refused; None when one was chosen.
enum class MeshRouteReason : uint8_t
{
    None,
    FeatureQueryFailed,
    MeshTierUnavailable,
    NativeTranslationUnavailable,
    FallbackSemanticUnsupported,
};

struct MeshRouteDecision
{
    MeshRoute Route = MeshRoute::Unsupported;
    MeshRouteReason Reason = MeshRouteReason::None;
};

// The routing policy of the design's section 3 table.
[[nodiscard]] MeshRouteDecision SelectMeshRoute(MeshRouteRequest request, const MeshCapability& capability,
                                                const MeshTranslation& translation) noexcept;

// Queries D3D12_FEATURE_D3D12_OPTIONS7 on `device` (null: the query fails). Never inferred from
// the adapter's name, PCI ID or Vulkan version.
[[nodiscard]] MeshCapability QueryMeshCapability(ID3D12Device* device) noexcept;

[[nodiscard]] std::string_view MeshRouteReasonName(MeshRouteReason reason) noexcept;
} // namespace OpenEra::Graphics
