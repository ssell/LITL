#include <algorithm>
#include <cstring>
#include <format>
#include <type_traits>
#include <vector>

#include "litl-core/assert.hpp"
#include "litl-core/job/perJobVector.hpp"
#include "litl-core/logging/logging.hpp"
#include "litl-core/services/serviceProvider.hpp"
#include "litl-ecs/component/component.hpp"
#include "litl-ecs/world.hpp"
#include "litl-engine/cameras/cameraManager.hpp"
#include "litl-engine/cameras/cameraSettings.hpp"
#include "litl-engine/objects/objectPool.hpp"
#include "litl-engine/render/renderManager.hpp"
#include "litl-engine/scene/sceneView.hpp"

namespace litl
{
    namespace
    {
        static_assert(std::is_trivially_copyable_v<CameraSettings>, "ManagedCamera compares the bytes of the component");

        struct ManagedCamera
        {
            Entity entity{};
            CameraHandle camera{};

            /// <summary>
            /// The component as it was last seen, and its corrected copy. So that values are only corrected, and logged, when they change.
            /// </summary>
            alignas(CameraSettings) std::byte component[sizeof(CameraSettings)]{};
            CameraSettings settings{};
            bool isNew{ true };
        };

        [[nodiscard]] bool isBefore(Entity a, Entity b) noexcept
        {
            return (a.index != b.index) ? (a.index < b.index) : (a.version < b.version);
        }
    }

    CameraHandle chooseMainCamera(std::span<MainCameraCandidate const> candidates) noexcept
    {
        MainCameraCandidate const* best = nullptr;

        for (auto const& candidate : candidates)
        {
            if ((best == nullptr) ||
                (candidate.priority > best->priority) ||
                ((candidate.priority == best->priority) && isBefore(candidate.entity, best->entity)))
            {
                best = &candidate;
            }
        }

        return (best != nullptr) ? best->camera : CameraHandle{};
    }

    struct CameraManager::Impl
    {
        std::shared_ptr<ObjectPool> objectPool{ nullptr };
        std::shared_ptr<RenderManager> renderManager{ nullptr };
        std::shared_ptr<SceneView> sceneView{ nullptr };
        std::shared_ptr<World> world{ nullptr };

        PerJobVector<Entity> marked;
        std::vector<Entity> entities;               // Those of this frame, sorted
        std::vector<ManagedCamera> cameras;         // Sorted by entity
        std::vector<MainCameraCandidate> candidates;

        CameraHandle mainCamera{};
        CameraHandle appliedMainCamera{};           // The last one that was passed to the SceneView
        CameraHandle overrideCamera{};
        bool hasSeveralMainCameras{ false };

        [[nodiscard]] ManagedCamera* find(Entity entity) noexcept
        {
            const auto iter = std::lower_bound(cameras.begin(), cameras.end(), entity, [](ManagedCamera const& camera, Entity value) { return isBefore(camera.entity, value); });
            return ((iter != cameras.end()) && (iter->entity == entity)) ? &(*iter) : nullptr;
        }

        void gatherEntities() noexcept
        {
            entities.clear();
            marked.drain_into(entities);

            // It can have been destroyed, or have lost the component, since it was marked.
            std::erase_if(entities, [this](Entity entity) { return !world->isAlive(entity) || !world->hasComponent<CameraSettings>(entity); });
            std::ranges::sort(entities, isBefore);
        }

        void destroyRemoved() noexcept
        {
            std::erase_if(cameras, [this](ManagedCamera const& camera)
                {
                    if (std::ranges::binary_search(entities, camera.entity, isBefore))
                    {
                        return false;
                    }

                    objectPool->destroyCamera(camera.camera);
                    return true;
                });
        }

        void createAdded() noexcept
        {
            const size_t previousCount = cameras.size();

            for (const Entity entity : entities)
            {
                const auto end = cameras.begin() + static_cast<std::ptrdiff_t>(previousCount);

                if (std::binary_search(cameras.begin(), end, ManagedCamera{ .entity = entity }, [](ManagedCamera const& a, ManagedCamera const& b) { return isBefore(a.entity, b.entity); }))
                {
                    continue;
                }

                cameras.push_back(ManagedCamera{
                    .entity = entity,
                    .camera = objectPool->createCamera({}, CameraDescriptor{ .objectInfo = { .name = std::format("Camera_{}", entity.index) } }, entity)
                });
            }

            std::ranges::sort(cameras, isBefore, &ManagedCamera::entity);
        }

