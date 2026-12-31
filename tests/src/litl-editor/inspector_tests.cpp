#include <algorithm>
#include <cmath>

#include "tests.hpp"
#include "litl-editor/displayColor.hpp"
#include "litl-editor/rotationAngles.hpp"

using namespace litl;
using namespace litl::editor;

namespace
{
    /// <summary>
    /// The angle between two rotations, in degrees. Does not use acos, which is not precise for small angles.
    /// </summary>
    [[nodiscard]] float angleBetween(quat const& a, quat const& b) noexcept
    {
        const float sign = (((a.x() * b.x()) + (a.y() * b.y()) + (a.z() * b.z()) + (a.w() * b.w())) < 0.0f) ? -1.0f : 1.0f;
        const float x = a.x() - (sign * b.x());
        const float y = a.y() - (sign * b.y());
        const float z = a.z() - (sign * b.z());
        const float w = a.w() - (sign * b.w());

        return radiansToDegrees(4.0f * std::asin((std::min)(std::sqrt((x * x) + (y * y) + (z * z) + (w * w)) * 0.5f, 1.0f)));
    }

    [[nodiscard]] bool isSame(vec3 const& a, vec3 const& b, float tolerance = 0.0f) noexcept
    {
        return (std::abs(a.x() - b.x()) <= tolerance) && (std::abs(a.y() - b.y()) <= tolerance) && (std::abs(a.z() - b.z()) <= tolerance);
    }
}

namespace litl::tests
{
    LITL_TEST_CASE("Angles describe the same rotation", "[editor::inspector]")
    {
        float highestError = 0.0f;

        for (const float yaw : { 0.0f, 30.0f, 89.0f, 89.9f, 89.99f, 90.0f, 90.01f, 91.0f, 120.0f, 180.0f, -45.0f, -89.99f, -90.0f, -90.01f, -150.0f })
        {
            for (float pitch = -180.0f; pitch <= 180.0f; pitch += 15.0f)
            {
                for (float roll = -180.0f; roll <= 180.0f; roll += 15.0f)
                {
                    const quat rotation = quat::fromEuler(pitch, yaw, roll);
                    highestError = (std::max)(highestError, angleBetween(rotation, quat::fromEuler(toEditableAngles(rotation))));
                }
            }
        }

        REQUIRE(highestError < 0.05f);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Angles use the least pitch and roll", "[editor::inspector]")
    {
        for (const vec3 angles : { vec3{ 0.0f, 0.0f, 0.0f }, vec3{ 0.0f, 90.0f, 0.0f }, vec3{ 0.0f, -90.0f, 0.0f }, vec3{ 0.0f, 120.0f, 0.0f }, vec3{ 0.0f, -170.0f, 0.0f },
            vec3{ 35.0f, 50.0f, 0.0f }, vec3{ 10.0f, 20.0f, 30.0f }, vec3{ -20.0f, 135.0f, 15.0f } })
        {
            REQUIRE(isSame(toEditableAngles(quat::fromEuler(angles)), angles, 0.05f));
        }
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Angles do not jump while they are edited", "[editor::inspector]")
    {
        RotationAngles angles{};
        quat rotation = quat::fromEuler(20.0f, 0.0f, 10.0f);
        vec3 expected = angles.get(rotation);

        // Twice all the way around, which includes the yaws at which the calculated angles jump.
        for (int i = 0; i < 1440; ++i)
        {
            expected.y() += 0.5f;
            rotation = quat::fromEuler(expected);
            angles.set(expected, rotation);

            REQUIRE(isSame(angles.get(rotation), expected));
        }

        REQUIRE(expected.y() > 719.0f);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Angles follow a rotation that is changed elsewhere", "[editor::inspector]")
    {
        RotationAngles angles{};
        angles.set(vec3{ 0.0f, 400.0f, 0.0f }, quat::fromEuler(0.0f, 400.0f, 0.0f));

        REQUIRE(isSame(angles.get(quat::fromEuler(0.0f, 400.0f, 0.0f)), vec3{ 0.0f, 400.0f, 0.0f }));
        REQUIRE(isSame(angles.get(quat::fromEuler(5.0f, 0.0f, 0.0f)), vec3{ 5.0f, 0.0f, 0.0f }, 0.01f));

        // Also if it is only a little, as it would add up.
        REQUIRE(isSame(angles.get(quat::fromEuler(5.01f, 0.0f, 0.0f)), vec3{ 5.01f, 0.0f, 0.0f }, 0.002f));
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Colors are shown as sRGB", "[editor::inspector]")
    {
        const color stored{ 0.5f, 0.001f, 4.0f, 0.25f };
        const DisplayColor shown = toDisplayColor(stored);

        REQUIRE(std::abs(shown[0] - 0.7354f) < 0.001f);
        REQUIRE(shown[2] > 1.0f);                       // Brighter than white
        REQUIRE(shown[3] == 0.25f);

        for (const float value : { 0.0f, 0.001f, 0.0031f, 0.0032f, 0.2f, 1.0f, 8.0f })
        {
            REQUIRE(std::abs(displayToLinear(linearToDisplay(value)) - value) < (0.0001f * (1.0f + value)));
        }

        // Only what was edited is changed
        color edited = stored;
        DisplayColor after = shown;
        after[0] = 1.0f;
        applyDisplayColor(shown, after, edited);

        REQUIRE(std::abs(edited.r() - 1.0f) < 0.0001f);
        REQUIRE(edited.g() == stored.g());
        REQUIRE(edited.b() == stored.b());
        REQUIRE(edited.a() == stored.a());
    } LITL_END_TEST_CASE
}
