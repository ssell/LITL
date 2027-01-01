#include <array>

#include "tests.hpp"
#include "litl-ecs/component/component.hpp"
#include "litl-engine/ecs/engineComponents.hpp"

namespace litl::tests
{
    LITL_TEST_CASE("Engine components can be found by name", "[engine::ecs]")
    {
        // By name only, as using the types here would also register them.
        constexpr std::array names{
            "litl::CameraRef", "litl::CameraSettings", "litl::DirectionalLight", "litl::EditorOnly", "litl::FailedMeshInstance", "litl::FailedModelInstance", "litl::LocalBounds",
            "litl::MaterialOverrides", "litl::MaterialRef", "litl::MeshRef", "litl::Model", "litl::ModelInstance", "litl::ModelPart", "litl::Name", "litl::NonUniformScale", "litl::PendingMeshInstance",
            "litl::PendingModelInstance", "litl::PointLight", "litl::Transform", "litl::VariableMaterialsRef", "litl::WorldBounds" };

        registerEngineComponents();
        registerEngineComponents();     // Nothing happens the second time

        for (std::string_view name : names)
        {
            INFO(name);
            auto const* descriptor = ComponentDescriptor::find(name);
            REQUIRE(descriptor != nullptr);
            REQUIRE(descriptor->name == name);
        }
    } LITL_END_TEST_CASE
}
