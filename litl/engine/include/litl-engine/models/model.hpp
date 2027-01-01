#ifndef LITL_ENGINE_MODELS_MODEL_H__
#define LITL_ENGINE_MODELS_MODEL_H__

#include "litl-core/shortText.hpp"
#include "litl-ecs/describeComponent.hpp"

namespace litl
{
    /// <summary>
    /// Shows a model at the Transform of the entity.
    ///
    ///     commands.addComponent<Model>(entity, Model{ .model = "litl/models/cube", .fallbackMaterial = "litl/materials/lit" });
    ///
    /// The ModelManager creates an entity for each node of the model (see ModelPart), and creates them again whenever this changes.
    /// It also adds everything else that is needed, such as LocalBounds and PendingModelInstance, none of which should be added by hand.
    ///
    /// The assets are stored by name instead of by handle, so that the name of an asset that is missing is not lost.
    /// </summary>
    struct Model
    {
        /// <summary>
        /// Nothing is shown if this is empty.
        /// </summary>
        ShortText model{};

        /// <summary>
        /// Optional. Used by the meshes of the model that have no material of their own, which are otherwise not shown.
        /// </summary>
        ShortText fallbackMaterial{};

        [[nodiscard]] bool operator==(Model const& other) const noexcept = default;
    };
}

LITL_DESCRIBE_COMPONENT(litl::Model,
    LITL_FIELD(model, { .text = TextContent::ModelAsset }),
    LITL_FIELD_NAME(fallbackMaterial, "material", {.text = TextContent::MaterialAsset}));

#endif
