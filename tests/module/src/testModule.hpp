#ifndef LITL_TESTS_MODULE_H__
#define LITL_TESTS_MODULE_H__

#include "litl-ecs/register.hpp"
#include "litl-engine/ecs/common.hpp"

namespace litl::tests
{
    /// <summary>
    /// Only used by the test module, so the engine does not know of it until the module registers it.
    /// </summary>
    struct ModuleComponent
    {
        uint32_t value{ 0u };
    };

    struct ModuleService
    {

    };

    struct ModuleSystem
    {
        void setup(ServiceProvider& services) {}
        void prepare() {}
        void update(SystemData const& data, Entity entity, ModuleComponent& component) {}
    };

    /// <summary>
    /// The ids of various types, as seen by the module that calls getModuleIds.
    /// </summary>
    struct ModuleIds
    {
        uint64_t engineService{ 0u };
        uint64_t engineComponent{ 0u };
        uint64_t engineSystem{ 0u };
        uint64_t moduleService{ 0u };
        uint64_t moduleComponent{ 0u };
        uint64_t moduleSystem{ 0u };

        bool operator==(ModuleIds const& other) const = default;
    };

    using GetModuleIdsFunc = void(*)(ModuleIds& ids);
}

LITL_REGISTER_COMPONENT(litl::tests::ModuleComponent)

#include "litl-ecs/world.hpp"
#include "litl-engine/ecs/systems/cullingSystem.hpp"

namespace litl::tests
{
    /// <summary>
    /// Static so that the test program and the test module each use their own copy of the templates.
    /// </summary>
    static ModuleIds getModuleIds()
    {
        return ModuleIds{
            .engineService = type_id<World>(),
            .engineComponent = getComponentTypeId<Transform>(),
            .engineSystem = type_id<CullingSystem>(),
            .moduleService = type_id<ModuleService>(),
            .moduleComponent = getComponentTypeId<ModuleComponent>(),
            .moduleSystem = SystemRegistry::getSystem<ModuleSystem>()->id()
        };
    }
}

#endif
