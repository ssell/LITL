#ifndef LITL_PLATFORM_WINDOW_CALLBACKS_H__
#define LITL_PLATFORM_WINDOW_CALLBACKS_H__

#include <cstdint>
#include <memory>

#include "litl-core/api.hpp"
#include "litl-core/authority.hpp"
#include "litl-core/constants.hpp"
#include "litl-core/inlineFunc.hpp"

namespace litl
{
    class Platform;
    class Window;
    class ServiceProvider;
    using WindowCallbackId = uint32_t;

    enum class WindowCallbackType : uint8_t
    {
        Unknown = 0u,
        Opened = 1u,
        Closed = 2u,
        Minimized = 3u,
        Restored = 4u,
        Resized = 5u
    };

    enum class WindowCallbackResult : uint8_t
    {
        Continue = 0u,                  // Keep propagating and processing callbacks for this event type.
        Consume = 1u,                   // Stop propagating and processing callbacks for this event type for the frame.
        ContinueAndRemove = 2u,         // Keep propagating and processing callbacks, and remove this callback.
        ConsumeAndRemove = 3u           // Stop propagating and processing callbacks for this event type for the frame, and remove this callback.
    };

    enum class WindowCallbackPriority : uint32_t
    {
        Low = 200u,
        Medium = 400u,
        High = 600u
    };

    struct WindowCallbackHandle
    {
        WindowCallbackType type{ WindowCallbackType::Unknown };
        WindowCallbackId id{ constants::uint32_null_index };
        uint32_t slot{ 0u };
    };

    using OnWindowEventFunc = inline_function<WindowCallbackResult(ServiceProvider& services, Window const& window)>;

    class WindowCallbacks
    {
    public:

        LITL_API WindowCallbacks();
        LITL_API ~WindowCallbacks();

        WindowCallbacks(WindowCallbacks const&) = delete;
        WindowCallbacks& operator=(WindowCallbacks const&) = delete;

        LITL_API void processDeferredCommands();

        LITL_API WindowCallbackHandle registerWindowOpenedCallback(OnWindowEventFunc&& func, WindowCallbackPriority priority = WindowCallbackPriority::Medium) noexcept;
        LITL_API WindowCallbackHandle registerWindowClosedCallback(OnWindowEventFunc&& func, WindowCallbackPriority priority = WindowCallbackPriority::Medium) noexcept;
        LITL_API WindowCallbackHandle registerWindowMinimizedCallback(OnWindowEventFunc&& func, WindowCallbackPriority priority = WindowCallbackPriority::Medium) noexcept;
        LITL_API WindowCallbackHandle registerWindowRestoredCallback(OnWindowEventFunc&& func, WindowCallbackPriority priority = WindowCallbackPriority::Medium) noexcept;
        LITL_API WindowCallbackHandle registerWindowResizedCallback(OnWindowEventFunc&& func, WindowCallbackPriority priority = WindowCallbackPriority::Medium) noexcept;

        LITL_API void unregisterCallback(WindowCallbackHandle handle) noexcept;

        // These return true if a callback consumed the event.
        bool invokeWindowOpenedEvent(Authority<Window> auth, ServiceProvider& services, Window const& window) noexcept;
        bool invokeWindowClosedEvent(Authority<Window> auth, ServiceProvider& services, Window const& window) noexcept;
        bool invokeWindowMinimizedEvent(Authority<Window> auth, ServiceProvider& services, Window const& window) noexcept;
        bool invokeWindowRestoredEvent(Authority<Window> auth, ServiceProvider& services, Window const& window) noexcept;
        bool invokeWindowResizedEvent(Authority<Window> auth, ServiceProvider& services, Window const& window) noexcept;

    private:

        struct Impl;
        std::unique_ptr<Impl> m_pImpl{ nullptr };
    };
}

#endif