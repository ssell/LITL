#ifndef LITL_ECS_SYSTEM_COLLECTION_CONTEXT_H__
#define LITL_ECS_SYSTEM_COLLECTION_CONTEXT_H__

#include "litl-core/api.hpp"
#include "litl-ecs/system/systemRegistry.hpp"
#include "litl-ecs/system/systemPlacementHint.hpp"

namespace litl
{
    class SystemCollection;
    class System;

    /// <summary>
    /// Utility to provide a builder-style interface for system dependencies.
    /// </summary>
    class SystemCollectionContext
    {
    public:

        LITL_API SystemCollectionContext(SystemCollection const* collection, System const* system);

        template<ValidSystem S>
        SystemCollectionContext const& dependsOn() const noexcept
        {
            return dependsOn(SystemRegistry::getSystem<S>());
        }

        LITL_API SystemCollectionContext const& placement(SystemPlacementHint hint) const noexcept;

    protected:

    private:

        SystemCollectionContext const& dependsOn(System* system) const noexcept;

        SystemCollection const* m_pCollection;
        System const* m_pSystem;
    };
}

#endif