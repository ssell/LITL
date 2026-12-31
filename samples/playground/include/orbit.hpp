#ifndef LITL_SAMPLES_PLAYGROUND_ORBIT_H__
#define LITL_SAMPLES_PLAYGROUND_ORBIT_H__

#include <cmath>

#include "litl-ecs/describeComponent.hpp"
#include "litl-engine/ecs/common.hpp"

namespace litl::samples
{
    /// <summary>
    /// Moves an entity in a horizontal circle.
    /// </summary>
    struct Orbit
    {
        vec3 center{ 0.0f, 0.0f, 0.0f };
        float radius{ 1.0f };
        float speed{ 1.0f };                // Radians per second
        float angle{ 0.0f };                // Current position on the circle in radians. Changed by OrbitSystem.

        [[nodiscard]] vec3 getPosition() const noexcept
        {
            return center + vec3{ std::cos(angle) * radius, 0.0f, std::sin(angle) * radius };
        }
    };

    /// <summary>
    /// The only gameplay in the playground. Does not define RunsInEditMode, so nothing moves while the scene is being edited.
    /// </summary>
    struct OrbitSystem final
    {
        void setup(ServiceProvider& services) {}
        void prepare() {}

        void update(SystemData const& data, Entity entity, Transform& transform, Orbit& orbit)
        {
            constexpr float fullCircle = 6.283185307f;

            orbit.angle = std::fmod(orbit.angle + (orbit.speed * data.deltaTime), fullCircle);
            transform.setPosition(orbit.getPosition());
        }
    };
}

LITL_DESCRIBE_COMPONENT(litl::samples::Orbit,
    LITL_FIELD(center, { .unit = "m" }),
    LITL_FIELD(radius, { .min = 0.0f, .unit = "m" }),
    LITL_FIELD(speed, { .unit = "rad/s" }),
    LITL_FIELD(angle, { .unit = "rad" }));

#endif
