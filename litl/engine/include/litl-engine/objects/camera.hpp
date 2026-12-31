#ifndef LITL_ENGINE_OBJECTS_CAMERA_H__
#define LITL_ENGINE_OBJECTS_CAMERA_H__

#include <optional>

#include "litl-core/api.hpp"
#include "litl-core/authority.hpp"
#include "litl-core/math/types.hpp"
#include "litl-core/math/bounds.hpp"
#include "litl-core/reflection.hpp"
#include "litl-ecs/entity/entity.hpp"
#include "litl-engine/constants.hpp"
#include "litl-engine/objects/objectDescriptor.hpp"
#include "litl-engine/objects/objectHandles.hpp"
#include "litl-engine/render/cameraTargets.hpp"
#include "litl-engine/render/postProcessSettings.hpp"
#include "litl-engine/render/renderOutput.hpp"

namespace litl
{
    class ObjectPool;
    class Scene;
    class SceneView;
    class SceneCameras;
    class World;

    /// <summary>
    /// Order in which a camera is drawn. Higher values are drawn last so that they are drawn over earlier/lower priority cameras.
    /// The main camera, for reference, is by default set to Medium.
    /// </summary>
    enum class CameraPriority : uint32_t
    {
        Low = 100u,
        Medium = 500u,
        High = 1000u
    };

    static_assert(static_cast<uint32_t>(CameraPriority::High) > static_cast<uint32_t>(CameraPriority::Medium));
    static_assert(static_cast<uint32_t>(CameraPriority::Medium) > static_cast<uint32_t>(CameraPriority::Low));

    enum class CameraProjection : uint32_t
    {
        Perspective = 0u,
        Orthographic = 1u
    };
    
    enum class CameraType : uint8_t
    {
        Standard = 0u,
        DepthOnly = 1u
    };

    /// <summary>
    /// Series of fields related to configuring a perspective projection.
    /// </summary>
    struct PerspectiveDescriptor
    {
        /// <summary>
        /// The field-of-view on the y-axis in radians.
        /// </summary>
        float fieldOfViewY = degreesToRadians(60.0f);

        /// <summary>
        /// The aspect ratio of the perspective projection.
        /// This should be render target (width / height).
        /// 
        /// If the camera is the main camera, then this is set automatically to match the swapchain render target.
        /// </summary>
        float aspectRatio = 1.0f;
    };

    /// <summary>
    /// Series of fields related to configuring an orthographic projection.
    /// </summary>
    struct OrthographicDescriptor
    {
        /// <summary>
        /// The left side of the frustum.
        /// </summary>
        float left = -10.0f;

        /// <summary>
        /// The right side of the frustum.
        /// </summary>
        float right = 10.0f;

        /// <summary>
        /// The bottom of the frustum.
        /// </summary>
        float bottom = -10.0f;

        /// <summary>
        /// The top of the frustum.
        /// </summary>
        float top = 10.0f;
    };

    /// <summary>
    /// Defines the screen-space viewport of the camera. 
    /// All values are in normalized screen-space and stretches from the origin at the upper-left corner (0,0) to the lower-right corner (1,1).
    /// </summary>
    struct ViewportDescriptor
    {
        /// <summary>
        /// Origin of the camera viewport on the screen in normalized space where (0,0) is the upper-left corner and (1,1) is the lower-right.
        /// </summary>
        vec2 offset{ 0.0f, 0.0f };

        /// <summary>
        /// Size of the camera viewport on the screen in normalized space where (1,1) represents the entire screen.
        /// </summary>
        vec2 extents{ 1.0f, 1.0f };
    };

    struct CameraShadowSettings
    {
        bool enabled{ false };
        uint32_t cascadeCount{ 1u };
    };

    struct CameraDescriptor
    {
        ObjectDescriptor objectInfo{};

        /// <summary>
        /// Which image the camera is part of. Only the editor has more than one.
        /// </summary>
        RenderOutput output{ RenderOutput::Game };

        /// <summary>
        /// 
        /// </summary>
        CameraType type{ CameraType::Standard };

        /// <summary>
        /// The projection type that the camera is using.
        /// </summary>
        CameraProjection projection = CameraProjection::Perspective;

        /// <summary>
        /// Relevant settings if the projection is set to Perspective.
        /// </summary>
        PerspectiveDescriptor perspective{};

        /// <summary>
        /// Relevant settings if the projection is set to Orthographic.
        /// </summary>
        OrthographicDescriptor orthographic{};

