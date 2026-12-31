#ifndef LITL_MATH_QUAT_H__
#define LITL_MATH_QUAT_H__

#include <cassert>
#include <cmath>
#include <format>
#include <string>
#include <type_traits>

#include "litl-core/api.hpp"
#include "litl-core/math/glm.hpp"
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>

#include "litl-core/math/common.hpp"
#include "litl-core/types.hpp"
#include "litl-core/math/types/vec3.hpp"

namespace litl
{
    struct mat3;
    struct mat4;

    struct quat
    {
        constexpr quat() noexcept {}
        constexpr explicit quat(glm::quat const& other) noexcept : value(other) {}
        constexpr quat(float w, float x, float y, float z) noexcept : value(w, x, y, z) {}
        LITL_API explicit quat(mat3 const& matrix) noexcept;
        LITL_API explicit quat(mat4 const& matrix) noexcept;

        // ---------------------------------------------------------------------------------
        // Equality
        // ---------------------------------------------------------------------------------

        [[nodiscard]] constexpr bool operator==(quat const& other) const noexcept
        {
            return fequals(value.x, other.value.x) && fequals(value.y, other.value.y) && fequals(value.z, other.value.z) && fequals(value.w, other.value.w);
        }

        [[nodiscard]] constexpr bool operator==(glm::quat const& other) const noexcept
        {
            return fequals(value.x, other.x) && fequals(value.y, other.y) && fequals(value.z, other.z) && fequals(value.w, other.w);
        }

        // ---------------------------------------------------------------------------------
        // Negation
        // ---------------------------------------------------------------------------------

        [[nodiscard]] constexpr quat operator-() const noexcept
        {
            return quat{ -value };
        }

        // ---------------------------------------------------------------------------------
        // Multiplication
        // ---------------------------------------------------------------------------------

        [[nodiscard]] constexpr quat operator*(quat const& other) const noexcept
        {
            return quat{ value * other.value };
        }

        [[nodiscard]] vec3 operator*(vec3 const& v) const noexcept
        {
            return vec3{ value * v.data() };
        }

        [[nodiscard]] quat operator*(float scalar) const noexcept
        {
            return quat{ value * scalar };
        }

        constexpr quat& operator*=(quat const& other) noexcept
        {
            value = value * other.value;
            return *this;
        }

        constexpr quat& operator*=(float scalar) noexcept
        {
            value = value * scalar;
            return *this;
        }

        [[nodiscard]] vec3 rotate(vec3 const& v) const noexcept
        {
            return (*this * v);
        }

        // ---------------------------------------------------------------------------------
        // Accessors
        // ---------------------------------------------------------------------------------

        [[nodiscard]] constexpr float& x() noexcept
        {
            return value.x;
        }

        [[nodiscard]] constexpr float const& x() const noexcept
        {
            return value.x;
        }

        [[nodiscard]] constexpr float& y() noexcept
        {
            return value.y;
        }

        [[nodiscard]] constexpr float const& y() const noexcept
        {
            return value.y;
        }

        [[nodiscard]] constexpr float& z() noexcept
        {
            return value.z;
        }

        [[nodiscard]] constexpr float const& z() const noexcept
        {
            return value.z;
        }

        [[nodiscard]] constexpr float& w() noexcept
        {
            return value.w;
        }

        [[nodiscard]] constexpr float const& w() const noexcept
        {
            return value.w;
        }

        // ---------------------------------------------------------------------------------
        // Factory
        // ---------------------------------------------------------------------------------

        [[nodiscard]] static constexpr quat fromAxisAngle(vec3 const& axis, float angle) noexcept
        {
            return quat{ glm::angleAxis(angle, axis.data()) };
        }

        /// <summary>
        /// Creates a quaternion representation of the specified rotation in euler angles which are expected to be in degrees.
        /// Note the ordering of pitch-yaw-roll as opposed to some standards which use yaw-pitch-roll. The ordering present here
        /// is the order in which the euler angles are applied.
        /// </summary>
        [[nodiscard]] static constexpr quat fromEuler(float pitch, float yaw, float roll) noexcept
        {
            return quat{ glm::vec3{ degreesToRadians(pitch), degreesToRadians(yaw), degreesToRadians(roll) } };
        }

