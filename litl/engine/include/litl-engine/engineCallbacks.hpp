#ifndef LITL_ENGINE_CALLBACKS_H__
#define LITL_ENGINE_CALLBACKS_H__

#include <memory>

#include "litl-core/authority.hpp"
#include "litl-core/impl.hpp"

namespace litl
{
    class Engine;
    class ServiceProvider;
    struct BootstrapCallbacks;
    struct FrameCallbacks;
    class InputCallbacks;
    class WindowCallbacks;

    class EngineCallbacks
    {
    public:

        EngineCallbacks();
        ~EngineCallbacks();

        EngineCallbacks(EngineCallbacks const&) = delete;
        EngineCallbacks& operator=(EngineCallbacks const&) = delete;

        void setup(Authority<Engine> authority, ServiceProvider& services, BootstrapCallbacks const& userCallbacks) noexcept;
        void prepare(Authority<Engine> authority, ServiceProvider& services) noexcept;

        // The callbacks of the engine itself. Those of the user are kept separate, so that they can be skipped.
        std::shared_ptr<FrameCallbacks> getFrameCallbacks() noexcept;
        std::shared_ptr<InputCallbacks> getInputCallbacks() noexcept;
        std::shared_ptr<WindowCallbacks> getWindowCallbacks() noexcept;

    private:

        struct Impl;
        ImplPtr<Impl, 256> m_impl;
    };
}

#endif