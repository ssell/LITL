#include <mutex>
#include <string>
#include <unordered_map>

#include "litl-core/types.hpp"

namespace litl
{
    namespace
    {
        struct TypeIdRegistry
        {
            std::mutex mutex;
            std::unordered_map<std::string, TypeId> ids;
        };

        TypeIdRegistry& getTypeIdRegistry() noexcept
        {
            static TypeIdRegistry registry;
            return registry;
        }
    }

    TypeId find_or_create_type_id__(std::string_view typeKey) noexcept
    {
        auto& registry = getTypeIdRegistry();
        std::scoped_lock lock{ registry.mutex };

        // If the key is already present then this returns the existing entry.
        const auto [iter, inserted] = registry.ids.try_emplace(std::string{ typeKey }, static_cast<TypeId>(registry.ids.size()));
        return iter->second;
    }
}
