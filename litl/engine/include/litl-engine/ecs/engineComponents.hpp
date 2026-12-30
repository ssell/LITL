#ifndef LITL_ENGINE_ECS_ENGINE_COMPONENTS_H__
#define LITL_ENGINE_ECS_ENGINE_COMPONENTS_H__

#include "litl-core/api.hpp"

namespace litl
{
    /// <summary>
    /// Registers all components of the engine, so that they can be found by name before anything has used them.
    /// Called by Engine::setup, before the components of the game are registered. Does nothing if they already are.
    /// </summary>
    LITL_API void registerEngineComponents() noexcept;
}

#endif