        /// <summary>
        /// Creates a quaternion representation of the specified rotation in euler angles which are expected to be in degrees.
        /// Note the ordering of pitch-yaw-roll as opposed to some standards which use yaw-pitch-roll. The ordering present here
        /// is the order in which the euler angles are applied.
        /// </summary>
        [[nodiscard]] static constexpr quat fromEuler(vec3 pitchYawRoll) noexcept
        {
            return quat{ glm::vec3{ degreesToRadians(pitchYawRoll.x()), degreesToRadians(pitchYawRoll.y()), degreesToRadians(pitchYawRoll.z()) } };
        }

        [[nodiscard]] static constexpr quat lookRotation(vec3 const& forward, vec3 const& up) noexcept
        {
            return quat{ glm::quatLookAt(forward.data(), up.data()) };
        }

        [[nodiscard]] static constexpr quat identity() noexcept
        {
            return quat{ 1.0f, 0.0f, 0.0f, 0.0f };
        }

        [[nodiscard]] static constexpr quat fromVector(vec3 const& from, vec3 const& to) noexcept
        {
            return quat{ glm::rotation(from.data(), to.data()) };
        }

        [[nodiscard]] static constexpr quat fromAngleX(float angle) noexcept
        {
            return quat{ glm::angleAxis(angle, glm::vec3{ 1.0f, 0.0f, 0.0f }) };
        }

        [[nodiscard]] static constexpr quat fromAngleY(float angle) noexcept
        {
            return quat{ glm::angleAxis(angle, glm::vec3{ 0.0f, 1.0f, 0.0f }) };
        }

        [[nodiscard]] static constexpr quat fromAngleZ(float angle) noexcept
        {
            return quat{ glm::angleAxis(angle, glm::vec3{ 0.0f, 0.0f, 1.0f }) };
        }

        // ---------------------------------------------------------------------------------
        // Utility
        // ---------------------------------------------------------------------------------

        [[nodiscard]] constexpr bool isIdentity() const noexcept
        {
            return isOne(value.w) && isZero(value.x) && isZero(value.y) && isZero(value.z);
        }

        [[nodiscard]] constexpr quat getInverse() const noexcept
        {
            return quat{ glm::inverse(value) };
        }

        constexpr void inverse() noexcept
        {
            value = glm::inverse(value);
        }

        [[nodiscard]] constexpr quat getConjugate() const noexcept
        {
            return quat{ glm::conjugate(value) };
        }

        constexpr void conjugate() noexcept
        {
            value = glm::conjugate(value);
        }

        [[nodiscard]] constexpr quat getNormalized() const noexcept
        {
            return quat{ glm::normalize(value) };
        }

        constexpr void normalize() noexcept
        {
            value = { 1.0f, 0.0f, 0.0f, 0.0f };
        }

        [[nodiscard]] constexpr float length() const noexcept
        {
            return glm::length(value);
        }

        [[nodiscard]] constexpr float lengthSquared() const noexcept
        {
            return (value.x * value.x) + (value.y * value.y) + (value.z * value.z) + (value.w * value.w);
        }

        [[nodiscard]] constexpr float dot(quat const& other) const noexcept
        {
            return glm::dot(value, other.value);
        }

        [[nodiscard]] constexpr quat lerp(quat const& other, float t) const noexcept
        {
            return quat{ glm::lerp(value, other.value, t) };
        }

        [[nodiscard]] constexpr quat slerp(quat const& other, float t) const noexcept
        {
            return quat{ glm::slerp(value, other.value, t) };
        }

        [[nodiscard]] constexpr vec3 axis() const noexcept
        {
            return vec3{ glm::axis(value) };
        }

        [[nodiscard]] constexpr float angle() const noexcept
        {
            return glm::angle(value);
        }

        [[nodiscard]] constexpr vec3 forward() const noexcept
        {
            return vec3{ glm::normalize(value * glm::vec3(0.0f, 0.0f, 1.0f)) };
        }

        [[nodiscard]] constexpr vec3 right() const noexcept
        {
            return vec3{ glm::normalize(value * glm::vec3(1.0f, 0.0f, 0.0f)) };
        }

        [[nodiscard]] constexpr vec3 up() const noexcept
        {
            return vec3{ glm::normalize(value * glm::vec3(0.0f, 1.0f, 0.0f)) };
        }

        [[nodiscard]] constexpr float angleBetween(quat const& other) const noexcept
        {
            float cosTheta = dot(other);
            return 2.0f * glm::acos(glm::min(glm::abs(cosTheta), 1.0f));
        }

