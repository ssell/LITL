#ifndef LITL_ENGINE_LIGHT_MANAGER_H__
#define LITL_ENGINE_LIGHT_MANAGER_H__

#include "litl-core/api.hpp"
#include "litl-core/authority.hpp"
#include "litl-core/math/types.hpp"
#include "litl-engine/lights/lightHandles.hpp"
#include "litl-engine/lights/directional/directionalLight.hpp"
#include "litl-engine/lights/shadows/pointShadows.hpp"

#include <memory>
#include <span>

namespace litl
{
    class Engine;
    class EngineCallbacks;
    class ServiceProvider;
    class GpuBuffer;
    class Camera;
    class DirectionalLightSystem;
    struct DirectionalLight;
    class PointLightSystem;
    class ShadowManager;
    struct PointLight;

    class LightManager
    {
    public:

        LITL_API LightManager();
        LITL_API ~LightManager();

        LightManager(LightManager const&) = delete;
        LightManager& operator=(LightManager const&) = delete;

        void setup(Authority<Engine> auth, ServiceProvider& services) noexcept;
        void destroy(Authority<Engine> auth) noexcept;
        /// <summary>
        /// Uploads the lights that were marked active. Must run after the world matrices of the frame were calculated.
        /// </summary>
        void onPreRender(Authority<EngineCallbacks> auth, uint32_t framesInFlight, uint32_t framesInFlightIndex) noexcept;

        /// <summary>
        /// Sets the current ambient RGB color, which is the luminance of the surroundings in nits (cd/m2).
        /// Roughly 5,000 to 15,000 for a daytime sky.
        /// </summary>
        /// <param name="rgb"></param>
        LITL_API void setAmbientColor(color rgb) noexcept;

        /// <summary>
        /// Marks the directional light attached to the specified entity as active this frame.
        /// Its direction is read from the world matrix of the entity later on, in onPreRender.
        /// </summary>
        void markActive(Authority<DirectionalLightSystem> auth, Entity entity, DirectionalLight const& light) noexcept;

        /// <summary>
        /// Marks the point light attached to the specified entity as active this frame.
        /// Its position is read from the world matrix of the entity later on, in onPreRender.
        /// </summary>
        void markActive(Authority<PointLightSystem> auth, Entity entity, PointLight const& light) noexcept;

        /// <summary>
        /// Retrieves the general light data buffer.
        /// This stores ambient light color and information for each light type (buffer, count, etc.).
        /// </summary>
        [[nodiscard]] LITL_API GpuBuffer const* getLightDataBuffer() const noexcept;

        /// <summary>
        /// Returns the number of tracked directional lights.
        /// </summary>
        [[nodiscard]] LITL_API uint32_t getDirectionalLightCount() const noexcept;

        /// <summary>
        /// Returns the number of tracked point lights.
        /// </summary>
        [[nodiscard]] LITL_API uint32_t getPointLightCount() const noexcept;

        /// <summary>
        /// Returns a copy of all directional light data and the entities they are attached to.
        /// </summary>
        [[nodiscard]] LITL_API std::span<DirectionalLightDataEntity const> getDirectionalLightData() const noexcept;

        /// <summary>
        /// Returns the point lights of this frame that want to cast shadows.
        /// </summary>
        [[nodiscard]] LITL_API std::span<PointShadowCandidate const> getPointShadowCandidates() const noexcept;

        /// <summary>
        /// Stores which layers of the point shadow pool a light uses. The light buffer is only copied to the GPU when the frame is rendered,
        /// so this can be called up to then. Lights have no shadow unless this is called for them, every frame.
        /// </summary>
        void setPointLightShadowIndex(Authority<ShadowManager> auth, uint32_t lightIndex, uint32_t shadowIndex) noexcept;

    private:

        struct Impl;
        std::unique_ptr<Impl> m_pImpl;
    };
}

#endif