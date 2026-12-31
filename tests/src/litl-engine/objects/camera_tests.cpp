#include <cmath>

#include <catch2/catch_approx.hpp>

#include "tests.hpp"
#include "litl-engine/objects/camera.hpp"

namespace litl::tests
{
    LITL_TEST_CASE("Camera follows the size of its viewport", "[engine::camera]")
    {
        Camera camera{};
        camera.setFieldOfView(1.0f);

        for (const vec2 size : { vec2{ 1600.0f, 900.0f }, vec2{ 600.0f, 1000.0f }, vec2{ 512.0f, 512.0f } })
        {
            camera.setViewportSize(size);

            const float aspectRatio = size.x() / size.y();

            REQUIRE(camera.getAspectRatio() == Catch::Approx(aspectRatio));
            REQUIRE(camera.getTanFovYHalf() == Catch::Approx(std::tan(0.5f)));
            REQUIRE(camera.getTanFovXHalf() == Catch::Approx(std::tan(0.5f) * aspectRatio));
        }
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Camera is only rendered if someone can see it", "[engine::camera]")
    {
        Camera camera{};

        REQUIRE(camera.getOutput() == RenderOutput::Game);
        REQUIRE(camera.isRendered());

        // Hiding the output does not change what the game has set, so nothing has to be restored when it is shown again.
        camera.setOutputVisible(Authority<Scene>::mint(), false);
        REQUIRE_FALSE(camera.isRendered());
        REQUIRE(camera.getIsActive());

        camera.setActive(false);
        camera.setOutputVisible(Authority<Scene>::mint(), true);
        REQUIRE_FALSE(camera.isRendered());

        camera.setActive(true);
        REQUIRE(camera.isRendered());
    } LITL_END_TEST_CASE
}
