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
    /// Any rotation can be written as (at least) two sets of angles, such as (0, 120, 0) and (180, 60, 180). This returns the one with the least pitch and roll.
    ///
    /// At a yaw of 90 or -90 degrees the pitch and roll turn around the same axis, so only their sum or difference is known. All of it is then returned as pitch.
    /// quat::toEuler does not handle that, and is several degrees off close to it.
    /// </summary>
    [[nodiscard]] inline vec3 toEditableAngles(quat const& rotation) noexcept
    {
        const float x = rotation.x();
        const float y = rotation.y();
        const float z = rotation.z();
        const float w = rotation.w();

        // The rotation matrix (row, column) is roll * yaw * pitch.
        const float m00 = 1.0f - (2.0f * ((y * y) + (z * z)));
        const float m10 = 2.0f * ((x * y) + (w * z));
        const float m20 = 2.0f * ((x * z) - (w * y));
        const float cosYaw = std::hypot(m00, m10);

        float pitch = 0.0f;
        float yaw = std::atan2(-m20, cosYaw);
        float roll = 0.0f;

        if (cosYaw > 0.0003f)
        {
            pitch = std::atan2(2.0f * ((y * z) + (w * x)), 1.0f - (2.0f * ((x * x) + (y * y))));
            roll = std::atan2(m10, m00);

            const auto turnAround = [](float angle) { return (angle > 0.0f) ? (angle - constants::pi) : (angle + constants::pi); };
            const float otherPitch = turnAround(pitch);
            const float otherRoll = turnAround(roll);

            if ((std::abs(otherPitch) + std::abs(otherRoll) + 0.001f) < (std::abs(pitch) + std::abs(roll)))
            {
                pitch = otherPitch;
                yaw = ((yaw < 0.0f) ? -constants::pi : constants::pi) - yaw;
                roll = otherRoll;
            }
        }
        else
        {
            pitch = std::atan2(-2.0f * ((y * z) - (w * x)), 1.0f - (2.0f * ((x * x) + (z * z))));
        }

        // So that rounding errors are not shown as -0
        const auto toDegrees = [](float angle)
            {
                const float degrees = radiansToDegrees(angle);
                return (std::abs(degrees) < 0.0005f) ? 0.0f : degrees;
            };

        return vec3{ toDegrees(pitch), toDegrees(yaw), toDegrees(roll) };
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
