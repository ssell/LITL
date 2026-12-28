#include <cmath>
#include <limits>

#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "tests.hpp"
#include "litl-engine/config.hpp"
#include "litl-engine/objects/camera.hpp"
#include "litl-engine/lights/directional/directionalLight.hpp"
#include "litl-engine/render/postProcessSettings.hpp"

namespace litl::tests
{
    LITL_TEST_CASE("Exposure from EV100", "[engine::render::postProcessSettings]")
    {
        REQUIRE_THAT(exposureFromEV100(NeutralEV100), Catch::Matchers::WithinRel(1.0f, 1e-5f));
        REQUIRE_THAT(exposureFromEV100(0.0f), Catch::Matchers::WithinRel(1.0f / 1.2f, 1e-5f));

        // Every step up halves the exposure
        REQUIRE_THAT(exposureFromEV100(5.0f), Catch::Matchers::WithinRel(exposureFromEV100(4.0f) * 0.5f, 1e-5f));

        REQUIRE_THAT(exposureFromEV100(DefaultPostProcessNone.ev100), Catch::Matchers::WithinRel(1.0f, 1e-5f));

        // A white surface that faces the sun reflects lux / pi nits, which should be bright but not far above 1.
        const float sunlitWhite = DirectionalLight{}.intensity / constants::pi;

        for (const auto& settings : { DefaultPostProcessACES, DefaultPostProcessKhronos })
        {
            const float exposed = sunlitWhite * exposureFromEV100(settings.ev100);

            REQUIRE(exposed > 0.75f);
            REQUIRE(exposed < 1.5f);
        }
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("EV100 from a physical camera", "[engine::render::postProcessSettings]")
    {
        REQUIRE_THAT(ev100FromCamera(1.0f, 1.0f, 100.0f), Catch::Matchers::WithinAbs(0.0f, 1e-5f));             // The definition of EV100 0
        REQUIRE_THAT(ev100FromCamera(16.0f, 1.0f / 125.0f, 100.0f), Catch::Matchers::WithinAbs(14.966f, 1e-3f));   // Full sun
        REQUIRE_THAT(ev100FromCamera(16.0f, 1.0f / 125.0f, 200.0f), Catch::Matchers::WithinAbs(13.966f, 1e-3f));   // Twice as sensitive, for a scene half as bright

        REQUIRE(ev100FromCamera(0.0f, 1.0f, 100.0f) == NeutralEV100);
        REQUIRE(ev100FromCamera(1.0f, 0.0f, 100.0f) == NeutralEV100);
        REQUIRE(ev100FromCamera(1.0f, 1.0f, -100.0f) == NeutralEV100);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Sanitize keeps valid settings", "[engine::render::postProcessSettings]")
    {
        PostProcessSettings settings{
            .toneMapper = ToneMapper::ACES,
            .ev100 = 14.5f,
            .ssao = SsaoSettings{ .radius = 2.0f, .intensity = 0.0f },
            .bloom = BloomSettings{ .intensity = 0.0f, .radius = 1.0f },
            .vignette = VignetteSettings{ .intensity = 1.0f, .smoothness = 0.0f, .roundness = 0.25f },
            .debugView = DebugView::Normal
        };

        settings.sanitize();

        REQUIRE(settings.toneMapper == ToneMapper::ACES);
        REQUIRE(settings.ev100 == 14.5f);
        REQUIRE(settings.ssao.radius == 2.0f);
        REQUIRE(settings.ssao.intensity == 0.0f);
        REQUIRE(settings.bloom.intensity == 0.0f);
        REQUIRE(settings.bloom.radius == 1.0f);
        REQUIRE(settings.vignette.intensity == 1.0f);
        REQUIRE(settings.vignette.smoothness == 0.0f);
        REQUIRE(settings.vignette.roundness == 0.25f);
        REQUIRE(settings.debugView == DebugView::Normal);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Sanitize fixes invalid settings", "[engine::render::postProcessSettings]")
    {
        PostProcessSettings settings{
            .toneMapper = ToneMapper::Count,
            .ev100 = std::numeric_limits<float>::infinity(),
            .ssao = SsaoSettings{ .radius = 0.0f, .intensity = std::numeric_limits<float>::quiet_NaN() },
            .bloom = BloomSettings{ .intensity = 5.0f, .radius = std::numeric_limits<float>::quiet_NaN() },
            .vignette = VignetteSettings{ .intensity = -1.0f, .smoothness = 2.0f, .roundness = std::numeric_limits<float>::quiet_NaN() },
            .debugView = static_cast<DebugView>(1000u)
        };

        settings.sanitize();

        REQUIRE(settings.toneMapper == ToneMapper::None);
        REQUIRE(settings.ev100 == PostProcessSettings::MaxEV100);
        REQUIRE(settings.ssao.radius == SsaoSettings::MinRadius);
        REQUIRE(settings.ssao.intensity == SsaoSettings{}.intensity);
        REQUIRE(settings.bloom.intensity == 1.0f);
        REQUIRE(settings.bloom.radius == BloomSettings{}.radius);
        REQUIRE(settings.vignette.intensity == 0.0f);
        REQUIRE(settings.vignette.smoothness == 1.0f);
        REQUIRE(settings.vignette.roundness == VignetteSettings{}.roundness);
        REQUIRE(settings.debugView == DebugView::None);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Vignette scale", "[engine::render::postProcessSettings]")
    {
        const auto distance = [](vec2 scale, float x, float y) { return std::sqrt((scale.x() * scale.x() * x * x) + (scale.y() * scale.y() * y * y)); };

        for (float aspectRatio : { 0.5f, 1.0f, 16.0f / 9.0f })
        {
            for (float roundness : { 0.0f, 0.5f, 1.0f })
            {
                INFO(aspectRatio << " " << roundness);
                REQUIRE_THAT(distance(getVignetteScale(roundness, aspectRatio), 1.0f, 1.0f), Catch::Matchers::WithinAbs(1.0f, 1e-5f));
            }

            // Follows the viewport: the middle of every side is equally far away
            const vec2 ellipse = getVignetteScale(0.0f, aspectRatio);
            REQUIRE_THAT(distance(ellipse, 1.0f, 0.0f), Catch::Matchers::WithinAbs(distance(ellipse, 0.0f, 1.0f), 1e-5f));

            // Circle: points that are the same number of pixels from the center are equally far away
            const vec2 circle = getVignetteScale(1.0f, aspectRatio);
            REQUIRE_THAT(distance(circle, 0.1f, 0.0f), Catch::Matchers::WithinAbs(distance(circle, 0.0f, 0.1f * aspectRatio), 1e-5f));
        }

        REQUIRE(getVignetteScale(1.0f, std::numeric_limits<float>::quiet_NaN()) == getVignetteScale(1.0f, 1.0f));       // Minimized window
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Engine defaults are sanitized", "[engine::render::postProcessSettings]")
    {
        EngineConfiguration config{ .postProcess = PostProcessSettings{ .ev100 = -100.0f } };
        config.sanitize();

        REQUIRE(config.postProcess.ev100 == PostProcessSettings::MinEV100);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Cameras use the engine defaults unless told otherwise", "[engine::render::postProcessSettings]")
    {
        Camera camera{};
        REQUIRE_FALSE(CameraDescriptor{}.postProcess.has_value());
        REQUIRE_FALSE(camera.getPostProcessSettings().has_value());

        camera.setPostProcessSettings(PostProcessSettings{ .ev100 = 100.0f });
        REQUIRE(camera.getPostProcessSettings().has_value());
        REQUIRE(camera.getPostProcessSettings()->ev100 == PostProcessSettings::MaxEV100);

        camera.setPostProcessSettings(std::nullopt);
        REQUIRE_FALSE(camera.getPostProcessSettings().has_value());
    } LITL_END_TEST_CASE
}
