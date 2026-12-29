#ifndef LITL_ENGINE_SCENE_MANAGER_H__
#define LITL_ENGINE_SCENE_MANAGER_H__

#include <span>

#include "litl-core/api.hpp"
#include "litl-core/impl.hpp"
#include "litl-core/authority.hpp"
#include "litl-engine/scene/sceneConfiguration.hpp"

namespace litl
{
    class Engine;
    class EngineCallbacks;
    class World;
    class ServiceProvider;
    class Scene;
    struct EntityChange;

    /// <summary>
    /// Provides a public interface to the game scene(s).
    /// </summary>
    class SceneManager
    {
    public:

        LITL_API SceneManager();
        LITL_API ~SceneManager();

        SceneManager(SceneManager const&) = delete;
        SceneManager& operator=(SceneManager const&) = delete;

        void setup(Authority<Engine> authority, ServiceProvider& services) noexcept;
        LITL_API void createScene(SceneConfiguration const& config) noexcept;
        [[nodiscard]] LITL_API uint32_t getSceneCount() const noexcept;
        [[nodiscard]] LITL_API uint32_t getActiveSceneIndex() const noexcept;
        [[nodiscard]] LITL_API Scene* getActiveScene() noexcept;
        LITL_API void setActiveScene(uint32_t index) noexcept;

        void processEntityChanges(Authority<EngineCallbacks> authority, World& world, std::span<EntityChange const> entityChanges) noexcept;
        void onPreRender(Authority<EngineCallbacks> authority, World& world) noexcept;

    protected:

    private:

        struct Impl;
        ImplPtr<Impl, 256> m_impl;
    };
}

#endif