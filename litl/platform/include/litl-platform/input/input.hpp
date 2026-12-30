#ifndef LITL_PLATFORM_INPUT_H__
#define LITL_PLATFORM_INPUT_H__

#include <string>
#include <string_view>

#include "litl-core/api.hpp"
#include "litl-core/authority.hpp"
#include "litl-core/stringId.hpp"
#include "litl-platform/input/inputEnums.hpp"
#include "litl-platform/input/inputState.hpp"
#include "litl-platform/input/inputCapture.hpp"
#include "litl-platform/input/inputCallbacks.hpp"
#include "litl-platform/input/inputSource.hpp"
#include "litl-platform/input/inputActions.hpp"
#include "litl-platform/input/actionMapHandle.hpp"

namespace litl
{
    class Window;
    class ServiceProvider;
    class Platform;
    struct InputConfiguration;

    /// <summary>
    /// Explicitly not defined in litl-platform, but instead defined in the implementation (litl-platform-glfw, etc.)
    /// </summary>
    struct InputContext;

    struct InputOps
    {
        void (*destroy)(InputContext*);
        void (*setActiveWindow)(InputContext*, Window*);
        void (*poll)(InputContext*);
        InputState (*getAccumulatedState)(InputContext*, bool);
        void (*setCursorMode)(InputContext*, CursorMode);
        void (*setCursorShape)(InputContext*, CursorShape);
        std::string (*getClipboardText)(InputContext*);
        void (*setClipboardText)(InputContext*, std::string const&);
    };

    class Input final
    {
    public:

        LITL_API Input();
        LITL_API ~Input();

        Input(Input const&) = delete;
        Input& operator=(Input const&) = delete;

        /// <summary>
        /// Sets up the input interface with a backend.
        /// </summary>
        [[nodiscard]] LITL_API bool setup(InputOps const* operations, InputContext* context) noexcept;

        /// <summary>
        /// Invoked with the configuration after the Input system is created.
        /// </summary>
        void prepare(Authority<Platform> auth, InputConfiguration const& config) noexcept;

        /// <summary>
        /// Destroys the underlying input backend.
        /// </summary>
        LITL_API void destroy() noexcept;

        /// <summary>
        /// 
        /// </summary>
        LITL_API void setActiveWindow(Window* window) noexcept;

        /// <summary>
        /// Polls for new input events. Must be called once per frame from the main thread.
        /// </summary>
        LITL_API void poll() noexcept;

        /// <summary>
        /// Sets the function that is called by each poll and decides which input is used by the UI. That input is then hidden from
        /// everything else: the functions of this class, action maps, and callbacks. There can be only one, so remove it before setting another.
        /// </summary>
        LITL_API void setCaptureFunction(InputCaptureFunc&& func) noexcept;

        /// <summary>
        /// Must be called before anything that the function uses is destroyed.
        /// </summary>
        LITL_API void removeCaptureFunction() noexcept;

        /// <summary>
        /// Triggers the callbacks for everything that happened since the last poll.
        /// The collections are called in order, and once an event is consumed it does not reach the ones after.
        /// </summary>
        LITL_API void triggerCallbacks(ServiceProvider& services, std::span<InputCallbacks* const> callbacks) noexcept;

        /// <summary>
        /// 
        /// </summary>
        LITL_API void setCursorMode(CursorMode mode) const noexcept;

        /// <summary>
        /// Sets what the cursor looks like, until it is set again. If the system does not have the shape then the arrow is used.
        /// Must be called from the main thread, so not from within a system.
        /// </summary>
        LITL_API void setCursorShape(CursorShape shape) const noexcept;

        /// <summary>
        /// Returns the text (UTF-8) on the clipboard of the system. Empty if there is none, such as when it holds an image.
        /// Must be called from the main thread, so not from within a system.
        /// </summary>
        [[nodiscard]] LITL_API std::string getClipboardText() const noexcept;

        /// <summary>
        /// Replaces what is on the clipboard of the system with the text (UTF-8).
        /// Must be called from the main thread, so not from within a system.
        /// </summary>
        LITL_API void setClipboardText(std::string_view text) const noexcept;

        /// <summary>
        /// Returns the characters typed since the last poll, in order. Each is a full Unicode code point.
        /// Use this for text and not the keys, as it depends on the keyboard layout which key types what. Valid until the next poll.
        /// </summary>
        [[nodiscard]] LITL_API std::u32string_view getTypedText() const noexcept;

        /// <summary>
        /// Returns true if the key was pressed down since the last poll (typically the last frame).
        /// The "pressed" state is not exclusive with the "released" state, and a key can be both pressed and released during the same frame.
        /// </summary>
        [[nodiscard]] LITL_API bool getKeyPressed(Key key) const noexcept;

        /// <summary>
        /// Returns true if the key was currently down at the last poll.
        /// A key that is down but was not pressed this frame can be considered "held down", while a key that is not down
        /// but was pressed and released this frame can be interpreted as a rapid single-frame tap.
        /// </summary>
        [[nodiscard]] LITL_API bool getKeyHeld(Key key) const noexcept;

