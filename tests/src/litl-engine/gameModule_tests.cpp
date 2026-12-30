#include "tests.hpp"
#include "litl-engine/bootstrap.hpp"
#include "litl-engine/gameModule.hpp"
#include "litl-engine/ecs/systems/activeMaterialSystem.hpp"
#include "litl-engine/ecs/systems/cullingSystem.hpp"
#include "litl-engine/ecs/systems/meshInstantiationSystem.hpp"
#include "litl-engine/ecs/systems/modelInstantiationSystem.hpp"
#include "litl-engine/lights/directional/directionalLightSystem.hpp"
#include "litl-engine/lights/point/pointLightSystem.hpp"

// Loading an actual module needs the engine to be a DLL. See tests/module for those.

namespace litl::tests
{
    // The editor needs these to show anything at all.
    static_assert(GetSystemRunsInEditMode<ActiveMaterialSystem>);
    static_assert(GetSystemRunsInEditMode<ActiveVariableMaterialSystem>);
    static_assert(GetSystemRunsInEditMode<PendingModelMaterialSystem>);
    static_assert(GetSystemRunsInEditMode<CullingSystem>);
    static_assert(GetSystemRunsInEditMode<MeshInstantiationSystem>);
    static_assert(GetSystemRunsInEditMode<ModelInstantiationSystem>);
    static_assert(GetSystemRunsInEditMode<DirectionalLightSystem>);
    static_assert(GetSystemRunsInEditMode<PointLightSystem>);

    LITL_TEST_CASE("Matching build info", "[engine::gameModule]")
    {
        REQUIRE(describeBuildMismatch(CurrentBuildInfo, CurrentBuildInfo).empty());
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Mismatched build info", "[engine::gameModule]")
    {
        const auto describe = [](auto const& modify)
            {
                auto module = CurrentBuildInfo;
                modify(module);
                return describeBuildMismatch(module, CurrentBuildInfo);
            };

        REQUIRE(describe([](auto& module) { module.size += 4u; }).contains("different version of LITL"));
        REQUIRE(describe([](auto& module) { module.clangVersion++; }).contains("Clang version"));
        REQUIRE(describe([](auto& module) { module.msvcVersion++; }).contains("MSVC version"));
        REQUIRE(describe([](auto& module) { module.debugRuntime ^= 1u; }).contains("Debug"));
        REQUIRE(describe([](auto& module) { module.iteratorDebugLevel++; }).contains("_ITERATOR_DEBUG_LEVEL"));
        REQUIRE(describe([](auto& module) { module.exceptions ^= 1u; }).contains("exceptions"));
        REQUIRE(describe([](auto& module) { module.sharedEngine ^= 1u; }).contains("DLL"));
        REQUIRE(describe([](auto& module) { module.headersHash++; }).contains("headers have changed"));
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Build info reports every mismatch", "[engine::gameModule]")
    {
        auto module = CurrentBuildInfo;
        module.debugRuntime ^= 1u;
        module.headersHash++;

        const auto mismatch = describeBuildMismatch(module, CurrentBuildInfo);

        REQUIRE(mismatch.contains("Debug"));
        REQUIRE(mismatch.contains("headers have changed"));
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Load game module that does not exist", "[engine::gameModule]")
    {
        GameModule gameModule{};
        std::string error{};

        REQUIRE(!loadGameModule("does-not-exist.dll", gameModule, error));
        REQUIRE(error.contains("does-not-exist.dll"));
    } LITL_END_TEST_CASE
}
