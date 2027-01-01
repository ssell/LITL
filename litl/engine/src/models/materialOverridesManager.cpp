#include <algorithm>
#include <vector>

#include "litl-core/assert.hpp"
#include "litl-core/job/perJobVector.hpp"
#include "litl-core/logging/logging.hpp"
#include "litl-core/services/serviceProvider.hpp"
#include "litl-core/stringIdNames.hpp"
#include "litl-ecs/world.hpp"
#include "litl-engine/assets/assetManager.hpp"
#include "litl-engine/ecs/components/materialRef.hpp"
#include "litl-engine/ecs/components/modelInstance.hpp"
#include "litl-engine/ecs/components/modelPart.hpp"
#include "litl-engine/models/materialOverrides.hpp"
#include "litl-engine/models/materialOverridesManager.hpp"
#include "litl-engine/models/modelMaterials.hpp"
#include "litl-engine/objects/material/material.hpp"
#include "litl-engine/objects/material/materialBindings.hpp"
#include "litl-engine/objects/objectPool.hpp"
#include "litl-engine/scene/sceneView.hpp"

namespace litl
{
    namespace
    {
        struct ManagedOverrides
        {
            Entity entity{};
            MaterialOverrides overrides{};
            bool isApplied{ false };            // False while a material is still loading
        };

        /// <summary>
        /// A slot that is used by a part of a model.
        /// </summary>
        struct UsedSlot
        {
            uint32_t materialIndex{ 0u };       // As in MaterialOverride
            MaterialBinding binding{};
        };

        [[nodiscard]] bool isBefore(Entity a, Entity b) noexcept
        {
            return (a.index != b.index) ? (a.index < b.index) : (a.version < b.version);
        }
    }

    struct MaterialOverridesManager::Impl
    {
        std::shared_ptr<AssetManager> assetManager{ nullptr };
        std::shared_ptr<ObjectPool> objectPool{ nullptr };
        std::shared_ptr<SceneView> sceneView{ nullptr };
        std::shared_ptr<World> world{ nullptr };

        PerJobVector<Entity> marked;
        PerJobVector<Entity> markedInstantiated;
        std::vector<Entity> entities;                   // Those of this frame, sorted
        std::vector<Entity> instantiated;               // Those of this frame, sorted
        std::vector<ManagedOverrides> managed;          // Sorted by entity
        std::vector<ManagedOverrides> previous;         // Only used by update
        std::vector<Entity> parts;                      // Only used by gatherSlots
        std::vector<UsedSlot> slots;                    // Only used by apply

        void gatherEntities() noexcept
        {
            entities.clear();
            marked.drain_into(entities);

            // It can have been destroyed, or have lost the component, since it was marked.
            std::erase_if(entities, [this](Entity entity) { return !world->isAlive(entity) || !world->hasComponent<MaterialOverrides>(entity); });
            std::ranges::sort(entities, isBefore);

            instantiated.clear();
            markedInstantiated.drain_into(instantiated);
            std::ranges::sort(instantiated, isBefore);
        }

        void gatherSlots(Entity entity) noexcept
        {
            slots.clear();

            const auto instance = world->getComponent<ModelInstance>(entity);
            ModelAsset const* model = instance.has_value() ? assetManager->getModel(instance->modelHandle) : nullptr;

            if (model == nullptr)
            {
                return;     // Still loading, in which case the entity is marked again once it has parts
            }

            parts.clear();
            sceneView->getChildren(entity, parts);

            // Parts can have parts of their own, which are added to the end.
            for (size_t i = 0u; i < parts.size(); ++i)
            {
                const Entity partEntity = parts[i];
                const auto part = world->getComponent<ModelPart>(partEntity);

                if (!part.has_value())
                {
                    continue;
                }

                sceneView->getChildren(partEntity, parts);

                if (const auto material = world->getComponent<MaterialRef>(partEntity); material.has_value())
                {
                    slots.push_back(UsedSlot{
                        .materialIndex = findModelMaterial(*model, part->nodeIndex, 0u, *assetManager),
                        .binding = MaterialBinding{ .handle = material->handle, .slot = material->slot }
                    });
                }

                if (const auto materials = world->getComponent<VariableMaterialsRef>(partEntity); materials.has_value())
                {
                    if (MaterialBindings const* bindings = objectPool->getMaterialBindings(materials->handle); bindings != nullptr)
                    {
                        for (uint32_t bindingIndex = 0u; bindingIndex < bindings->getBindingsCount(); ++bindingIndex)
                        {
                            slots.push_back(UsedSlot{
                                .materialIndex = findModelMaterial(*model, part->nodeIndex, bindingIndex, *assetManager),
                                .binding = bindings->getBindings()[bindingIndex]
                            });
                        }
                    }
                }
            }
        }