        /// <summary>
        /// Camera viewport on the screen.
        /// </summary>
        ViewportDescriptor viewport{};

        /// <summary>
        /// The color the render target is set to at the start of each frame.
        /// </summary>
        color clearColor = colors::Black;            // Not affected by the exposure of the camera, like unlit materials.

        /// <summary>
        /// The near clip-plane of the frustum in world units.
        /// </summary>
        float zNear = 0.01f;

        /// <summary>
        /// The far clip-plane of the frustum in world units.
        /// </summary>
        float zFar = 1000.0f;

        /// <summary>
        /// Does this camera render out to a depth texture?
        /// </summary>
        bool depthEnabled{ true };

        /// <summary>
        /// Optional render texture for the camera to draw to.
        /// If this is not specified then a default render texture will be made that tracks the size of the swapchain.
        /// </summary>
        RenderTextureHandle renderTexture{};

        /// <summary>
        /// The priority level for the camera.
        /// Cameras with a lower level are processed first.
        /// </summary>
        uint32_t priority = static_cast<uint32_t>(CameraPriority::Medium);

        CameraShadowSettings shadows{};

        /// <summary>
        /// Exposure, tone mapping, and post effects of the camera. If not set, then EngineConfiguration::postProcess is used.
        /// </summary>
        std::optional<PostProcessSettings> postProcess{};
    };

    class Camera
    {
    public:

        /// <summary>
        /// 
        /// </summary>
        /// <param name="auth"></param>
        /// <param name="descriptor"></param>
        /// <param name="world"></param>
        /// <param name="handle"></param>
        /// <param name="entity">The entity to attach the camera to, which must have a Transform. If null then the camera creates its own, and destroys it as well.</param>
        void create(Authority<ObjectPool> auth, CameraDescriptor const& descriptor, ObjectPool& objectPool, World& world, SceneView& sceneView, CameraHandle handle, Entity entity) noexcept;

        /// <summary>
        /// 
        /// </summary>
        /// <param name="auth"></param>
        void destroy(Authority<ObjectPool> auth) noexcept;

        /// <summary>
        /// Returns the handle that points to this camera instance.
        /// </summary>
        [[nodiscard]] LITL_API CameraHandle getHandle() const noexcept;

        /// <summary>
        /// Updates the cameras view matrix, world position, etc. with the provided world matrix.
        /// </summary>
        /// <param name="worldMatrix"></param>
        void update(Authority<Scene> authority, mat4 worldMatrix) noexcept;

        /// <summary>
        /// Sets this camera if it is or is not the main camera.
        /// </summary>
        /// <param name="authority"></param>
        /// <param name="main"></param>
        void setAsMainCamera(Authority<SceneCameras> authority, bool main) noexcept;

        /// <summary>
        /// Is this camera the current main camera?
        /// </summary>
        [[nodiscard]] LITL_API bool isMainCamera() const noexcept;

        /// <summary>
        /// Sets the y-axis field-of-view (in radians) for the camera.
        /// Only relevant for perspective projections. 
        /// </summary>
        /// <param name="radians"></param>
        LITL_API void setFieldOfView(float radians) noexcept;

        /// <summary>
        /// Retrieves the y-axis field-of-view (in radians) for the camera.
        /// Only relevant for perspective projections.
        /// </summary>
        [[nodiscard]] LITL_API float getFieldOfView() const noexcept;

        /// <summary>
        /// Sets the type of projection used by the camera.
        /// </summary>
        LITL_API void setProjection(CameraProjection projection) noexcept;

        /// <summary>
        /// Sets the distances of the near and far clip planes, in world units. The far one must be further away than the near one.
        /// </summary>
        LITL_API void setClipPlanes(float zNear, float zFar) noexcept;

        /// <summary>
        /// Sets which part of the screen the camera draws to. Not the size in pixels, for that see setViewportSize.
        /// </summary>
        LITL_API void setViewport(ViewportDescriptor const& viewport) noexcept;

        /// <summary>
        /// Updates the viewport size and aspect ratio.
        /// </summary>
        LITL_API void setViewportSize(vec2 size) noexcept;

        /// <summary>
        /// Gets the aspect ratio (width/height) of the camera.
        /// Only relevant for perspective projections.
        /// </summary>
        [[nodiscard]] LITL_API float getAspectRatio() const noexcept;

