#include <memory>
#include <mutex>
#include <unordered_map>

#include "litl-ecs/system/systemRegistry.hpp"

namespace litl
{
    namespace
    {
        struct SystemRegistryState
        {
            std::mutex mutex;
            std::unordered_map<TypeId, std::unique_ptr<System>> systems;
        };

        SystemRegistryState& instance() noexcept
        {
            static SystemRegistryState registry;
            return registry;
        }
    }

    System* SystemRegistry::findOrCreate(TypeId typeId) noexcept
    {
        auto& registry = instance();
        std::scoped_lock lock{ registry.mutex };

        auto& system = registry.systems[typeId];

        if (system == nullptr)
        {
            system = std::make_unique<System>();
        }

        return system.get();
    }
}
