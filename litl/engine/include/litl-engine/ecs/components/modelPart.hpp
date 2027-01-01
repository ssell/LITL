#ifndef LITL_ENGINE_ECS_COMPONENTS_MODEL_PART_H__
#define LITL_ENGINE_ECS_COMPONENTS_MODEL_PART_H__

#include <cstdint>

#include "litl-ecs/register.hpp"

namespace litl
{
    /// <summary>
    /// Marks an entity that was created for a node of a model, and not by the game or in the editor. See ModelInstantiationSystem.
    /// It is created again whenever the model is, and so is not a part of the scene of its own.
    /// </summary>
    struct ModelPart
    {
        /// <summary>
        /// Index of the node that it was created for. See ModelIntermediateData::getNodes.
        /// </summary>
        uint32_t nodeIndex{ 0u };
    };
}

LITL_REGISTER_COMPONENT(litl::ModelPart);

#endif
