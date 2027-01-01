#include <mutex>
#include <shared_mutex>
#include <string>
#include <unordered_map>

#include "litl-core/stringIdNames.hpp"

namespace litl
{
    namespace
    {
        struct Names
        {
            std::shared_mutex mutex;
            std::unordered_map<StringId, std::string, StringIdHash, StringIdEquals> map;        // Does not move its elements, so views of them stay valid
        };

        Names& getNames() noexcept
        {
            static Names names{};
            return names;
        }
    }

    StringId rememberStringId(std::string_view name) noexcept
    {
        const StringId id{ name };
        Names& names = getNames();

        {
            // Nearly always known already.
            std::shared_lock lock{ names.mutex };

            if (names.map.contains(id))
            {
                return id;
            }
        }

        std::unique_lock lock{ names.mutex };
        names.map.try_emplace(id, name);
        return id;
    }

    std::string_view getStringIdName(StringId id) noexcept
    {
        Names& names = getNames();
        std::shared_lock lock{ names.mutex };

        const auto found = names.map.find(id);
        return (found != names.map.end()) ? std::string_view{ found->second } : std::string_view{};
    }
}
