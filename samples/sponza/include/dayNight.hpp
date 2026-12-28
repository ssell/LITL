#ifndef LITL_SAMPLES_DAY_NIGHT_H__
#define LITL_SAMPLES_DAY_NIGHT_H__

#include <atomic>
#include <cmath>

#include "litl-ecs/register.hpp"
#include "litl-engine/ecs/common.hpp"
#include "litl-engine/lights/directional/directionalLight.hpp"
#include "litl-engine/lights/point/pointLight.hpp"

namespace litl::samples
{
    /// <summary>
    /// Is it night? Set by a key callback, which runs before the systems below. So everything changes in the same frame.
    /// </summary>
    inline constinit std::atomic<bool> IsNight{ false };

    /// <summary>
    /// Makes a directional light the sun during the day, and the moon at night.
    /// </summary>
    struct SunMoon
    {
        float dayLux{ DirectionalLight::DaylightLux };
        float nightLux{ 0.25f };                                // Full moon
    };

    struct SunMoonSystem final
    {
        void setup(ServiceProvider& services) {}
        void prepare() {}

        void update(SystemData const& data, Entity entity, DirectionalLight& light, SunMoon const& sunMoon)
        {
            light.intensity = IsNight ? sunMoon.nightLux : sunMoon.dayLux;
        }
    };

    /// <summary>
    /// A small light that drifts around its home. Only there at night.
    /// </summary>
    struct Firefly
    {
        vec3 home{ vec3::zero() };
        float phase{ 0.0f };                                    // Different for each one, so that they do not move in step
        float intensity{ 1.0f };                                // Candela
    };

    struct FireflySystem final
    {
        static constexpr float HiddenHeight = -1000.0f;         // During the day they wait far below the scene
        static constexpr float DriftDistance = 0.4f;

        void setup(ServiceProvider& services) {}
        void prepare() {}

        void update(SystemData const& data, Entity entity, Transform& transform, PointLight& light, Firefly const& firefly)
        {
            if (!IsNight)
            {
                if (light.intensity > 0.0f)
                {
                    light.intensity = 0.0f;                     // Lights without intensity are skipped by the engine
                    transform.setPosition(vec3{ firefly.home.x(), HiddenHeight, firefly.home.z() });
                }

                return;
            }

            const float time = data.elapsedTime + firefly.phase;

            light.intensity = firefly.intensity;
            transform.setPosition(firefly.home + (vec3{ std::sin(time * 0.7f), std::sin(time * 1.1f), std::cos(time * 0.9f) } * DriftDistance));
        }
    };
}

LITL_REGISTER_COMPONENT(litl::samples::SunMoon);
LITL_REGISTER_COMPONENT(litl::samples::Firefly);

#endif