        /// <summary>
        /// Returns false if one of the materials is still loading, and so has to be applied again later.
        /// </summary>
        bool apply(Entity entity, MaterialOverrides const& overrides, bool isNew) noexcept
        {
            gatherSlots(entity);

            bool isApplied = true;
            uint32_t failed = 0u;       // A bit for each override, as several parts can use the same material
            static_assert(MaterialOverrides::MaxCount <= 32u);

            for (UsedSlot const& slot : slots)
            {
                Material* material = objectPool->getMaterial(slot.binding.handle);

                if (material == nullptr)
                {
                    continue;
                }

                if (!material->hasProperties())
                {
                    isApplied = false;
                    continue;
                }

                // Start with those of the asset, as some can have been changed before but no longer are.
                material->resetSlot(slot.binding.slot);

                for (uint32_t i = 0u; i < static_cast<uint32_t>(overrides.getAll().size()); ++i)
                {
                    MaterialOverride const& materialOverride = overrides.getAll()[i];

                    if ((materialOverride.material == slot.materialIndex) && !material->setValue(materialOverride.property, materialOverride.value, slot.binding.slot))
                    {
                        failed |= (1u << i);
                    }
                }
            }

            // Only once, and not each time that another value is changed.
            for (uint32_t i = 0u; isNew && isApplied && (i < MaterialOverrides::MaxCount); ++i)
            {
                if ((failed & (1u << i)) != 0u)
                {
                    logWarning("Entity ", entity.index, " changes '", getStringIdName(overrides.getAll()[i].property), "', but its material has no such property or it is of another type");
                }
            }

            return isApplied;
        }

        void update() noexcept
        {
            previous.swap(managed);
            managed.clear();

            auto last = previous.begin();

            // Both lists are sorted, so that they can be compared in a single pass.
            const auto resetUntil = [&](auto isReached)
                {
                    for (; (last != previous.end()) && !isReached(last->entity); ++last)
                    {
                        if (world->isAlive(last->entity) && !world->hasComponent<MaterialOverrides>(last->entity))
                        {
                            apply(last->entity, MaterialOverrides{}, false);
                        }
                    }
                };

            for (const Entity entity : entities)
            {
                resetUntil([entity](Entity other) { return !isBefore(other, entity); });

                ManagedOverrides next{ .entity = entity, .overrides = *world->getComponent<MaterialOverrides>(entity) };
                bool isNew = std::ranges::binary_search(instantiated, entity, isBefore);

                if ((last != previous.end()) && (last->entity == entity))
                {
                    next.isApplied = !isNew && last->isApplied && (last->overrides == next.overrides);
                    isNew |= !last->isApplied;
                    ++last;
                }
                else
                {
                    isNew = true;
                }

                if (!next.isApplied)
                {
                    next.isApplied = apply(entity, next.overrides, isNew);
                }

                managed.push_back(next);
            }

            resetUntil([](Entity) { return false; });
        }
    };

    MaterialOverridesManager::MaterialOverridesManager()
        : m_pImpl(std::make_unique<Impl>())
    {

    }

    MaterialOverridesManager::~MaterialOverridesManager() = default;

    void MaterialOverridesManager::setup(Authority<Engine> auth, ServiceProvider& services) noexcept
    {
        m_pImpl->assetManager = services.get<AssetManager>();
        m_pImpl->objectPool = services.get<ObjectPool>();
        m_pImpl->sceneView = services.get<SceneView>();
        m_pImpl->world = services.get<World>();

        LITL_FATAL_ASSERT_MSG((m_pImpl->assetManager != nullptr), "Failed to inject AssetManager into MaterialOverridesManager");
        LITL_FATAL_ASSERT_MSG((m_pImpl->objectPool != nullptr), "Failed to inject ObjectPool into MaterialOverridesManager");
        LITL_FATAL_ASSERT_MSG((m_pImpl->sceneView != nullptr), "Failed to inject SceneView into MaterialOverridesManager");
        LITL_FATAL_ASSERT_MSG((m_pImpl->world != nullptr), "Failed to inject World into MaterialOverridesManager");
    }

    void MaterialOverridesManager::markActive(Authority<MaterialOverridesSystem> auth, Entity entity) noexcept
    {
        m_pImpl->marked.push_back(entity);
    }

    void MaterialOverridesManager::markInstantiated(Authority<ModelInstantiationSystem> auth, Entity entity) noexcept
    {
        m_pImpl->markedInstantiated.push_back(entity);
    }

    void MaterialOverridesManager::onPreRender(Authority<EngineCallbacks> auth) noexcept
    {
        m_pImpl->gatherEntities();
        m_pImpl->update();
    }
}
