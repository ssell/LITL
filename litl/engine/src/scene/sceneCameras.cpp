#include <algorithm>

#include "litl-engine/scene/sceneCameras.hpp"
#include "litl-engine/objects/objectPool.hpp"
#include "litl-engine/objects/camera.hpp"

namespace litl
{
    void SceneCameras::setup(ObjectPool* objectPool) noexcept
    {
        m_pObjectPool = objectPool;
    }

    void SceneCameras::update() noexcept
    {
        m_cameraHandles.clear();
        m_cameras.clear();

        m_pObjectPool->getAllCameraHandles(m_cameraHandles);

        for (auto handle : m_cameraHandles)
        {
            auto* camera = m_pObjectPool->getCamera(handle);

            if (camera != nullptr)
            {
                m_cameras.push_back(camera);
            }
        }

        std::sort(m_cameras.begin(), m_cameras.end(), [](Camera* a, Camera* b) -> bool { 
            if (a->getCameraPriority() != b->getCameraPriority())
            {
                return a->getCameraPriority() < b->getCameraPriority();
            }

            // With the same priority the main camera is drawn over the others, and otherwise the order must at least not change between frames.
            return (a->isMainCamera() != b->isMainCamera()) ? b->isMainCamera() : (a->getHandle().index < b->getHandle().index);
        });
    }

    void SceneCameras::setMainCamera(CameraHandle handle) noexcept
    {
        if (m_mainCameraHandle == handle)
        {
            return;
        }

        for (auto* camera : m_cameras)
        {
            camera->setAsMainCamera({}, false);
        }

        m_mainCameraHandle = handle;
        auto* mainCamera = m_pObjectPool->getCamera(handle);

        if (mainCamera != nullptr)
        {
            mainCamera->setAsMainCamera({}, true);
        }
    }

    CameraHandle SceneCameras::getMainCameraHandle() const noexcept
    {
        return m_mainCameraHandle;
    }

    Camera* SceneCameras::getMainCamera() const noexcept
    {
        auto handle = getMainCameraHandle();
        return m_pObjectPool->getCamera(handle);
    }

    std::span<Camera*> SceneCameras::getCameras() noexcept
    {
        return m_cameras;
    }
}