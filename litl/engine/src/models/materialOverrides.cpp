#include <algorithm>

#include "litl-core/stringIdNames.hpp"
#include "litl-engine/models/materialOverrides.hpp"

namespace litl
{
    uint32_t MaterialOverrides::indexOf(uint32_t material, StringId property) const noexcept
    {
        uint32_t index = 0u;

        while ((index < m_count) && ((m_overrides[index].material != material) || (m_overrides[index].property != property)))
        {
            ++index;
        }

        return index;
    }

    bool MaterialOverrides::set(uint32_t material, std::string_view property, MaterialValue const& value) noexcept
    {
        const StringId id = rememberStringId(property);
        const uint32_t index = indexOf(material, id);

        if (index == m_count)
        {
            if (full())
            {
                return false;
            }

            ++m_count;
        }

        m_overrides[index] = MaterialOverride{ .property = id, .material = material, .value = value };
        return true;
    }

    bool MaterialOverrides::reset(uint32_t material, StringId property) noexcept
    {
        const uint32_t index = indexOf(material, property);

        if (index == m_count)
        {
            return false;
        }

        std::shift_left(m_overrides.begin() + index, m_overrides.begin() + m_count, 1);
        m_overrides[--m_count] = MaterialOverride{};
        return true;
    }

    MaterialValue const* MaterialOverrides::find(uint32_t material, StringId property) const noexcept
    {
        const uint32_t index = indexOf(material, property);
        return (index < m_count) ? &m_overrides[index].value : nullptr;
    }
}