        /// <summary>
        /// Sets the orthographic projection bounds of the camera.
        /// Only relevant for orthographic projections.
        /// </summary>
        /// <param name="left"></param>
        /// <param name="right"></param>
        /// <param name="bottom"></param>
        /// <param name="top"></param>
        LITL_API void setOrthographicBounds(float left, float right, float bottom, float top) noexcept;

        /// <summary>
        /// Retrieves the orthographic bounds (left, right, bottom, top) of the camera.
        /// Only relevant for orthographic projections.
        /// </summary>
        [[nodiscard]] LITL_API vec4 getOrthographicBounds() const noexcept;

        /// <summary>
        /// Retrieves the world matrix of the camera.
        /// This may be up to one frame old as it is updated only once during PreRender.
        /// </summary>
        LITL_API mat4 const& getWorldMatrix() const noexcept;
        
        /// <summary>
        /// Retrieves the view matrix of the camera.
        /// This may be up to one frame old as it is updated only once during PreRender.
        /// </summary>
        LITL_API mat4 const& getViewMatrix() const noexcept;

        /// <summary>
        /// Sets the projection matrix of the camera.
        /// This may take up to a frame to propagate to the view-projection matrix and frustum
        /// as the camera is updated only once per frame during PreRender.
        /// </summary>
        /// <param name="projMatrix"></param>
        LITL_API void setProjectionMatrix(mat4 const& projMatrix) noexcept;

        /// <summary>
        /// Retrieves the projection matrix of the camera.
        /// </summary>
        [[nodiscard]] LITL_API mat4 const& getProjectionMatrix() const noexcept;

        /// <summary>
        /// Retrieves the view-projection matrix of the camera.
        /// This may be up to one frame old as it is updated only once during PreRender.
        /// </summary>
        [[nodiscard]] LITL_API mat4 const& getViewProjectionMatrix() const noexcept;

        /// <summary>
        /// Retrieves the world position of the camera.
        /// This may be up to one frame old as it is updated only once during PreRender.
        /// </summary>
        [[nodiscard]] LITL_API vec3 getWorldPosition() const noexcept;

        /// <summary>
        /// Forcibly overrides the cameras world position.
        /// </summary>
        LITL_API void setWorldPosition(vec3 position) noexcept;

        /// <summary>
        /// Rotates the camera so it is looking at the specified position.
        /// </summary>
        /// <param name="target">The world-space point to look at.</param>
        /// <param name="up">The normalized up vector.</param>
        LITL_API void lookAt(vec3 target, vec3 up) noexcept;

        /// <summary>
        /// Rotates the camera so it is looking along the specified forward vector.
        /// </summary>
        /// <param name="forward"></param>
        /// <param name="up"></param>
        LITL_API void lookToward(vec3 forward, vec3 up) noexcept;

        /// <summary>
        /// Retrieves the viewing frustum of the camera.
        /// This may be up to one frame old as it is updated only once during PreRender.
        /// </summary>
        [[nodiscard]] LITL_API bounds::Frustum const& getFrustum() const noexcept;

        /// <summary>
        /// Retrieves the entity that represents this camera in the world.
        /// </summary>
        [[nodiscard]] LITL_API Entity getEntity() const noexcept;

        /// <summary>
        /// Returns the clear color of the camera.
        /// </summary>
        [[nodiscard]] LITL_API color const& getClearColor() const noexcept;

        /// <summary>
        /// Sets the clear color of the camera.
        /// </summary>
        LITL_API void setClearColor(color const& clearColor) noexcept;

        /// <summary>
        /// Returns whether or not the camera renders out color values.
        /// </summary>
        [[nodiscard]] LITL_API bool getColorEnabled() const noexcept;

        /// <summary>
        /// Returns whether or not the camera renders out depth values.
        /// </summary>
        [[nodiscard]] LITL_API bool getDepthEnabled() const noexcept;

        /// <summary>
        /// Retrieves the render texture that the camera is rendering to.
        /// If this is not set, then the camera is rendering to the swapchain.
        /// </summary>
        [[nodiscard]] LITL_API RenderTextureHandle getRenderTextureHandle() const noexcept;

        /// <summary>
        /// Sets the render texture that the camera is rendering to.
        /// </summary>
        LITL_API void setRenderTextureHandle(RenderTextureHandle handle) noexcept;

        /// <summary>
        /// Converts the provided 2D screen-space position into a world-space ray whose origin is on the near plane and points towards the far plane.
        /// </summary>
        [[nodiscard]] LITL_API Ray screenPosToWorldRay(vec2 screenPos) const noexcept;

