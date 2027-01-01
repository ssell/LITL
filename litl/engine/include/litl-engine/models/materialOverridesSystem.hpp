#ifndef LITL_ENGINE_MODELS_MATERIAL_OVERRIDES_SYSTEM_H__
#define LITL_ENGINE_MODELS_MATERIAL_OVERRIDES_SYSTEM_H__

#include <memory>

#include "litl-core/services/serviceProvider.hpp"
#include "litl-ecs/entity/entity.hpp"
#include "litl-ecs/system/systemData.hpp"
#include "litl-engine/models/materialOverrides.hpp"

namespace litl
{
    class MaterialOverridesManager;

    /// <summary>
    /// Tells the MaterialOverridesManager which entities have material values of their own.
    /// </summary>
    class MaterialOverridesSystem final
    {
    public:

        static constexpr bool RunsInEditMode = true;

        void setup(ServiceProvider& services);
        void prepare();
        void update(SystemData const& data, Entity entity, MaterialOverrides const& overrides);

    private:

        std::shared_ptr<MaterialOverridesManager> m_pMaterialOverridesManager{ nullptr };
    };
}

#endif
