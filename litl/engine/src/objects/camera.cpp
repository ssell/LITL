#include <format>

#include "litl-core/math/projection.hpp"
#include "litl-ecs/world.hpp"
#include "litl-engine/objects/objectPool.hpp"
#include "litl-engine/objects/camera.hpp"
#include "litl-engine/objects/renderTexture.hpp"
#include "litl-engine/ecs/components/transform.hpp"
#include "litl-engine/ecs/components/cameraRef.hpp"
#include "litl-engine/scene/scene.hpp"
#include "litl-engine/scene/sceneView.hpp"
#include "litl-engine/scene/sceneCameras.hpp"

namespace litl
{
    void Camera::create(Authority<ObjectPool> auth, CameraDescriptor const& descriptor, ObjectPool& objectPool, World& world, SceneView& sceneView, CameraHandle handle, Entity entity) noexcept
    {
        m_descriptor = descriptor;
        setPostProcessSettings(descriptor.postProcess);
        m_ownsEntity = entity.isNull();
        m_entity = m_ownsEntity ? world.createImmediate() : entity;
        m_pWorld = &world;
        m_pObjectPool = &objectPool;
        m_renderTextureHandle = m_descriptor.renderTexture;
        m_handle = handle;

        recalculateTanHalfFov();
        rebuildProjectionMatrix();

        if (m_ownsEntity)
        {
            world.addComponentsImmediate<Transform, CameraRef>(
                m_entity, 
                Transform{},
                CameraRef{ .handle = handle }
            );

            sceneView.track(m_entity, world.getComponent<Transform>(m_entity).value());
        }

        if (!m_descriptor.renderTexture.isValid())
        {
            // No render texture was assigned. Create one that tracks the swapchain.
            RenderTextureDescriptor rtDescriptor{
                .objectInfo = ObjectDescriptor {
                    .name = std::format("{}_RT", m_descriptor.objectInfo.name)
                },
                .sizePolicy = RenderTextureSizePolicy::SwapchainRelative,
                .output = m_descriptor.output
            };

            if (m_descriptor.type == CameraType::Standard)
            {
                rtDescriptor.colorComponent = getColorEnabled();
                rtDescriptor.depthComponent = getDepthEnabled();
            }
            else if (m_descriptor.type == CameraType::DepthOnly)
            {
                // Note that for DepthOnly we use D32_SFloat and not R32_SFloat.
                // The DepthOnly variant of the graphics pipelines are vertex shaders ONLY, with no fragment shader.
                // If we use R32_SFloat then it would force a fragment stage on every draw. 
                // Additionally shadow comparisons, such as SampleCmp and SamplerComparisonState, work on depth formats.
                rtDescriptor.colorComponent = false;
                rtDescriptor.depthComponent = true;
                rtDescriptor.depthFormat = DataFormat::D32_SFloat;
                rtDescriptor.depthComponentInTextureTable = true;
            }

            const RenderTextureHandle rtHandle = objectPool.createRenderTexture(rtDescriptor);

            if (rtHandle.isValid())
            {
                m_descriptor.renderTexture = rtHandle;
                m_renderTextureHandle = rtHandle;
                m_ownRenderTexture = rtHandle;
            }
            else
            {
                logError("Failed to create default render texture for Camera '", m_descriptor.objectInfo.name, "'");
            }
        }
    }

    void Camera::destroy(Authority<ObjectPool> auth) noexcept
    {
        if (m_pObjectPool != nullptr)
        {
            m_pObjectPool->destroyRenderTexture(m_ownRenderTexture);        // Does nothing if there is none
        }

        if (m_ownsEntity && (m_pWorld != nullptr) && m_pWorld->isAlive(m_entity))
        {
            // At the next sync point, which also removes it from the scene.
            m_pWorld->getCommandBuffer().destroyEntity(m_entity);
        }

        m_ownRenderTexture = {};
        m_ownsEntity = false;
        m_pObjectPool = nullptr;
        m_pWorld = nullptr;
    }

    CameraHandle Camera::getHandle() const noexcept
    {
        return m_handle;
    }

    void Camera::update(Authority<Scene> authority, mat4 worldMatrix) noexcept
    {
        m_worldMatrix = worldMatrix;
        m_viewMatrix = worldMatrix.inverted();
        m_viewProjMatrix = m_projMatrix * m_viewMatrix;
        m_invViewProjMatrix = m_viewProjMatrix.inverted();
        m_worldPosition = worldMatrix.position();
        m_forward = m_worldMatrix.forward().normalized();
        m_frustum = bounds::Frustum::fromViewProjection(
            m_viewProjMatrix, 
            bounds::FrustumExtractionOptions{
                .useInfiniteFar = m_isMain || (m_descriptor.output == RenderOutput::Editor)
            });
    }