        [[nodiscard]] LITL_API mat3 toMat3() const noexcept;
        [[nodiscard]] LITL_API mat4 toMat4() const noexcept;

        /// <summary>
        /// Returns the euler angle (pitch-yaw-roll) representation of this quaternion. Returned angles are in degrees.
        /// Using them with fromEuler results in the same rotation, but they are not always the angles that the quaternion was created from.
        /// 
        /// The yaw is always on the range [-90, 90]. A yaw of 120 is returned as (180, 60, 180), which is the same rotation.
        /// 
        /// At a yaw of 90 or -90 the pitch and roll turn around the same axis (gimbal lock), so only their combined angle is known.
        /// All of it is then returned as the pitch, and the roll is 0.
        /// </summary>
        [[nodiscard]] vec3 toEuler() const noexcept
        {
            const float w = value.w;
            const float x = value.x;
            const float y = value.y;
            const float z = value.z;

            // Elements (row, column) of the rotation matrix, which is roll * yaw * pitch.
            const float m00 = (w * w) + (x * x) - (y * y) - (z * z);
            const float m10 = 2.0f * ((x * y) + (w * z));
            const float m20 = 2.0f * ((x * z) - (w * y));

            // Not from the asin of m20, as that is not precise close to 90 degrees.
            const float cosYaw = std::hypot(m00, m10);
            const float yaw = std::atan2(-m20, cosYaw);

            // Close to gimbal lock, all that remains of the elements used for the pitch and roll are rounding errors.
            // The matrix elements are scaled by the squared length, which is only 1 if the quaternion is normalized.
            constexpr float gimbalLockThreshold = 0.0003f;

            if (cosYaw <= (gimbalLockThreshold * glm::dot(value, value)))
            {
                const float m11 = (w * w) - (x * x) + (y * y) - (z * z);
                const float m12 = 2.0f * ((y * z) - (w * x));

                return vec3{ radiansToDegrees(std::atan2(-m12, m11)), radiansToDegrees(yaw), 0.0f };
            }

            const float m21 = 2.0f * ((y * z) + (w * x));
            const float m22 = (w * w) - (x * x) - (y * y) + (z * z);

            return vec3{ radiansToDegrees(std::atan2(m21, m22)), radiansToDegrees(yaw), radiansToDegrees(std::atan2(m10, m00)) };
        }

        /// <summary>
        /// Returns the yaw euler angle of this quaternion, in degrees. Yaw is the rotation on the y-axis (left/right). See toEuler.
        /// </summary>
        [[nodiscard]] float yaw() const noexcept
        {
            return toEuler().y();
        }

        /// <summary>
        /// Returns the pitch euler angle of this quaternion, in degrees. Pitch is the rotation on the x-axis (up/down). See toEuler.
        /// </summary>
        [[nodiscard]] float pitch() const noexcept
        {
            return toEuler().x();
        }

        /// <summary>
        /// Returns the roll euler angle of this quaternion, in degrees. Roll is the rotation on the z-axis (tilt). See toEuler.
        /// </summary>
        [[nodiscard]] float roll() const noexcept
        {
            return toEuler().z();
        }

        std::string toString() const noexcept
        {
            return std::format("({:.3f},{:.3f},{:.3f},{:.3f})", value.w, value.x, value.y, value.z);
        }

        // ---------------------------------------------------------------------------------
        // Access
        // ---------------------------------------------------------------------------------

        [[nodiscard]] constexpr glm::quat& data() noexcept
        {
            return value;
        }

        [[nodiscard]] constexpr glm::quat const& data() const noexcept
        {
            return value;
        }

        [[nodiscard]] constexpr float* dataPtr() noexcept
        {
            return glm::value_ptr(value);
        }

        [[nodiscard]] constexpr float const* dataPtr() const noexcept
        {
            return glm::value_ptr(value);
        }

    private:

        glm::quat value{ 1.0f, 0.0f, 0.0f, 0.0f };
    };

    static_assert(std::is_nothrow_copy_constructible_v<quat>);
    static_assert(std::is_nothrow_move_constructible_v<quat>);
    static_assert(std::is_nothrow_copy_assignable_v<quat>);
    static_assert(std::is_nothrow_move_assignable_v<quat>);
    static_assert(std::is_trivially_copyable_v<quat>);
}

LITL_REGISTER_TYPE_NAME(litl::quat)

#endif