#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "tests.hpp"
#include "litl-engine/render/taa.hpp"

namespace litl::tests
{
    namespace
    {
        const vec2 ViewportSize{ 1920.0f, 1080.0f };

        /// <summary>
        /// Position in pixels of a point in clip space.
        /// </summary>
        [[nodiscard]] vec2 toPixels(vec4 const& clip) noexcept
        {
            return vec2{ ((clip.x() / clip.w()) + 1.0f) * 0.5f * ViewportSize.x(), ((clip.y() / clip.w()) + 1.0f) * 0.5f * ViewportSize.y() };
        }

        [[nodiscard]] mat4 createViewProj(vec3 cameraPosition) noexcept
        {
            return mat4::perspective(1.0f, ViewportSize.x() / ViewportSize.y(), 0.01f, 1000.0f) * mat4::translation(cameraPosition).inverted();
        }

        void requirePixels(vec2 actual, vec2 expected, float tolerance)
        {
            REQUIRE_THAT(actual.x(), Catch::Matchers::WithinAbs(expected.x(), tolerance));
            REQUIRE_THAT(actual.y(), Catch::Matchers::WithinAbs(expected.y(), tolerance));
        }
    }

    LITL_TEST_CASE("Halton Sequence", "[engine::render::taa]")
    {
        REQUIRE(halton(0u, 2u) == 0.0f);
        REQUIRE_THAT(halton(1u, 2u), Catch::Matchers::WithinAbs(1.0f / 2.0f, 1e-6f));
        REQUIRE_THAT(halton(2u, 2u), Catch::Matchers::WithinAbs(1.0f / 4.0f, 1e-6f));
        REQUIRE_THAT(halton(3u, 2u), Catch::Matchers::WithinAbs(3.0f / 4.0f, 1e-6f));
        REQUIRE_THAT(halton(4u, 2u), Catch::Matchers::WithinAbs(1.0f / 8.0f, 1e-6f));

        REQUIRE_THAT(halton(1u, 3u), Catch::Matchers::WithinAbs(1.0f / 3.0f, 1e-6f));
        REQUIRE_THAT(halton(2u, 3u), Catch::Matchers::WithinAbs(2.0f / 3.0f, 1e-6f));
        REQUIRE_THAT(halton(5u, 3u), Catch::Matchers::WithinAbs(7.0f / 9.0f, 1e-6f));

        REQUIRE(halton(5u, 1u) == 0.0f);        // Not a valid base
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Jitter Stays Within The Pixel And Repeats", "[engine::render::taa]")
    {
        vec2 sum{ 0.0f, 0.0f };

        for (uint32_t frame = 0u; frame < TaaJitterSampleCount; ++frame)
        {
            const vec2 jitter = getTaaJitter(frame);

            REQUIRE(jitter.x() >= -0.5f);
            REQUIRE(jitter.x() < 0.5f);
            REQUIRE(jitter.y() >= -0.5f);
            REQUIRE(jitter.y() < 0.5f);

            const vec2 repeated = getTaaJitter(frame + TaaJitterSampleCount);
            REQUIRE(jitter.x() == repeated.x());
            REQUIRE(jitter.y() == repeated.y());

            sum = vec2{ sum.x() + jitter.x(), sum.y() + jitter.y() };
        }

        // Close to the pixel center on average, or turning on TAA would visibly shift the image.
        REQUIRE_THAT(sum.x() / static_cast<float>(TaaJitterSampleCount), Catch::Matchers::WithinAbs(0.0f, 0.1f));
        REQUIRE_THAT(sum.y() / static_cast<float>(TaaJitterSampleCount), Catch::Matchers::WithinAbs(0.0f, 0.1f));
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Jitter Shifts By Pixels", "[engine::render::taa]")
    {
        const vec2 jitter{ 0.25f, -0.375f };

        const mat4 projections[] = {
            mat4::perspective(1.0f, ViewportSize.x() / ViewportSize.y(), 0.01f, 1000.0f),
            mat4::orthographic(-20.0f, 20.0f, -10.0f, 10.0f, 0.01f, 1000.0f)
        };

        for (const auto& projection : projections)
        {
            const mat4 jittered = jitterProjection(projection, jitter, ViewportSize);

            // The same shift at any distance, and no change in depth
            for (const float distance : { 0.5f, 10.0f, 500.0f })
            {
                const vec4 point{ 0.2f, -0.1f, distance, 1.0f };
                const vec4 clip = projection * point;
                const vec4 jitteredClip = jittered * point;
                const vec2 pixels = toPixels(clip);

                requirePixels(toPixels(jitteredClip), vec2{ pixels.x() + jitter.x(), pixels.y() + jitter.y() }, 1e-3f);
                REQUIRE(jitteredClip.z() == clip.z());
                REQUIRE(jitteredClip.w() == clip.w());
            }
        }
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Reprojection Finds The Previous Position", "[engine::render::taa]")
    {
        const mat4 current = createViewProj(vec3{ 1.0f, 2.0f, 3.0f });

        // A still camera maps every pixel onto itself, without any rounding
        REQUIRE(getReprojectionMatrix(current, current).data() == mat4::identity().data());

        // From a fast to a barely moving camera
        for (const float step : { 0.5f, 0.01f, 1e-5f })
        {
            const mat4 previous = createViewProj(vec3{ 1.0f - step, 2.0f, 3.0f - step });
            const mat4 reprojection = getReprojectionMatrix(current, previous);

            for (const float distance : { 1.0f, 10.0f, 500.0f })
            {
                const vec4 world{ 1.2f, 1.9f, 3.0f + distance, 1.0f };
                const vec4 clip = current * world;
                const vec4 ndc{ clip.x() / clip.w(), clip.y() / clip.w(), clip.z() / clip.w(), 1.0f };      // All that the shader has

                INFO("step " << step << ", distance " << distance);
                requirePixels(toPixels(reprojection * ndc), toPixels(previous * world), 0.02f);
            }
        }
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("History Is Only Valid If Written Last Frame", "[engine::render::taa]")
    {
        const mat4 viewProj = createViewProj(vec3{ 1.0f, 2.0f, 3.0f });
        TaaHistory history{};

        history.beginFrame(10u, true);
        REQUIRE_FALSE(history.isPreviousValid());
        const uint8_t firstIndex = history.getCurrentIndex();
        history.markWritten(viewProj, 2.5f);

        // Swaps, and hands out what the previous buffer was written with
        history.beginFrame(11u, false);
        REQUIRE(history.isPreviousValid());
        REQUIRE(history.getCurrentIndex() != firstIndex);
        REQUIRE(history.getPreviousViewProj().data() == viewProj.data());
        REQUIRE(history.getPreviousExposure() == 2.5f);

        // Frame 11 never wrote its buffer (such as while the shader is loading)
        history.beginFrame(12u, false);
        REQUIRE_FALSE(history.isPreviousValid());
        REQUIRE(history.getCurrentIndex() == firstIndex);
        history.markWritten(viewProj, 1.0f);

        // Skipped a frame
        history.beginFrame(14u, false);
        REQUIRE_FALSE(history.isPreviousValid());
        history.markWritten(viewProj, 1.0f);

        // Resized
        history.beginFrame(15u, true);
        REQUIRE_FALSE(history.isPreviousValid());
        history.markWritten(viewProj, 1.0f);

        // Camera cut, which only affects a single frame
        history.invalidate();
        history.beginFrame(16u, false);
        REQUIRE_FALSE(history.isPreviousValid());
        history.markWritten(viewProj, 1.0f);
        history.beginFrame(17u, false);
        REQUIRE(history.isPreviousValid());
    } LITL_END_TEST_CASE
}