    void Camera::rebuildProjectionMatrix() noexcept
    {
        switch (m_descriptor.projection)
        {
        case CameraProjection::Perspective:
            m_projMatrix = mat4::perspective(
                m_descriptor.perspective.fieldOfViewY,
                m_descriptor.perspective.aspectRatio,
                m_descriptor.zNear,
                m_descriptor.zFar);
            break;

        case CameraProjection::Orthographic:
            m_projMatrix = mat4::orthographic(
                m_descriptor.orthographic.left,
                m_descriptor.orthographic.right,
                m_descriptor.orthographic.bottom,
                m_descriptor.orthographic.top,
                m_descriptor.zNear,
                m_descriptor.zFar);
            break;
        }
    }

    void Camera::setAsMainCamera(Authority<SceneCameras> authority, bool main) noexcept
    {
        m_isMain = main;
    }

    bool Camera::isMainCamera() const noexcept
    {
        return m_isMain;
    }

    void Camera::setFieldOfView(float radians) noexcept
    {
        LITL_ASSERT_MSG((radians > 0.0f), "Camera field-of-view must be positive and greater than 0.", );
        m_descriptor.perspective.fieldOfViewY = radians;
        m_tanFovYHalf = std::tan(m_descriptor.perspective.fieldOfViewY * 0.5f);
        recalculateTanHalfFov();
        rebuildProjectionMatrix();
    }

    float Camera::getFieldOfView() const noexcept
    {
        return m_descriptor.perspective.fieldOfViewY;
    }

    void Camera::setProjection(CameraProjection projection) noexcept
    {
        m_descriptor.projection = projection;
        rebuildProjectionMatrix();
    }

    void Camera::setClipPlanes(float zNear, float zFar) noexcept
    {
        LITL_ASSERT_MSG((zFar > zNear), "The far plane of a camera must be further away than the near plane.", );
        m_descriptor.zNear = zNear;
        m_descriptor.zFar = zFar;
        rebuildProjectionMatrix();
    }

    void Camera::setViewport(ViewportDescriptor const& viewport) noexcept
    {
        m_descriptor.viewport = viewport;
    }

    void Camera::setViewportSize(vec2 viewport) noexcept
    {
        m_viewportSize = viewport;

        if (!isZero(viewport.y()))
        {
            m_descriptor.perspective.aspectRatio = (m_viewportSize.x() / m_viewportSize.y());
            recalculateTanHalfFov();            // The horizontal one depends on the aspect ratio, and shadows are fitted to it
            rebuildProjectionMatrix();
        }
    }

    float Camera::getAspectRatio() const noexcept
    {
        return m_descriptor.perspective.aspectRatio;
    }

    void Camera::setOrthographicBounds(float left, float right, float bottom, float top) noexcept
    {
        m_descriptor.orthographic.left = left;
        m_descriptor.orthographic.right = right;
        m_descriptor.orthographic.bottom = bottom;
        m_descriptor.orthographic.top = top;
        rebuildProjectionMatrix();
    }

    vec4 Camera::getOrthographicBounds() const noexcept
    {
        return { m_descriptor.orthographic.left, m_descriptor.orthographic.right, m_descriptor.orthographic.bottom, m_descriptor.orthographic.top };
    }

    mat4 const& Camera::getWorldMatrix() const noexcept
    {
        return m_worldMatrix;
    }

    mat4 const& Camera::getViewMatrix() const noexcept
    {
        return m_viewMatrix;
    }

    void Camera::setProjectionMatrix(mat4 const& projMatrix) noexcept
    {
        m_projMatrix = projMatrix;
    }

    mat4 const& Camera::getProjectionMatrix() const noexcept
    {
        return m_projMatrix;
    }

    mat4 const& Camera::getViewProjectionMatrix() const noexcept
    {
        return m_viewProjMatrix;
    }

    vec3 Camera::getWorldPosition() const noexcept
    {
        return m_worldPosition;
    }

    void Camera::setWorldPosition(vec3 position) noexcept
    {
        m_worldPosition = position;
        auto transform = m_pWorld->getComponent<Transform>(m_entity);
        
        if (transform.has_value())
        {
            transform->setPosition(m_worldPosition);                // todo handle if the camera is a child
            m_pWorld->setComponent<Transform>(m_entity, transform.value());
        }
    }

    void Camera::lookAt(vec3 target, vec3 up) noexcept
    {
        // lookToward performs a "just-to-be-safe" normalize, so no need to do so here.
        lookToward((target - m_worldPosition), up);
    }