        void updateSettings() noexcept
        {
            const ComponentTypeId componentType = ComponentDescriptor::get<CameraSettings>()->id;
            const auto sceneSize = renderManager->getSceneSize();

            candidates.clear();

            for (auto& managed : cameras)
            {
                void const* component = world->getRawComponent(managed.entity, componentType);
                Camera* camera = objectPool->getCamera(managed.camera);

                if ((component == nullptr) || (camera == nullptr))
                {
                    continue;
                }

                if (managed.isNew || (std::memcmp(managed.component, component, sizeof(CameraSettings)) != 0))
                {
                    std::memcpy(managed.component, component, sizeof(CameraSettings));
                    managed.settings = *static_cast<CameraSettings const*>(component);
                    managed.settings.sanitize();
                    managed.isNew = false;
                }

                CameraSettings const& settings = managed.settings;
                applyCameraSettings(settings, *camera);

                if (overrideCamera.isValid())
                {
                    camera->setActive(false);
                }

                if (!camera->isMainCamera())
                {
                    // The scene only does this for the main camera.
                    camera->setViewportSize(vec2{
                        static_cast<float>(sceneSize.width) * settings.viewport.extents.x(),
                        static_cast<float>(sceneSize.height) * settings.viewport.extents.y() });
                }

                if (settings.enabled && settings.isMainCamera)
                {
                    candidates.push_back(MainCameraCandidate{ .entity = managed.entity, .camera = managed.camera, .priority = settings.priority });
                }
            }
        }

        void updateMainCamera() noexcept
        {
            mainCamera = chooseMainCamera(candidates);

            if ((candidates.size() > 1ull) && !hasSeveralMainCameras)
            {
                logWarning(candidates.size(), " cameras are set as the main camera. Using the one with the highest priority.");
            }

            hasSeveralMainCameras = (candidates.size() > 1ull);

            if (overrideCamera.isValid())
            {
                return;
            }

            if (mainCamera.isValid())
            {
                sceneView->setMainCamera(mainCamera);
            }
            else if (appliedMainCamera.isValid() && (sceneView->getMainCameraHandle() == appliedMainCamera))
            {
                // It was destroyed or is no longer the main camera. One that was set by the game itself is left alone.
                sceneView->setMainCamera({});
            }

            appliedMainCamera = mainCamera;
        }
    };

    CameraManager::CameraManager()
        : m_pImpl(std::make_unique<Impl>())
    {

    }

    CameraManager::~CameraManager() = default;

    void CameraManager::setup(Authority<Engine> auth, ServiceProvider& services) noexcept
    {
        m_pImpl->objectPool = services.get<ObjectPool>();
        m_pImpl->renderManager = services.get<RenderManager>();
        m_pImpl->sceneView = services.get<SceneView>();
        m_pImpl->world = services.get<World>();

        LITL_FATAL_ASSERT_MSG((m_pImpl->objectPool != nullptr), "Failed to inject ObjectPool into CameraManager");
        LITL_FATAL_ASSERT_MSG((m_pImpl->renderManager != nullptr), "Failed to inject RenderManager into CameraManager");
        LITL_FATAL_ASSERT_MSG((m_pImpl->sceneView != nullptr), "Failed to inject SceneView into CameraManager");
        LITL_FATAL_ASSERT_MSG((m_pImpl->world != nullptr), "Failed to inject World into CameraManager");
    }

    void CameraManager::markActive(Authority<CameraSettingsSystem> auth, Entity entity) noexcept
    {
        m_pImpl->marked.push_back(entity);
    }

    void CameraManager::onPreRender(Authority<EngineCallbacks> auth) noexcept
    {
        m_pImpl->gatherEntities();
        m_pImpl->destroyRemoved();
        m_pImpl->createAdded();
        m_pImpl->updateSettings();
        m_pImpl->updateMainCamera();
    }

    CameraHandle CameraManager::getCamera(Entity entity) const noexcept
    {
        ManagedCamera const* managed = m_pImpl->find(entity);
        return (managed != nullptr) ? managed->camera : CameraHandle{};
    }

    CameraHandle CameraManager::getMainCamera() const noexcept
    {
        return m_pImpl->mainCamera;
    }

    void CameraManager::setOverrideCamera(CameraHandle camera) noexcept
    {
        m_pImpl->overrideCamera = camera;
    }
}
