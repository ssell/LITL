#include <array>
#include <cmath>
#include <limits>
#include <span>
#include <string>
#include <vector>

#include <catch2/catch_approx.hpp>

#include "tests.hpp"
#include "litl-engine/cameras/cameraManager.hpp"
#include "litl-engine/cameras/cameraSettings.hpp"
#include "litl-engine/serialization/describedJson.hpp"

namespace litl::tests
{
    namespace
    {
        constexpr float NaN = std::numeric_limits<float>::quiet_NaN();
        constexpr float Infinity = std::numeric_limits<float>::infinity();
    }

    LITL_TEST_CASE("CameraSettings defaults match those of a Camera", "[engine::camera]")
    {
        const CameraDescriptor expected{};
        Camera camera{};
        applyCameraSettings(CameraSettings{}, camera);
        CameraDescriptor const& actual = camera.getDescriptor();

        REQUIRE(camera.getIsActive());
        REQUIRE(actual.projection == expected.projection);
        REQUIRE(actual.perspective.fieldOfViewY == expected.perspective.fieldOfViewY);
        REQUIRE(actual.zNear == expected.zNear);
        REQUIRE(actual.zFar == expected.zFar);
        REQUIRE(actual.clearColor == expected.clearColor);
        REQUIRE(actual.priority == expected.priority);
        REQUIRE(actual.shadows.enabled == expected.shadows.enabled);
        REQUIRE(actual.shadows.cascadeCount == expected.shadows.cascadeCount);
        REQUIRE_FALSE(actual.postProcess.has_value());
        REQUIRE(camera.getFeatures() == CameraFeatureFlagBits::None);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("CameraSettings are applied to a Camera", "[engine::camera]")
    {
        Camera camera{};
        CameraSettings settings{
            .enabled = false,
            .projection = CameraProjection::Orthographic,
            .fieldOfView = 90.0f,
            .orthographic = { .left = -1.0f, .right = 2.0f, .bottom = -3.0f, .top = 4.0f },
            .nearPlane = 0.5f,
            .farPlane = 50.0f,
            .viewport = { .offset = vec2{ 0.5f, 0.0f }, .extents = vec2{ 0.5f, 1.0f } },
            .clearColor = colors::White,
            .priority = 7u,
            .deferred = true,
            .taa = true,
            .shadows = { .enabled = true, .cascadeCount = 3u },
            .overridesPostProcess = true,
            .postProcess = { .ev100 = 3.0f }
        };

        applyCameraSettings(settings, camera);

        REQUIRE_FALSE(camera.getIsActive());
        REQUIRE(camera.getProjection() == CameraProjection::Orthographic);
        REQUIRE(camera.getFieldOfView() == Catch::Approx(degreesToRadians(90.0f)));
        REQUIRE(camera.getTanFovYHalf() == Catch::Approx(1.0f));
        REQUIRE(camera.getOrthographicBounds() == vec4{ -1.0f, 2.0f, -3.0f, 4.0f });
        REQUIRE(camera.getProjectionMatrix() == mat4::orthographic(-1.0f, 2.0f, -3.0f, 4.0f, 0.5f, 50.0f));
        REQUIRE(camera.getNear() == 0.5f);
        REQUIRE(camera.getFar() == 50.0f);
        REQUIRE(camera.getDescriptor().viewport.offset == vec2{ 0.5f, 0.0f });
        REQUIRE(camera.getClearColor() == colors::White);
        REQUIRE(camera.getCameraPriority() == 7u);
        REQUIRE(camera.getShadowsEnabled());
        REQUIRE(camera.getDescriptor().shadows.cascadeCount == 3u);
        REQUIRE(camera.getFeatures() == (CameraFeatureFlagBits::Deferred | CameraFeatureFlagBits::Taa));
        REQUIRE(camera.getPostProcessSettings()->ev100 == 3.0f);

        // Everything can also be turned off again.
        applyCameraSettings(CameraSettings{}, camera);
        REQUIRE(camera.getIsActive());
        REQUIRE(camera.getFeatures() == CameraFeatureFlagBits::None);
        REQUIRE_FALSE(camera.getPostProcessSettings().has_value());
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("CameraSettings::sanitize", "[engine::camera]")
    {
        // Whatever a file contains, the camera has to end up with a projection that can be used.
        for (const float bad : { NaN, Infinity, -Infinity, 0.0f, -5.0f, 1.0e30f })
        {
            INFO(bad);

            CameraSettings settings{
                .projection = static_cast<CameraProjection>(9u),
                .fieldOfView = bad,
                .orthographic = { .left = bad, .right = bad, .bottom = bad, .top = bad },
                .nearPlane = bad,
                .farPlane = bad,
                .viewport = { .offset = vec2{ bad, bad }, .extents = vec2{ bad, bad } },
                .clearColor = color{ bad, 0.0f, 0.0f, 1.0f },
                .shadows = { .cascadeCount = 0u },
                .postProcess = { .ev100 = bad }
            };

            settings.sanitize();

            REQUIRE(settings.projection == CameraProjection::Perspective);
            REQUIRE(between(settings.fieldOfView, CameraSettings::MinFieldOfView, CameraSettings::MaxFieldOfView));
            REQUIRE(settings.orthographic.left != settings.orthographic.right);
            REQUIRE(settings.orthographic.bottom != settings.orthographic.top);
            REQUIRE(settings.nearPlane >= CameraSettings::MinNearPlane);
            REQUIRE(settings.farPlane > settings.nearPlane);
            REQUIRE(std::isfinite(settings.farPlane));
            REQUIRE(settings.viewport.offset.x() >= 0.0f);
            REQUIRE(settings.viewport.extents.y() > 0.0f);
            REQUIRE((settings.viewport.offset.x() + settings.viewport.extents.x()) <= 1.0f);
            REQUIRE(std::isfinite(settings.clearColor.r()));
            REQUIRE(settings.shadows.cascadeCount == 1u);
            REQUIRE(std::isfinite(settings.postProcess.ev100));

            for (const auto projection : { CameraProjection::Perspective, CameraProjection::Orthographic })
            {
                settings.projection = projection;
                Camera camera{};
                applyCameraSettings(settings, camera);

                for (uint32_t i = 0u; i < 16u; ++i)
                {
                    REQUIRE(std::isfinite(camera.getProjectionMatrix().get(i / 4u, i % 4u)));
                }
            }
        }

        // Valid settings are left alone, including an image that is mirrored on purpose.
        CameraSettings mirrored{ .orthographic = { .left = 5.0f, .right = -5.0f, .bottom = -1.0f, .top = 1.0f }, .viewport = { .offset = vec2{ 0.5f, 0.5f }, .extents = vec2{ 0.5f, 0.5f } } };
        mirrored.sanitize();
        REQUIRE(mirrored.orthographic.left == 5.0f);
        REQUIRE(mirrored.orthographic.right == -5.0f);
        REQUIRE(mirrored.viewport.offset == vec2{ 0.5f, 0.5f });
        REQUIRE(mirrored.viewport.extents == vec2{ 0.5f, 0.5f });
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("CameraSettings to JSON and back", "[engine::camera]")
    {
        const CameraSettings original{
            .enabled = false,
            .isMainCamera = true,
            .projection = CameraProjection::Orthographic,
            .fieldOfView = 72.5f,
            .viewport = { .offset = vec2{ 0.25f, 0.5f }, .extents = vec2{ 0.75f, 0.5f } },
            .priority = 1000u,
            .ssao = true,
            .shadows = { .enabled = true, .cascadeCount = 2u },
            .overridesPostProcess = true,
            .postProcess = { .toneMapper = ToneMapper::KhronosNeutralPBR, .ev100 = 1.5f }
        };

        std::vector<std::string> problems{};
        const std::string json = writeDescribedJson(original, problems);

        CameraSettings read{};
        REQUIRE(readDescribedJson(read, json, problems));
        REQUIRE(problems.empty());

        REQUIRE_FALSE(read.enabled);
        REQUIRE(read.isMainCamera);
        REQUIRE(read.projection == CameraProjection::Orthographic);
        REQUIRE(read.fieldOfView == 72.5f);
        REQUIRE(read.viewport.extents == vec2{ 0.75f, 0.5f });
        REQUIRE(read.priority == 1000u);
        REQUIRE(read.ssao);
        REQUIRE(read.shadows.cascadeCount == 2u);
        REQUIRE(read.postProcess.toneMapper == ToneMapper::KhronosNeutralPBR);

        // Nothing is left out, as every field is part of the text.
        REQUIRE(writeDescribedJson(read, problems) == json);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Choose the main camera", "[engine::camera]")
    {
        const MainCameraCandidate low{ .entity = Entity{ 1u, 0u }, .camera = CameraHandle{ 1u, 1u }, .priority = 100u };
        const MainCameraCandidate high{ .entity = Entity{ 9u, 0u }, .camera = CameraHandle{ 2u, 1u }, .priority = 900u };
        const MainCameraCandidate alsoHigh{ .entity = Entity{ 5u, 3u }, .camera = CameraHandle{ 3u, 1u }, .priority = 900u };

        REQUIRE_FALSE(chooseMainCamera({}).isValid());
        REQUIRE(chooseMainCamera(std::array{ low }) == low.camera);
        REQUIRE(chooseMainCamera(std::array{ low, high }) == high.camera);
        REQUIRE(chooseMainCamera(std::array{ high, low }) == high.camera);

        // The order they are in does not matter.
        REQUIRE(chooseMainCamera(std::array{ low, high, alsoHigh }) == alsoHigh.camera);
        REQUIRE(chooseMainCamera(std::array{ alsoHigh, high, low }) == alsoHigh.camera);
    } LITL_END_TEST_CASE
}
