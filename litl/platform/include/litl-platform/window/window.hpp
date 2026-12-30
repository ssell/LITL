#ifndef LITL_PLATFORM_WINDOW_H__
#define LITL_PLATFORM_WINDOW_H__

#include <span>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "litl-core/api.hpp"
#include "litl-core/authority.hpp"
#include "litl-platform/nativeWindowHandle.hpp"
#include "litl-platform/window/windowCallbacks.hpp"

namespace litl
{
    /// <summary>
    /// Explicitly not defined in litl-platform, but instead is defined in the implementation (litl-platform-glfw, etc.)
    /// </summary>
    struct WindowContext;
    struct WindowConfiguration;
    class Platform;

    /// <summary>
    /// Current state of the window.
    /// </summary>
    enum class WindowState : uint32_t
    {
        Unknown = 0u,
        Open = 1u,
        Minimized = 2u,
        Closed = 3u
    };

    /// <summary>
    /// Operations provided by the platform implementation.
    /// </summary>
    struct WindowOps
    {
        bool (*open)(WindowContext*, std::string const&, uint32_t, uint32_t);
        void (*close)(WindowContext*);
        void (*destroy)(WindowContext*);
        bool (*closeRequested)(WindowContext*);
        WindowState(*getState)(WindowContext*);
        uint32_t(*getFrameBufferWidth)(WindowContext*);
        uint32_t(*getFrameBufferHeight)(WindowContext*);
        float (*getAspectRatio)(WindowContext*);
        bool (*isMinimized)(WindowContext*);
        NativeWindowHandle (*getNativeWindowHandle)(WindowContext*);
        void (*onResize)(WindowContext*, uint32_t, uint32_t);
        void (*pollForEvents)(WindowContext*);
        void (*blockForEvents)(WindowContext*, float);
    };

    class Window final
    {
    public:

        LITL_API Window();
        LITL_API ~Window();

        Window(Window const&) = delete;
        Window& operator=(Window const&) = delete;

        [[nodiscard]] LITL_API bool setup(WindowOps const* operations, WindowContext* context) noexcept;
        void prepare(Authority<Platform> auth, WindowConfiguration const& config) noexcept;
        [[nodiscard]] LITL_API bool open(std::string const& title, uint32_t width, uint32_t height) noexcept;
        LITL_API void close() const noexcept;
        LITL_API void destroy() noexcept;

        /// <summary>
        /// Triggers the callbacks for everything that happened since the last call.
        /// The collections are called in order, and once an event is consumed it does not reach the ones after.
        /// </summary>
        LITL_API void triggerCallbacks(ServiceProvider& services, std::span<WindowCallbacks* const> callbacks) noexcept;

        [[nodiscard]] LITL_API bool closeRequested() noexcept;
        [[nodiscard]] LITL_API WindowState getState() const noexcept;
        [[nodiscard]] LITL_API uint32_t getFrameBufferWidth() const noexcept;
        [[nodiscard]] LITL_API uint32_t getFrameBufferHeight() const noexcept;
        [[nodiscard]] LITL_API float getAspectRatio() const noexcept;
        [[nodiscard]] LITL_API bool isMinimized() const noexcept;
        [[nodiscard]] LITL_API NativeWindowHandle getNativeWindowHandle() const noexcept;
        LITL_API void onResize(uint32_t width, uint32_t height) noexcept;
        LITL_API void pollForEvents() const noexcept;
        LITL_API void blockForEvents(float timeoutSeconds = 0.0f) const noexcept;
        [[nodiscard]] LITL_API WindowContext* getContext() noexcept;

    private:

        void addDeferredCallbackEvent(WindowCallbackType type) noexcept;

        WindowOps const* m_pOps{ nullptr };
        WindowContext* m_pContext{ nullptr };
        std::vector<WindowCallbackType> m_deferredCallbackEvents;
        std::vector<WindowCallbackType> m_deferredCallbackEventsCopy;
        std::mutex m_deferredCallbacksMutex{};
        bool m_windowSizeDirty{ false };
    };
}

#endif