#ifndef LITL_ENGINE_LIGHTS_SHADOW_MANAGER_H__
#define LITL_ENGINE_LIGHTS_SHADOW_MANAGER_H__

#include <memory>
#include <optional>
#include <span>

#include "litl-core/authority.hpp"
#include "litl-engine/objects/objectHandles.hpp"
#include "litl-engine/lights/shadows/shadowView.hpp"
#include "litl-engine/lights/shadows/shadowRenderViewData.hpp"

namespace litl
{
    class Engine;
    class EngineCallbacks;
    class ServiceProvider;
    class Camera;

    struct FrameData;

    class ShadowManager
    {
    public:

        ShadowManager();
        ~ShadowManager();

        ShadowManager(ShadowManager const&) = delete;
        ShadowManager& operator=(ShadowManager const&) = delete;

        void setup(Authority<Engine> auth, ServiceProvider& services) noexcept;
        void destroy(Authority<Engine> auth) noexcept;
        void onPreRender(Authority<EngineCallbacks> auth, FrameData const& frame) noexcept;

        [[nodiscard]] static bool cameraValidForShadows(Camera const* camera) noexcept;
        [[nodiscard]] std::span<ShadowView const> getShadowViews() const noexcept;
        [[nodiscard]] ShadowView const* getShadowView(uint32_t index) const noexcept;
        [[nodiscard]] ShadowRenderViewData const& getCameraShadowData(uint32_t cameraSlot) const noexcept;
        [[nodiscard]] uint64_t getCameraShadowDataAddress(uint32_t cameraSlot) const noexcept;
        [[nodiscard]] TextureHandle getDirectionalShadowTexture() const noexcept;

        /// <summary>
        /// The texture array with the point light shadows. Invalid until the first point light casts a shadow.
        /// </summary>
        [[nodiscard]] TextureHandle getPointShadowTexture() const noexcept;

    private:

        struct Impl;
        std::unique_ptr<Impl> m_pImpl;
    };
}

#endif