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
}
