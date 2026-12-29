#ifndef LITL_ECS_SYSTEM_REGISTRY_H__
#define LITL_ECS_SYSTEM_REGISTRY_H__

#include "litl-core/api.hpp"
#include "litl-core/types.hpp"
#include "litl-ecs/system/system.hpp"
#include "litl-ecs/system/systemTraits.hpp"

namespace litl
{
    class SystemRegistry
    {
    public:

        template<ValidSystem S>
        static System* getSystem()
        {
            // The system itself is owned by the engine, so that there is only one per type. The static is a cache, as each module (executable or DLL) has its own copy of it.
            static System* const system = findOrCreate(type_id<S>());
            return system;
        }

        static System* getSystem(SystemTypeId id)
        {
            return nullptr;
        }

    protected:

    private:

        /// <summary>
        /// Returns the system that belongs to the type, and creates it if there is none yet.
        /// </summary>
        LITL_API static System* findOrCreate(TypeId typeId) noexcept;
    };
}

#endif