#ifndef LITL_EDITOR_ROTATION_ANGLES_H__
#define LITL_EDITOR_ROTATION_ANGLES_H__

#include <cmath>
#include <optional>

#include "litl-core/math/types/quat.hpp"
#include "litl-core/math/types/vec3.hpp"

namespace litl::editor
{
    /// <summary>
    /// Returns pitch, yaw, and roll in degrees, for use with quat::fromEuler.
    ///
    /// Any rotation can be written as (at least) two sets of angles, such as (0, 120, 0) and (180, 60, 180).
    /// This returns the one with the least pitch and roll, whereas quat::toEuler returns the one with the least yaw.
    /// </summary>
    [[nodiscard]] inline vec3 toEditableAngles(quat const& rotation) noexcept
    {
        const auto turnAround = [](float angle) { return (angle > 0.0f) ? (angle - 180.0f) : (angle + 180.0f); };

        const vec3 angles = rotation.toEuler();
        const vec3 other{ turnAround(angles.x()), ((angles.y() < 0.0f) ? -180.0f : 180.0f) - angles.y(), turnAround(angles.z()) };

        const auto getPitchAndRoll = [](vec3 const& v) { return std::abs(v.x()) + std::abs(v.z()); };
        const vec3 result = ((getPitchAndRoll(other) + 0.05f) < getPitchAndRoll(angles)) ? other : angles;

        // So that rounding errors are not shown as -0
        const auto clean = [](float angle) { return (std::abs(angle) < 0.0005f) ? 0.0f : angle; };

        return vec3{ clean(result.x()), clean(result.y()), clean(result.z()) };
    }

    /// <summary>
    /// The angles that are shown for a rotation. Remembers what was entered, as the same rotation can be written as different angles.
    /// Otherwise the numbers would change while they are being edited, such as the yaw going back down after it reaches 90 degrees.
    /// </summary>
    class RotationAngles final
    {
    public:

        /// <summary>
        /// Returns the angles in degrees. These are only calculated again if the rotation is not the one that they were last used for.
        /// </summary>
        [[nodiscard]] vec3 get(quat const& rotation) noexcept
        {
            if (!m_rotation.has_value() || !isSame(*m_rotation, rotation))
            {
                m_rotation = rotation;
                m_angles = toEditableAngles(rotation);
            }

            return m_angles;
        }

        /// <param name="angles">The angles that were entered, in degrees.</param>
        /// <param name="rotation">What the rotation is now. Can differ from fromEuler(angles) if its setter changes it, such as by normalizing it.</param>
        void set(vec3 const& angles, quat const& rotation) noexcept
        {
            m_angles = angles;
            m_rotation = rotation;
        }

    private:

        /// <summary>
        /// Exact, unlike the comparison of quat. Otherwise something that rotates very slowly would not be noticed.
        /// </summary>
        [[nodiscard]] static bool isSame(quat const& a, quat const& b) noexcept
        {
            return (a.x() == b.x()) && (a.y() == b.y()) && (a.z() == b.z()) && (a.w() == b.w());
        }

        std::optional<quat> m_rotation{};
        vec3 m_angles{ 0.0f, 0.0f, 0.0f };
    };
}

#endif