    void Camera::lookToward(vec3 forward, vec3 up) noexcept
    {
        auto transform = m_pWorld->getComponent<Transform>(m_entity);

        if (transform.has_value())
        {
            transform->setRotation(quat::lookRotation(forward.normalizedSafe(), up));
            m_pWorld->setComponent<Transform>(m_entity, transform.value());
        }
    }

    bounds::Frustum const& Camera::getFrustum() const noexcept
    {
        return m_frustum;
    }

    Entity Camera::getEntity() const noexcept
    {
        return m_entity;
    }

    color const& Camera::getClearColor() const noexcept
    {
        return m_descriptor.clearColor;
    }

    void Camera::setClearColor(color const& clearColor) noexcept
    {
        m_descriptor.clearColor = clearColor;
    }

    bool Camera::getColorEnabled() const noexcept
    {
        return m_descriptor.type == CameraType::Standard;
    }

    bool Camera::getDepthEnabled() const noexcept
    {
        return (m_descriptor.type == CameraType::DepthOnly) || m_descriptor.depthEnabled;
    }

    RenderTextureHandle Camera::getRenderTextureHandle() const noexcept
    {
        return m_renderTextureHandle;
    }

    void Camera::setRenderTextureHandle(RenderTextureHandle handle) noexcept
    {
        m_renderTextureHandle = handle;
    }

    Ray Camera::screenPosToWorldRay(vec2 screenPos) const noexcept
    {
        return screenToWorldSpace(screenPos, m_viewportSize, m_invViewProjMatrix);
    }

    CameraDescriptor const& Camera::getDescriptor() const noexcept
    {
        return m_descriptor;
    }

    void Camera::setActive(bool active) noexcept
    {
        m_isActive = active;
    }

    bool Camera::getIsActive() const noexcept
    {
        return m_isActive;
    }

    RenderOutput Camera::getOutput() const noexcept
    {
        return m_descriptor.output;
    }

    void Camera::setOutputVisible(Authority<Scene> auth, bool visible) noexcept
    {
        m_isOutputVisible = visible;
    }

    bool Camera::isRendered() const noexcept
    {
        return m_isActive && m_isOutputVisible;
    }

    void Camera::setCameraPriority(uint32_t priority) noexcept
    {
        m_descriptor.priority = priority;
    }

    uint32_t Camera::getCameraPriority() const noexcept
    {
        return m_descriptor.priority;
    }

    CameraType Camera::getCameraType() const noexcept
    {
        return m_descriptor.type;
    }

    float Camera::getNear() const noexcept
    {
        return m_descriptor.zNear;
    }

    float Camera::getFar() const noexcept
    {
        return m_descriptor.zFar;
    }

    bool Camera::getShadowsEnabled() const noexcept
    {
        return m_descriptor.shadows.enabled;
    }

    void Camera::setShadowsEnabled(bool enabled) noexcept
    {
        m_descriptor.shadows.enabled = enabled;
    }

    void Camera::setShadowCascadeCount(uint32_t count) noexcept
    {
        m_descriptor.shadows.cascadeCount = count;
    }

    CameraProjection Camera::getProjection() const noexcept
    {
        return m_descriptor.projection;
    }

    vec3 Camera::getForward() const noexcept
    {
        return m_forward;
    }

    void Camera::recalculateTanHalfFov() noexcept
    {
        m_tanFovYHalf = std::tan(m_descriptor.perspective.fieldOfViewY * 0.5f);
        m_tanFovXHalf = m_tanFovYHalf * m_descriptor.perspective.aspectRatio;
    }

    float Camera::getTanFovXHalf() const noexcept
    {
        return m_tanFovXHalf;
    }

    float Camera::getTanFovYHalf() const noexcept
    {
        return m_tanFovYHalf;
    }

    void Camera::enableFeature(CameraFeatureFlagBits feature) noexcept
    {
        m_cameraFeatures |= feature;
    }

    void Camera::disableFeature(CameraFeatureFlag feature) noexcept
    {
        m_cameraFeatures &= ~feature;
    }

    CameraFeatureFlag Camera::getFeatures() const noexcept
    {
        return m_cameraFeatures;
    }

    void Camera::setPostProcessSettings(std::optional<PostProcessSettings> const& settings) noexcept
    {
        m_descriptor.postProcess = settings;

        if (m_descriptor.postProcess.has_value())
        {
            m_descriptor.postProcess->sanitize();
        }
    }

    std::optional<PostProcessSettings> const& Camera::getPostProcessSettings() const noexcept
    {
        return m_descriptor.postProcess;
    }
}