        /// <summary>
        /// Retrieves the descriptor that was used to create this camera.
        /// </summary>
        [[nodiscard]] LITL_API CameraDescriptor const& getDescriptor() const noexcept;

        /// <summary>
        /// Sets whether this camera is active or not. Cameras that are not active will not draw to their target.
        /// </summary>
        LITL_API void setActive(bool active) noexcept;

        /// <summary>
        /// Returns if this camera is marked active.
        /// </summary>
        [[nodiscard]] LITL_API bool getIsActive() const noexcept;

        /// <summary>
        /// Returns which image the camera is part of.
        /// </summary>
        [[nodiscard]] LITL_API RenderOutput getOutput() const noexcept;

        /// <summary>
        /// Sets if anyone can see the output of the camera. Updated once per frame during PreRender.
        /// </summary>
        void setOutputVisible(Authority<Scene> auth, bool visible) noexcept;

        /// <summary>
        /// Is the camera drawn this frame? It has to be active, and its output has to be visible.
        /// </summary>
        [[nodiscard]] LITL_API bool isRendered() const noexcept;

        /// <summary>
        /// Sets the camera priority level. Higher values are drawn last so that they are drawn over earlier/lower priority cameras.
        /// </summary>
        LITL_API void setCameraPriority(uint32_t priority) noexcept;

        /// <summary>
        /// Retrieves the camera priority level. Higher values are drawn last so that they are drawn over earlier/lower priority cameras.
        /// </summary>
        [[nodiscard]] LITL_API uint32_t getCameraPriority() const noexcept;

        /// <summary>
        /// Retrieves the type of camera this was created as.
        /// </summary>
        [[nodiscard]] LITL_API CameraType getCameraType() const noexcept;

        /// <summary>
        /// Returns the near clip distance for the camera.
        /// </summary>
        /// <returns></returns>
        [[nodiscard]] LITL_API float getNear() const noexcept;

        /// <summary>
        /// Returns the far clip distance for the camera.
        /// </summary>
        /// <returns></returns>
        [[nodiscard]] LITL_API float getFar() const noexcept;

        /// <summary>
        /// Returns if shadow maps should be generated for this camera.
        /// </summary>
        [[nodiscard]] LITL_API bool getShadowsEnabled() const noexcept;

        /// <summary>
        /// Sets if shadow maps should be generated for this camera.
        /// </summary>
        LITL_API void setShadowsEnabled(bool enabled) noexcept;

        /// <summary>
        /// Sets the number of cascades of the directional shadows, on the range [1, constants::MaxShadowCascades].
        /// </summary>
        LITL_API void setShadowCascadeCount(uint32_t count) noexcept;

        /// <summary>
        /// Returns the type of projection used by the camera.
        /// </summary>
        [[nodiscard]] LITL_API CameraProjection getProjection() const noexcept;

        /// <summary>
        /// Returns the normalized forward vector of the camera.
        /// </summary>
        /// <returns></returns>
        [[nodiscard]] LITL_API vec3 getForward() const noexcept;

        /// <summary>
        /// 
        /// </summary>
        [[nodiscard]] LITL_API float getTanFovXHalf() const noexcept;

        /// <summary>
        /// 
        /// </summary>
        [[nodiscard]] LITL_API float getTanFovYHalf() const noexcept;

        /// <summary>
        /// Enables the specified feature on the camera.
        /// </summary>
        LITL_API void enableFeature(CameraFeatureFlagBits feature) noexcept;

        /// <summary>
        /// Disables the specified feature on the camera if it is enabled.
        /// </summary>
        LITL_API void disableFeature(CameraFeatureFlag feature) noexcept;

        /// <summary>
        /// Returns all enabled features on this camera.
        /// </summary>
        [[nodiscard]] LITL_API CameraFeatureFlag getFeatures() const noexcept;

        /// <summary>
        /// Sets the post process settings of this camera. Out of range values are clamped.
        /// Pass std::nullopt to go back to EngineConfiguration::postProcess.
        /// </summary>
        LITL_API void setPostProcessSettings(std::optional<PostProcessSettings> const& settings) noexcept;

        /// <summary>
        /// Returns the settings of this camera, or std::nullopt if it uses EngineConfiguration::postProcess.
        /// </summary>
        [[nodiscard]] LITL_API std::optional<PostProcessSettings> const& getPostProcessSettings() const noexcept;

