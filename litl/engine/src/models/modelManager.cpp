#include <algorithm>
#include <optional>
#include <vector>

#include "litl-core/assert.hpp"
#include "litl-core/job/perJobVector.hpp"
#include "litl-core/logging/logging.hpp"
#include "litl-core/services/serviceProvider.hpp"
#include "litl-ecs/entity/entityCommands.hpp"
#include "litl-ecs/world.hpp"
#include "litl-engine/assets/assetManager.hpp"
#include "litl-engine/ecs/components/bounds.hpp"
#include "litl-engine/ecs/components/modelInstance.hpp"
#include "litl-engine/ecs/components/modelPart.hpp"
#include "litl-engine/models/model.hpp"
#include "litl-engine/models/modelManager.hpp"
#include "litl-engine/scene/sceneView.hpp"

namespace litl
{
    namespace
    {
        struct ManagedModel
        {
            Entity entity{};
            Model model{};          // What the current parts were created for
        };

        [[nodiscard]] bool isBefore(Entity a, Entity b) noexcept
        {
            return (a.index != b.index) ? (a.index < b.index) : (a.version < b.version);
        }
    }

    struct ModelManager::Impl
    {
        std::shared_ptr<AssetManager> assetManager{ nullptr };
        std::shared_ptr<SceneView> sceneView{ nullptr };
        std::shared_ptr<World> world{ nullptr };

        PerJobVector<Entity> marked;
        std::vector<Entity> entities;               // Those of this frame, sorted
        std::vector<ManagedModel> models;           // Sorted by entity
        std::vector<ManagedModel> previousModels;   // Only used by update
        std::vector<Entity> children;               // Only used by destroyParts

        void gatherEntities() noexcept
        {
            entities.clear();
            marked.drain_into(entities);

            // It can have been destroyed, or have lost the component, since it was marked.
            std::erase_if(entities, [this](Entity entity) { return !world->isAlive(entity) || !world->hasComponent<Model>(entity); });
            std::ranges::sort(entities, isBefore);
        }

        /// <summary>
        /// Only destroys what was created for the model. Other children, such as those placed in the editor, stay.
        /// </summary>
        void destroyParts(Entity entity) noexcept
        {
            children.clear();
            sceneView->getChildren(entity, children);

            for (const Entity child : children)
            {
                if (world->hasComponent<ModelPart>(child))
                {
                    world->getCommandBuffer().destroyEntity(child);      // Includes the parts below it
                }
            }
        }

        /// <summary>
        /// Finds the assets of a Model, and logs those that are missing. Returns nothing if there is no model to show.
        /// </summary>
        [[nodiscard]] std::optional<PendingModelInstance> findAssets(Entity entity, Model const& model) noexcept
        {
            if (model.model.empty())
            {
                return std::nullopt;
            }

            PendingModelInstance pendingModel{ .modelHandle = assetManager->getModelHandle(model.model.view()) };

            if (!pendingModel.modelHandle.isValid())
            {
                logError("Entity ", entity.index, " has the unknown model '", model.model.view(), "'");
                return std::nullopt;
            }

            if (!model.fallbackMaterial.empty())
            {
                MaterialAsset const* material = assetManager->getMaterial(model.fallbackMaterial.view());

                if (material != nullptr)
                {
                    // The ModelInstantiationSystem allocates the slot.
                    pendingModel.fallbackMaterialHandle = material->materialHandle;
                }
                else
                {
                    logError("Entity ", entity.index, " has the unknown fallback material '", model.fallbackMaterial.view(), "'");
                }
            }

            return pendingModel;
        }

        /// <summary>
        /// Replaces the parts of the previous model, if any, with those of the next one, if any.
        /// </summary>
        void replace(Entity entity, std::optional<PendingModelInstance> const& next) noexcept
        {
            auto& commands = world->getCommandBuffer();

            destroyParts(entity);

            if (world->hasComponent<ModelInstance>(entity))
            {
                commands.removeComponent<ModelInstance>(entity);
            }

            if (world->hasComponent<FailedModelInstance>(entity))
            {
                commands.removeComponent<FailedModelInstance>(entity);
            }

            if (world->hasComponent<PendingModelInstance>(entity))
            {
                // The previous model is still loading. Adding a component that is already there would not change its value.
                if (next.has_value())
                {
                    world->setComponent(entity, *next);
                }
                else
                {
                    commands.removeComponent<PendingModelInstance>(entity);
                }
            }
            else if (next.has_value())
            {
                commands.addComponent<PendingModelInstance>(entity, *next);
            }

            if (next.has_value() && !world->hasComponent<LocalBounds>(entity))
            {
                // Without these the ModelInstantiationSystem does not see the entity.
                commands.addComponent<LocalBounds>(entity, LocalBounds{});
            }
        }

        void update() noexcept
        {
            previousModels.swap(models);
            models.clear();

            auto previous = previousModels.begin();

            // Both lists are sorted, so that they can be compared in a single pass.
            const auto removeUntil = [&](auto isReached)
                {
                    for (; (previous != previousModels.end()) && !isReached(previous->entity); ++previous)
                    {
                        if (world->isAlive(previous->entity))
                        {
                            replace(previous->entity, std::nullopt);
                        }
                    }
                };

            for (const Entity entity : entities)
            {
                removeUntil([entity](Entity other) { return !isBefore(other, entity); });

                const Model model = *world->getComponent<Model>(entity);
                bool isChanged = true;

                if ((previous != previousModels.end()) && (previous->entity == entity))
                {
                    isChanged = (previous->model != model);
                    ++previous;
                }

                if (isChanged)
                {
                    replace(entity, findAssets(entity, model));
                }

                models.push_back(ManagedModel{ .entity = entity, .model = model });
            }

            removeUntil([](Entity) { return false; });
        }
    };

    ModelManager::ModelManager()
        : m_pImpl(std::make_unique<Impl>())
    {

    }

    ModelManager::~ModelManager() = default;

    void ModelManager::setup(Authority<Engine> auth, ServiceProvider& services) noexcept
    {
        m_pImpl->assetManager = services.get<AssetManager>();
        m_pImpl->sceneView = services.get<SceneView>();
        m_pImpl->world = services.get<World>();

        LITL_FATAL_ASSERT_MSG((m_pImpl->assetManager != nullptr), "Failed to inject AssetManager into ModelManager");
        LITL_FATAL_ASSERT_MSG((m_pImpl->sceneView != nullptr), "Failed to inject SceneView into ModelManager");
        LITL_FATAL_ASSERT_MSG((m_pImpl->world != nullptr), "Failed to inject World into ModelManager");
    }

    void ModelManager::markActive(Authority<ModelSystem> auth, Entity entity) noexcept
    {
        m_pImpl->marked.push_back(entity);
    }

    void ModelManager::onPreLateUpdate(Authority<EngineCallbacks> auth) noexcept
    {
        m_pImpl->gatherEntities();
        m_pImpl->update();
    }
}
