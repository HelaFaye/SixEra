#include <catch2/catch_test_macros.hpp>

#include "Graphics/MeshRoute.h"

using namespace OpenEra::Graphics;

// The routing table of docs/MESH-SHADER-FALLBACK-GFX906-DESIGN.md, section 3, row by row.
namespace
{
constexpr MeshCapability kTier1{.QuerySucceeded = true, .MeshShaderTier = 1};
constexpr MeshCapability kNoTier{.QuerySucceeded = true, .MeshShaderTier = 0};
constexpr MeshCapability kQueryFailed{.QuerySucceeded = false, .MeshShaderTier = 0};

constexpr MeshTranslation kBoth{.NativeAvailable = true, .FallbackQualified = true};
constexpr MeshTranslation kNativeOnly{.NativeAvailable = true, .FallbackQualified = false};
constexpr MeshTranslation kFallbackOnly{.NativeAvailable = false, .FallbackQualified = true};
constexpr MeshTranslation kNeither{.NativeAvailable = false, .FallbackQualified = false};

bool Is(MeshRouteDecision d, MeshRoute route, MeshRouteReason reason)
{
    return d.Route == route && d.Reason == reason;
}
} // namespace

TEST_CASE("Auto takes the native mesh path where the host has a mesh tier", "[graphics][mesh]")
{
    CHECK(Is(SelectMeshRoute(MeshRouteRequest::Auto, kTier1, kBoth), MeshRoute::Native, MeshRouteReason::None));
    CHECK(Is(SelectMeshRoute(MeshRouteRequest::Auto, kTier1, kNativeOnly), MeshRoute::Native, MeshRouteReason::None));
}

TEST_CASE("Auto takes a qualified fallback where the host has no mesh tier", "[graphics][mesh]")
{
    CHECK(Is(SelectMeshRoute(MeshRouteRequest::Auto, kNoTier, kFallbackOnly), MeshRoute::Fallback,
             MeshRouteReason::None));
    CHECK(Is(SelectMeshRoute(MeshRouteRequest::Auto, kNoTier, kBoth), MeshRoute::Fallback, MeshRouteReason::None));
}

TEST_CASE("Auto fails closed without a qualified fallback where the host has no mesh tier", "[graphics][mesh]")
{
    CHECK(Is(SelectMeshRoute(MeshRouteRequest::Auto, kNoTier, kNativeOnly), MeshRoute::Unsupported,
             MeshRouteReason::FallbackSemanticUnsupported));
    CHECK(Is(SelectMeshRoute(MeshRouteRequest::Auto, kNoTier, kNeither), MeshRoute::Unsupported,
             MeshRouteReason::FallbackSemanticUnsupported));
}

TEST_CASE("Auto falls back where the native translation fails on a mesh-tier host (section 8)", "[graphics][mesh]")
{
    CHECK(
        Is(SelectMeshRoute(MeshRouteRequest::Auto, kTier1, kFallbackOnly), MeshRoute::Fallback, MeshRouteReason::None));
    CHECK(Is(SelectMeshRoute(MeshRouteRequest::Auto, kTier1, kNeither), MeshRoute::Unsupported,
             MeshRouteReason::NativeTranslationUnavailable));
}

TEST_CASE("Forcing the fallback uses it on any host only when qualified", "[graphics][mesh]")
{
    for (const auto& capability : {kTier1, kNoTier, kQueryFailed})
    {
        CHECK(Is(SelectMeshRoute(MeshRouteRequest::ForceFallback, capability, kFallbackOnly), MeshRoute::Fallback,
                 MeshRouteReason::None));
        CHECK(Is(SelectMeshRoute(MeshRouteRequest::ForceFallback, capability, kNativeOnly), MeshRoute::Unsupported,
                 MeshRouteReason::FallbackSemanticUnsupported));
    }
}

TEST_CASE("Forcing native fails clearly where the host has no mesh tier", "[graphics][mesh]")
{
    CHECK(Is(SelectMeshRoute(MeshRouteRequest::ForceNative, kNoTier, kBoth), MeshRoute::Unsupported,
             MeshRouteReason::MeshTierUnavailable));
    CHECK(Is(SelectMeshRoute(MeshRouteRequest::ForceNative, kQueryFailed, kBoth), MeshRoute::Unsupported,
             MeshRouteReason::FeatureQueryFailed));
    CHECK(Is(SelectMeshRoute(MeshRouteRequest::ForceNative, kTier1, kFallbackOnly), MeshRoute::Unsupported,
             MeshRouteReason::NativeTranslationUnavailable));
    CHECK(Is(SelectMeshRoute(MeshRouteRequest::ForceNative, kTier1, kNativeOnly), MeshRoute::Native,
             MeshRouteReason::None));
}

TEST_CASE("A failed feature query counts as no native support", "[graphics][mesh]")
{
    CHECK(Is(SelectMeshRoute(MeshRouteRequest::Auto, kQueryFailed, kBoth), MeshRoute::Fallback, MeshRouteReason::None));
    CHECK(Is(SelectMeshRoute(MeshRouteRequest::Auto, kQueryFailed, kNativeOnly), MeshRoute::Unsupported,
             MeshRouteReason::FallbackSemanticUnsupported));
    // A null device is a failed query.
    const MeshCapability none = QueryMeshCapability(nullptr);
    CHECK_FALSE(none.QuerySucceeded);
    CHECK(none.MeshShaderTier == 0);
}

TEST_CASE("Each refusal reason has the design's diagnostic name", "[graphics][mesh]")
{
    CHECK(MeshRouteReasonName(MeshRouteReason::FeatureQueryFailed) == "feature query failed");
    CHECK(MeshRouteReasonName(MeshRouteReason::MeshTierUnavailable) == "mesh tier unavailable");
    CHECK(MeshRouteReasonName(MeshRouteReason::NativeTranslationUnavailable) ==
          "native shader translation unavailable");
    CHECK(MeshRouteReasonName(MeshRouteReason::FallbackSemanticUnsupported) == "fallback semantic unsupported");
}
