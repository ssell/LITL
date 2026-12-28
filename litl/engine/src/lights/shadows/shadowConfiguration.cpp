#include "litl-core/math/common.hpp"
#include "litl-core/logging/logging.hpp"
#include "litl-engine/lights/shadows/shadowConfiguration.hpp"

namespace litl
{
    void ShadowConfiguration::sanitize() noexcept
    {
        if (!between(resolution, MinResolution, MaxResolution))
        {
            logWarning("Shadow settings 'resolution' is outside of acceptable range of [", MinResolution, ", ", MaxResolution, "]. Clamping.");
            resolution = clamp(resolution, MinResolution, MaxResolution);
        }

        if (!between(directionalLayers, MinDirectionalLayers, MaxDirectionalLayers))
        {
            logWarning("Shadow settings 'directionalLayers' is outside of acceptable range of [", MinDirectionalLayers, ", ", MaxDirectionalLayers, "]. Clamping.");
            directionalLayers = clamp(directionalLayers, MinDirectionalLayers, MaxDirectionalLayers);
        }

        if (!between(pointResolution, MinPointResolution, MaxPointResolution))
        {
            logWarning("Shadow settings 'pointResolution' is outside of acceptable range of [", MinPointResolution, ", ", MaxPointResolution, "]. Clamping.");
            pointResolution = clamp(pointResolution, MinPointResolution, MaxPointResolution);
        }

        if (maxShadowedPointLights > constants::MaxShadowedPointLights)
        {
            logWarning("Shadow settings 'maxShadowedPointLights' is outside of acceptable range of [0, ", constants::MaxShadowedPointLights, "]. Clamping.");
            maxShadowedPointLights = constants::MaxShadowedPointLights;
        }

        if (!between(directionalShadowDistance, MinDirectionalShadowDistance, MaxDirectionalShadowDistance))
        {
            logWarning("Shadow settings 'directionalShadowDistance' is outside of acceptable range of [", MinDirectionalShadowDistance, ", ", MaxDirectionalShadowDistance, "]. Clamping.");
            directionalShadowDistance = clamp(directionalShadowDistance, MinDirectionalShadowDistance, MaxDirectionalShadowDistance);
        }

        if (!between(directionalCasterPullback, MinDirectionalCasterPullback, MaxDirectionalCasterPullback))
        {
            logWarning("Shadow settings 'directionalCasterPullback' is outside of acceptable range of [", MinDirectionalCasterPullback, ", ", MaxDirectionalCasterPullback, "]. Clamping.");
            directionalCasterPullback = clamp(directionalCasterPullback, MinDirectionalCasterPullback, MaxDirectionalCasterPullback);
        }

        if (!between(cascadeSplitLambda, MinCascadeSplitLambda, MaxCascadeSplitLambsa))
        {
            logWarning("Shadow settings 'cascadeSplitLambda' is outside of acceptable range of [", MinCascadeSplitLambda, ", ", MaxCascadeSplitLambsa, "]. Clamping.");
            cascadeSplitLambda = clamp(cascadeSplitLambda, MinCascadeSplitLambda, MaxCascadeSplitLambsa);
        }
    }
}