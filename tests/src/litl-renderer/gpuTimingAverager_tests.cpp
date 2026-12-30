#include <vector>

#include <catch2/catch_approx.hpp>

#include "tests.hpp"
#include "litl-renderer/gpuTimingAverager.hpp"

namespace litl::tests
{
    LITL_TEST_CASE("Average and Highest", "[renderer::gpuTimingAverager]")
    {
        GpuTimingAverager averager{ 1.0f };

        const std::vector<GpuScopeTiming> first{ { "Frame", 4.0, 0u }, { "Shadow", 1.0, 1u } };
        const std::vector<GpuScopeTiming> second{ { "Frame", 8.0, 0u }, { "Shadow", 2.0, 1u } };

        REQUIRE_FALSE(averager.update({ 0u, first }, 0.5f));
        REQUIRE(averager.getAverages().empty());

        REQUIRE(averager.update({ 1u, second }, 0.5f));

        const auto averages = averager.getAverages();

        REQUIRE(averager.getFrameCount() == 2u);
        REQUIRE(averages.size() == 2u);
        REQUIRE(averages[0].name == "Frame");
        REQUIRE(averages[0].depth == 0u);
        REQUIRE(averages[0].averageMilliseconds == Catch::Approx(6.0));
        REQUIRE(averages[0].highestMilliseconds == Catch::Approx(8.0));
        REQUIRE(averages[1].name == "Shadow");
        REQUIRE(averages[1].depth == 1u);
        REQUIRE(averages[1].averageMilliseconds == Catch::Approx(1.5));
        REQUIRE(averages[1].highestMilliseconds == Catch::Approx(2.0));
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Intervals are Independent", "[renderer::gpuTimingAverager]")
    {
        GpuTimingAverager averager{ 1.0f };

        const std::vector<GpuScopeTiming> slow{ { "Frame", 100.0, 0u }, { "Taa", 50.0, 1u } };
        const std::vector<GpuScopeTiming> fast{ { "Frame", 2.0, 0u } };

        REQUIRE(averager.update({ 0u, slow }, 1.0f));

        // The previous averages stay until the next interval is complete.
        REQUIRE_FALSE(averager.update({ 1u, fast }, 0.5f));
        REQUIRE(averager.getAverages().size() == 2u);

        REQUIRE(averager.update({ 2u, fast }, 0.5f));
        REQUIRE(averager.getAverages().size() == 1u);
        REQUIRE(averager.getAverages()[0].averageMilliseconds == Catch::Approx(2.0));
        REQUIRE(averager.getAverages()[0].highestMilliseconds == Catch::Approx(2.0));
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Scope that does not run every Frame", "[renderer::gpuTimingAverager]")
    {
        GpuTimingAverager averager{ 1.0f };

        const std::vector<GpuScopeTiming> without{ { "Frame", 1.0, 0u }, { "Shadow", 1.0, 1u }, { "Composite", 1.0, 1u } };
        const std::vector<GpuScopeTiming> with{ { "Frame", 1.0, 0u }, { "Shadow", 1.0, 1u }, { "Taa", 3.0, 1u }, { "Composite", 1.0, 1u } };

        REQUIRE_FALSE(averager.update({ 0u, without }, 0.25f));
        REQUIRE_FALSE(averager.update({ 1u, with }, 0.25f));
        REQUIRE_FALSE(averager.update({ 2u, without }, 0.25f));
        REQUIRE(averager.update({ 3u, without }, 0.25f));

        const auto averages = averager.getAverages();

        // Averaged over the one frame it ran in, and listed where it ran.
        REQUIRE(averages.size() == 4u);
        REQUIRE(averages[2].name == "Taa");
        REQUIRE(averages[2].averageMilliseconds == Catch::Approx(3.0));
        REQUIRE(averages[3].name == "Composite");
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Same Name at another Depth", "[renderer::gpuTimingAverager]")
    {
        GpuTimingAverager averager{ 1.0f };

        const std::vector<GpuScopeTiming> scopes{ { "Blur", 1.0, 0u }, { "Blur", 3.0, 1u } };

        REQUIRE(averager.update({ 0u, scopes }, 1.0f));
        REQUIRE(averager.getAverages().size() == 2u);
        REQUIRE(averager.getAverages()[0].averageMilliseconds == Catch::Approx(1.0));
        REQUIRE(averager.getAverages()[1].averageMilliseconds == Catch::Approx(3.0));
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Frame is only counted once", "[renderer::gpuTimingAverager]")
    {
        GpuTimingAverager averager{ 1.0f };

        const std::vector<GpuScopeTiming> first{ { "Frame", 1.0, 0u } };
        const std::vector<GpuScopeTiming> second{ { "Frame", 3.0, 0u } };

        // The same timings are returned again if a frame was not rendered.
        REQUIRE_FALSE(averager.update({ 0u, first }, 0.25f));
        REQUIRE_FALSE(averager.update({ 0u, first }, 0.25f));
        REQUIRE_FALSE(averager.update({ 0u, first }, 0.25f));
        REQUIRE(averager.update({ 1u, second }, 0.25f));

        REQUIRE(averager.getFrameCount() == 2u);
        REQUIRE(averager.getAverages()[0].averageMilliseconds == Catch::Approx(2.0));
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("No Timings", "[renderer::gpuTimingAverager]")
    {
        GpuTimingAverager averager{ 1.0f };

        REQUIRE_FALSE(averager.update({}, 5.0f));
        REQUIRE(averager.getAverages().empty());
        REQUIRE(averager.getFrameCount() == 0u);

        // The interval is long over, so the first frame completes it.
        const std::vector<GpuScopeTiming> scopes{ { "Frame", 1.0, 0u } };

        REQUIRE(averager.update({ 1u, scopes }, 0.01f));
        REQUIRE(averager.getFrameCount() == 1u);
    } LITL_END_TEST_CASE
}
