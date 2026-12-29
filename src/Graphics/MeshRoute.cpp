#include "Graphics/MeshRoute.h"

#include <d3d12.h>

namespace OpenEra::Graphics
{
MeshRouteDecision SelectMeshRoute(MeshRouteRequest request, const MeshCapability& capability,
                                  const MeshTranslation& translation) noexcept
{
    // A failed query counts as no native support (design section 3, last row).
    const bool nativeHost = capability.QuerySucceeded && capability.MeshShaderTier != 0;
    const MeshRouteReason noNative =
        capability.QuerySucceeded ? MeshRouteReason::MeshTierUnavailable : MeshRouteReason::FeatureQueryFailed;
    const auto fallback = [&]() -> MeshRouteDecision
    {
        if (translation.FallbackQualified)
        {
            return {.Route = MeshRoute::Fallback, .Reason = MeshRouteReason::None};
        }
        return {.Route = MeshRoute::Unsupported, .Reason = MeshRouteReason::FallbackSemanticUnsupported};
    };

    switch (request)
    {
    case MeshRouteRequest::ForceFallback:
        return fallback();
    case MeshRouteRequest::ForceNative:
        if (!nativeHost)
        {
            return {.Route = MeshRoute::Unsupported, .Reason = noNative};
        }
        if (!translation.NativeAvailable)
        {
            return {.Route = MeshRoute::Unsupported, .Reason = MeshRouteReason::NativeTranslationUnavailable};
        }
        return {.Route = MeshRoute::Native, .Reason = MeshRouteReason::None};
    case MeshRouteRequest::Auto:
        break;
    }
    if (nativeHost)
    {
        if (translation.NativeAvailable)
        {
            return {.Route = MeshRoute::Native, .Reason = MeshRouteReason::None};
        }
        // A host with mesh shaders whose native translation failed: the fallback may still
        // serve, if qualified; otherwise the native translation is what is missing.
        if (translation.FallbackQualified)
        {
            return {.Route = MeshRoute::Fallback, .Reason = MeshRouteReason::None};
        }
        return {.Route = MeshRoute::Unsupported, .Reason = MeshRouteReason::NativeTranslationUnavailable};
    }
    if (translation.FallbackQualified)
    {
        return {.Route = MeshRoute::Fallback, .Reason = MeshRouteReason::None};
    }
    return {.Route = MeshRoute::Unsupported, .Reason = MeshRouteReason::FallbackSemanticUnsupported};
}

MeshCapability QueryMeshCapability(ID3D12Device* device)
{
    MeshCapability capability;
    if (device == nullptr)
    {
        return capability;
    }
    D3D12_FEATURE_DATA_D3D12_OPTIONS7 options7{};
    const HRESULT result = device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS7, &options7, sizeof(options7));
    capability.QuerySucceeded = SUCCEEDED(result);
    if (capability.QuerySucceeded)
    {
        capability.MeshShaderTier = static_cast<uint32_t>(options7.MeshShaderTier);
    }
    return capability;
}

std::string_view MeshRouteReasonName(MeshRouteReason reason) noexcept
{
    switch (reason)
    {
    case MeshRouteReason::None:
        return "none";
    case MeshRouteReason::FeatureQueryFailed:
        return "feature query failed";
    case MeshRouteReason::MeshTierUnavailable:
        return "mesh tier unavailable";
    case MeshRouteReason::NativeTranslationUnavailable:
        return "native shader translation unavailable";
    case MeshRouteReason::FallbackSemanticUnsupported:
        return "fallback semantic unsupported";
    }
    return "unknown";
}
} // namespace OpenEra::Graphics