    private:

        void recalculateTanHalfFov() noexcept;

        /// <summary>
        /// Rebuilds the projection matrix.
        /// </summary>
        void rebuildProjectionMatrix() noexcept;

        /// <summary>
        /// The descriptor that created this camera.
        /// </summary>
        CameraDescriptor m_descriptor{};

        /// <summary>
        /// The culling frustum. Updated once per frame during PreRender.
        /// </summary>
        bounds::Frustum m_frustum{};

        /// <summary>
        /// The world matrix of the camera. Updated once per frame during PreRender.
        /// </summary>
        mat4 m_worldMatrix{};

        /// <summary>
        /// The view matrix (inverse world matrix) of the camera. Updated once per frame during PreRender.
        /// </summary>
        mat4 m_viewMatrix{};

        /// <summary>
        /// The projection matrix of the camera.
        /// </summary>
        mat4 m_projMatrix{};

        /// <summary>
        /// The view-projection matrix (projection * view). Updated once per frame during PreRender.
        /// </summary>
        mat4 m_viewProjMatrix{};

        /// <summary>
        /// The inverted view-projection matrix.
        /// </summary>
        mat4 m_invViewProjMatrix{};

        /// <summary>
        /// The current world-space position of the camera. Updated once per frame during PreRender.
        /// </summary>
        vec3 m_worldPosition{};

        /// <summary>
        /// The normalized forward vector of the camera. Updated once per frame during PreRender.
        /// </summary>
        vec3 m_forward{};

        /// <summary>
        /// Size of the viewport/screen.
        /// </summary>
        vec2 m_viewportSize{};

        /// <summary>
        /// The world that created this camera.
        /// </summary>
        World* m_pWorld{ nullptr };

        /// <summary>
        /// The entity associated with this camera.
        /// </summary>
        Entity m_entity{};

        bool m_isOutputVisible{ true };

        /// <summary>
        /// Did the camera create its entity itself?
        /// </summary>
        bool m_ownsEntity{ false };

        /// <summary>
        /// The render texture that the camera created itself, if it was not given one.
        /// </summary>
        RenderTextureHandle m_ownRenderTexture{};

        /// <summary>
        /// Only for destroying the above.
        /// </summary>
        ObjectPool* m_pObjectPool{ nullptr };

        /// <summary>
        /// Handle that points to this camera instance.
        /// </summary>
        CameraHandle m_handle{};

        /// <summary>
        /// Active render texture handle.
        /// This may not be the texture that the camera was created with if the camera was set as the main camera.
        /// Unsetting the camera as the main camera will return it to its original render texture.
        /// </summary>
        RenderTextureHandle m_renderTextureHandle{};

        /// <summary>
        /// Is this camera the current main camera?
        /// </summary>
        bool m_isMain{ false };

        /// <summary>
        /// Is this camera currently drawing?
        /// </summary>
        bool m_isActive{ true };

        /// <summary>
        /// tan²(fovX/2), used for shadow spheres.
        /// </summary>
        float m_tanFovXHalf{ 0.0f };

        /// <summary>
        /// tan²(fovY/2), used for shadow spheres.
        /// </summary>
        float m_tanFovYHalf{ 0.0f };

        /// <summary>
        /// Optional features enabled for this camera.
        /// </summary>
        CameraFeatureFlag m_cameraFeatures{ CameraFeatureFlagBits::None };
    };
}

LITL_DESCRIBE_ENUM(litl::CameraProjection,
    LITL_ENUM_VALUE(Perspective, "Perspective"),
    LITL_ENUM_VALUE(Orthographic, "Orthographic"));

LITL_DESCRIBE(litl::OrthographicDescriptor,
    LITL_FIELD(left, { .unit = "m" }),
    LITL_FIELD(right, { .unit = "m" }),
    LITL_FIELD(bottom, { .unit = "m" }),
    LITL_FIELD(top, { .unit = "m" }));

LITL_DESCRIBE(litl::ViewportDescriptor,
    LITL_FIELD(offset, { .min = 0.0f, .max = 1.0f }),
    LITL_FIELD(extents, { .min = 0.0f, .max = 1.0f }));

LITL_DESCRIBE(litl::CameraShadowSettings,
    LITL_FIELD(enabled),
    LITL_FIELD(cascadeCount, { .min = 1.0f, .max = static_cast<float>(litl::constants::MaxShadowCascades) }));

#endif