        /// <summary>
        /// Returns true if the key was released since the last poll (typically the last frame).
        /// The "released" state is not exclusive with the "pressed" state, and a key can be both pressed and released during the same frame.
        /// </summary>
        [[nodiscard]] LITL_API bool getKeyReleased(Key key) const noexcept;

        /// <summary>
        /// Returns true if the button was pressed down since the last poll (typically the last frame).
        /// The "pressed" state is not exclusive with the "released" state, and a button can be both pressed and released during the same frame.
        /// </summary>
        [[nodiscard]] LITL_API bool getMouseButtonPressed(MouseButton button) const noexcept;

        /// <summary>
        /// Returns true if the button was currently down at the last poll.
        /// A button that is down but was not pressed this frame can be considered "held down", while a button that is not down
        /// but was pressed and released this frame can be interpreted as a rapid single-frame tap.
        /// </summary>
        [[nodiscard]] LITL_API bool getMouseButtonHeld(MouseButton button) const noexcept;

        /// <summary>
        /// Returns true if the button was released since the last poll (typically the last frame).
        /// The "released" state is not exclusive with the "pressed" state, and a button can be both pressed and released during the same frame.
        /// </summary>
        [[nodiscard]] LITL_API bool getMouseButtonReleased(MouseButton button) const noexcept;

        /// <summary>
        /// Returns the current mouse position, delta, and if it is in the window.
        /// </summary>
        [[nodiscard]] LITL_API MousePosition const& getMousePosition() const noexcept;

        /// <summary>
        /// Returns true if the mouse entered the window since the last poll.
        /// Note that this is not exclusive to the mouse exiting. Both can occur on the same frame.
        /// </summary>
        [[nodiscard]] LITL_API bool getMouseEntered() const noexcept;

        /// <summary>
        /// Returns true if the mouse existed the window since the last poll.
        /// Note that this is not exclusive to the mouse entering. Both can occur on the same frame.
        /// </summary>
        [[nodiscard]] LITL_API bool getMouseExited() const noexcept;

        /// <summary>
        /// Is the mouse in the window as of the last poll?
        /// </summary>
        /// <returns></returns>
        [[nodiscard]] LITL_API bool getMouseInWindow() const noexcept;

        /// <summary>
        /// Returns the xy-scroll amount since the last poll.
        /// 
        /// .x = horizontal scroll amount, which is typically 0.
        /// .y = vertical scroll amout, where positive is up/forward and negative is down/backward.
        /// 
        /// A single "tick" of the scroll wheel is typically a value of +/- 1. A particularly fast scroll,
        /// or particularly slow frame, may show greater magnitude values.
        /// </summary>
        /// <returns></returns>
        [[nodiscard]] LITL_API vec2 getMouseScroll() const noexcept;

        /// <summary>
        /// Returns true if the button was pressed down since the last poll (typically the last frame).
        /// The "pressed" state is not exclusive with the "released" state, and a button can be both pressed and released during the same frame.
        /// </summary>
        [[nodiscard]] LITL_API bool getGamepadButtonPressed(GamepadButton button) const noexcept;

        /// <summary>
        /// Returns true if the button was currently down at the last poll.
        /// A button that is down but was not pressed this frame can be considered "held down", while a button that is not down
        /// </summary>
        [[nodiscard]] LITL_API bool getGamepadButtonHeld(GamepadButton button) const noexcept;

        /// <summary>
        /// Returns true if the button was released since the last poll (typically the last frame).
        /// The "released" state is not exclusive with the "pressed" state, and a button can be both pressed and released during the same frame.
        /// </summary>
        [[nodiscard]] LITL_API bool getGamepadButtonReleased(GamepadButton button) const noexcept;

        /// <summary>
        /// Given a generic InputSource, returns the state of the input.
        /// </summary>
        [[nodiscard]] LITL_API InputSourceState getGenericInputSourceState(InputSource inputSource) const noexcept;

        /// <summary>
        /// Retrieves the action map with the given id.
        /// </summary>
        [[nodiscard]] LITL_API ActionMapHandle getMap(StringId id) noexcept;

        /// <summary>
        /// Enqueues a command to push the specified map to the top of the stack.
        /// This map will become the active map and its settings (cursor mode, action propagation, etc.) will be used.
        /// </summary>
        LITL_API void pushMap(ActionMapHandle handle) noexcept;

        /// <summary>
        /// Enqueues a command to remove the specified map from the stack.
        /// </summary>
        LITL_API void popMap(ActionMapHandle handle) noexcept;

        /// <summary>
        /// Returns the current state of the specified input binding if it exists.
        /// </summary>
        [[nodiscard]] LITL_API std::optional<ActionMapState> getActionState(ActionMapHandle handle, StringId binding) noexcept;

        /// <summary>
        /// Returns the internal context.
        /// </summary>
        [[nodiscard]] LITL_API InputContext* getContext() noexcept;

    private:

        InputOps const* m_pOps{ nullptr };
        InputContext* m_pContext{ nullptr };
        InputState m_lastFrameState{};
        InputState m_currFrameState{};
        InputActions m_inputActions{};
        InputCaptureFunc m_captureFunc{};
        InputFilter m_filter{};
    };
}

#endif