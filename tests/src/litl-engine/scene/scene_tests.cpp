#include "tests.hpp"
#include "litl-core/constants.hpp"
#include "litl-engine/scene/scene.hpp"
#include "litl-engine/scene/sceneGraph.hpp"
#include "litl-engine/scene/sceneTransforms.hpp"

namespace litl::tests
{
    namespace
    {
        constexpr uint32_t NoParent = constants::uint32_null_index;
        constexpr Entity EntityA{ .index = 0u, .version = 0u };
        constexpr Entity EntityB{ .index = 1u, .version = 0u };

        [[nodiscard]] mat4 at(float x) noexcept
        {
            return Transform::create(vec3{ x, 0.0f, 0.0f }).getWorldMatrix();
        }
    }

    LITL_TEST_CASE("basic", "[engine::scene]")
    {

    } LITL_END_TEST_CASE

    LITL_TEST_CASE("previous matrix is that of the last frame", "[engine::scene::transforms]")
    {
        SceneTransforms transforms{};
        transforms.reserve(1u);

        // New, so there is no motion yet
        transforms.beginFrame();
        transforms.setWorldMatrix(EntityA, 0u, NoParent, at(1.0f));
        REQUIRE(transforms.getPreviousWorldMatrices()[0] == at(1.0f));

        transforms.beginFrame();
        transforms.setWorldMatrix(EntityA, 0u, NoParent, at(2.0f));
        REQUIRE(transforms.getWorldMatrices()[0] == at(2.0f));
        REQUIRE(transforms.getPreviousWorldMatrices()[0] == at(1.0f));

        // Stopped moving
        transforms.beginFrame();
        transforms.setWorldMatrix(EntityA, 0u, NoParent, at(2.0f));
        REQUIRE(transforms.getPreviousWorldMatrices()[0] == at(2.0f));
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("previous matrix follows the entity when its gpu index changes", "[engine::scene::transforms]")
    {
        SceneGraph graph{};
        SceneTransforms transforms{};
        transforms.reserve(2u);

        graph.add(EntityA, Transform{});
        graph.update();
        const uint32_t firstIndex = graph.getGpuBufferIndex(EntityA);

        transforms.beginFrame();
        transforms.setWorldMatrix(EntityA, firstIndex, NoParent, at(1.0f));

        graph.add(EntityB, Transform{});
        graph.update();
        const uint32_t secondIndex = graph.getGpuBufferIndex(EntityA);
        REQUIRE(secondIndex != firstIndex);

        transforms.beginFrame();
        transforms.setWorldMatrix(EntityB, graph.getGpuBufferIndex(EntityB), NoParent, at(50.0f));
        transforms.setWorldMatrix(EntityA, secondIndex, NoParent, at(2.0f));

        REQUIRE(transforms.getPreviousWorldMatrices()[secondIndex] == at(1.0f));
        REQUIRE(transforms.getPreviousWorldMatrices()[graph.getGpuBufferIndex(EntityB)] == at(50.0f));
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("no motion for a reused entity index or after an absence", "[engine::scene::transforms]")
    {
        constexpr Entity ReusedA{ .index = EntityA.index, .version = EntityA.version + 1u };

        SceneTransforms transforms{};
        transforms.reserve(1u);

        transforms.beginFrame();
        transforms.setWorldMatrix(EntityA, 0u, NoParent, at(1.0f));

        transforms.beginFrame();
        transforms.setWorldMatrix(ReusedA, 0u, NoParent, at(5.0f));
        REQUIRE(transforms.getPreviousWorldMatrices()[0] == at(5.0f));

        transforms.beginFrame();        // Not in the scene
        transforms.beginFrame();
        transforms.setWorldMatrix(ReusedA, 0u, NoParent, at(9.0f));
        REQUIRE(transforms.getPreviousWorldMatrices()[0] == at(9.0f));
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("resetMotion includes descendants and lasts one frame", "[engine::scene::transforms]")
    {
        constexpr Entity Child{ .index = 2u, .version = 0u };
        constexpr Entity Grandchild{ .index = 3u, .version = 0u };

        SceneTransforms transforms{};
        transforms.reserve(4u);

        const auto setAll = [&](float x)
        {
            transforms.beginFrame();
            transforms.setWorldMatrix(EntityA, 0u, NoParent, at(x));
            transforms.setWorldMatrix(Child, 1u, 0u, at(x + 1.0f));
            transforms.setWorldMatrix(Grandchild, 2u, 1u, at(x + 2.0f));
            transforms.setWorldMatrix(EntityB, 3u, NoParent, at(x + 3.0f));
        };

        setAll(0.0f);
        transforms.resetMotion(EntityA);
        setAll(100.0f);

        REQUIRE(transforms.getPreviousWorldMatrices()[0] == at(100.0f));
        REQUIRE(transforms.getPreviousWorldMatrices()[1] == at(101.0f));
        REQUIRE(transforms.getPreviousWorldMatrices()[2] == at(102.0f));
        REQUIRE(transforms.getPreviousWorldMatrices()[3] == at(3.0f));          // Unrelated

        setAll(200.0f);

        REQUIRE(transforms.getPreviousWorldMatrices()[0] == at(100.0f));
        REQUIRE(transforms.getPreviousWorldMatrices()[1] == at(101.0f));
        REQUIRE(transforms.getPreviousWorldMatrices()[2] == at(102.0f));
    } LITL_END_TEST_CASE
}
