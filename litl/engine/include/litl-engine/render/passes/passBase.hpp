#ifndef LITL_ENGINE_RENDER_PASS_BASE_H__
#define LITL_ENGINE_RENDER_PASS_BASE_H__

#include "litl-engine/render/renderPassContext.hpp"

namespace litl
{
    class ServiceProvider;
    class RenderManager;
    class ObjectPool;

    class PassBase
    {
    public:

        PassBase(PassBase const&) = delete;
        PassBase& operator=(PassBase const&) = delete;

        PassBase() = default;
        virtual ~PassBase() = default;

        virtual void setup(ServiceProvider& services, RenderManager& renderManager, ObjectPool& objectPool) noexcept = 0;
        virtual void destroy() noexcept = 0;
        virtual void process(RenderPassContext const& context) noexcept = 0;
    };
}

#endif