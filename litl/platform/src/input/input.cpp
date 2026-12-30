#include "litl-core/assert.hpp"
#include "litl-core/logging/logging.hpp"
#include "litl-core/thread.hpp"
#include "litl-platform/input/input.hpp"
#include "litl-platform/input/inputConfiguration.hpp"
#include "litl-platform/input/inputActions.hpp"
#include "litl-platform/platform.hpp"

namespace litl
{
    Input::Input()
    {

    }

    Input::~Input()
    {

    }

    bool Input::setup(InputOps const* operations, InputContext* context) noexcept
    {
        if ((m_pOps != nullptr) || (m_pContext != nullptr))
        {
            logError("Attempting to setup Input that is already setup.");
            return false;
        }

        if ((operations == nullptr) || (context == nullptr))
        {
            logError("Attempting to setup Input with null parameters.");
            return false;
        }

        m_pOps = operations;
        m_pContext = context;

        return true;
    }

    void Input::prepare(Authority<Platform> auth, InputConfiguration const& config) noexcept
    {
        m_inputActions.setup(config);
    }

    void Input::destroy() noexcept
    {
        if ((m_pOps != nullptr) && (m_pContext != nullptr))
        {
            m_pOps->destroy(m_pContext);
        }

        m_pOps = nullptr;
        m_pContext = nullptr;
        m_captureFunc = nullptr;
    }

    void Input::setActiveWindow(Window* window) noexcept
    {
        LITL_FATAL_ASSERT((m_pOps != nullptr) && (m_pContext != nullptr));
        m_pOps->setActiveWindow(m_pContext, window);
    }

    void Input::poll() noexcept
    {
        LITL_FATAL_ASSERT((m_pOps != nullptr) && (m_pContext != nullptr));

        m_pOps->poll(m_pContext);
        m_lastFrameState = m_currFrameState;
        m_currFrameState = m_pOps->getAccumulatedState(m_pContext, true);

        if (m_currFrameState.text.droppedCount > 0u)
        {
            logWarning("Dropped ", m_currFrameState.text.droppedCount, " typed character(s), as only ", TextState::MaxCharacters, " are kept per frame.");
        }

        // Hide what is used by the UI. This comes before anything else, so that nothing can see the input that was captured.
        const bool wasMouseCaptured = m_filter.isMouseCaptured();
        m_filter.apply(m_currFrameState, m_captureFunc ? m_captureFunc(m_currFrameState) : InputCapture{});
        const bool mouseReturned = wasMouseCaptured && !m_filter.isMouseCaptured();

        // We can get a mouse jump from three causes:
        // 1. Entering the window either the first time or from a different position that we left it
        // 2. Switching to a virtual cursor position when cursor mode is first set to CursorMode::Disabled. We filter out any cursor mode changes to be safe.
        // 3. The mouse is no longer captured, and has moved since.
        if (!mouseReturned && !m_currFrameState.mouse.position.enteredWindow && !(m_lastFrameState.mouse.mode != m_currFrameState.mouse.mode))
        {
            m_currFrameState.mouse.position.xyDelta = m_currFrameState.mouse.position.xy - m_lastFrameState.mouse.position.xy;
        }

        m_inputActions.update(*this);
    }

    void Input::setCaptureFunction(InputCaptureFunc&& func) noexcept
    {
        LITL_ASSERT_MSG(!m_captureFunc, "There already is a function that captures input.", );
        m_captureFunc = std::move(func);
    }

    void Input::removeCaptureFunction() noexcept
    {
        m_captureFunc = nullptr;
    }

    void Input::triggerCallbacks(ServiceProvider& services, std::span<InputCallbacks* const> callbacks) noexcept
    {
        for (auto* collection : callbacks)
        {
            collection->processDeferredCommands({});
        }

        // Calls the collections in order until one consumes the event.
        const auto trigger = [&callbacks](auto const& invoke)
            {
                for (auto* collection : callbacks)
                {
                    if (invoke(*collection))
                    {
                        break;
                    }
                }
            };

        // Trigger key callbacks
        for (uint32_t i = 0u; i < static_cast<uint32_t>(Key::Count); ++i)
        {
            const bool pressed = m_currFrameState.keyboard.pressed[i];
            const bool released = m_currFrameState.keyboard.released[i];

            if (pressed || released)
            {
                trigger([&](InputCallbacks& collection) { return collection.invokeKeyEvent({}, services, static_cast<Key>(i), pressed, released, m_currFrameState.keyboard.down[i]); });
            }
        }

        // Trigger mouse button callbacks
        for (uint32_t i = 0u; i < static_cast<uint32_t>(MouseButton::Count); ++i)
        {
            const bool pressed = m_currFrameState.mouse.pressed[i];
            const bool released = m_currFrameState.mouse.released[i];

            if (pressed || released)
            {
                trigger([&](InputCallbacks& collection) { return collection.invokeMouseButtonEvent({}, services, m_currFrameState.mouse.position, static_cast<MouseButton>(i), pressed, released, m_currFrameState.mouse.down[i]); });
            }
        }

        // Trigger mouse enter/exit window callbacks
        if (m_currFrameState.mouse.position.enteredWindow || m_currFrameState.mouse.position.exitedWindow)
        {
            trigger([&](InputCallbacks& collection) { return collection.invokeMouseEnterExitEvent({}, services, m_currFrameState.mouse.position); });
        }

        // Trigger mouse move callbacks
        if (!m_currFrameState.mouse.position.xyDelta.isZeroed())
        {
            trigger([&](InputCallbacks& collection) { return collection.invokeMouseMoveEvent({}, services, m_currFrameState.mouse.position); });
        }

        // Trigger mouse scroll callbacks
        if (!m_currFrameState.mouse.scroll.isZeroed())
        {
            trigger([&](InputCallbacks& collection) { return collection.invokeMouseScrollEvent({}, services, m_currFrameState.mouse.position, m_currFrameState.mouse.scroll); });
        }

        // Trigger action map callbacks
        m_inputActions.triggerCallbacks(services, callbacks);
    }

    void Input::setCursorMode(CursorMode mode) const noexcept
    {
        LITL_FATAL_ASSERT((m_pOps != nullptr) && (m_pContext != nullptr));
        m_pOps->setCursorMode(m_pContext, mode);
    }

    void Input::setCursorShape(CursorShape shape) const noexcept
    {
        LITL_FATAL_ASSERT((m_pOps != nullptr) && (m_pContext != nullptr));
        LITL_ASSERT_MSG(ThreadInfo::isMainThread(), "The cursor shape can only be set from the main thread.", );
        LITL_ASSERT_MSG(shape < CursorShape::Count, "Not a valid cursor shape.", );
        m_pOps->setCursorShape(m_pContext, shape);
    }

    std::string Input::getClipboardText() const noexcept
    {
        LITL_FATAL_ASSERT((m_pOps != nullptr) && (m_pContext != nullptr));
        LITL_ASSERT_MSG(ThreadInfo::isMainThread(), "The clipboard can only be used from the main thread.", {});
        return m_pOps->getClipboardText(m_pContext);
    }

    void Input::setClipboardText(std::string_view text) const noexcept
    {
        LITL_FATAL_ASSERT((m_pOps != nullptr) && (m_pContext != nullptr));
        LITL_ASSERT_MSG(ThreadInfo::isMainThread(), "The clipboard can only be used from the main thread.", );
        m_pOps->setClipboardText(m_pContext, std::string{ text });
    }

    std::u32string_view Input::getTypedText() const noexcept
    {
        return m_currFrameState.text.view();
    }

    bool Input::getKeyPressed(Key key) const noexcept
    {
        return m_currFrameState.keyboard.pressed[static_cast<uint32_t>(key)];
    }

    bool Input::getKeyHeld(Key key) const noexcept
    {
        return m_currFrameState.keyboard.down[static_cast<uint32_t>(key)];
    }

    bool Input::getKeyReleased(Key key) const noexcept
    {
        return m_currFrameState.keyboard.released[static_cast<uint32_t>(key)];
    }

    bool Input::getMouseButtonPressed(MouseButton button) const noexcept
    {
        return m_currFrameState.mouse.pressed[static_cast<uint32_t>(button)];
    }

    bool Input::getMouseButtonHeld(MouseButton button) const noexcept
    {
        return m_currFrameState.mouse.down[static_cast<uint32_t>(button)];
    }

    bool Input::getMouseButtonReleased(MouseButton button) const noexcept
    {
        return m_currFrameState.mouse.released[static_cast<uint32_t>(button)];
    }

    MousePosition const& Input::getMousePosition() const noexcept
    {
        return m_currFrameState.mouse.position;
    }

    InputContext* Input::getContext() noexcept
    {
        return m_pContext;
    }

    bool Input::getMouseEntered() const noexcept
    {
        return m_currFrameState.mouse.position.enteredWindow;
    }

    bool Input::getMouseExited() const noexcept
    {
        return m_currFrameState.mouse.position.exitedWindow;
    }

    bool Input::getMouseInWindow() const noexcept
    {
        return m_currFrameState.mouse.position.inWindow;
    }

    vec2 Input::getMouseScroll() const noexcept
    {
        return m_currFrameState.mouse.scroll;
    }

    bool Input::getGamepadButtonPressed(GamepadButton button) const noexcept
    {
        return m_currFrameState.gamepad.pressed[static_cast<uint32_t>(button)];
    }

    bool Input::getGamepadButtonHeld(GamepadButton button) const noexcept
    {
        return m_currFrameState.gamepad.down[static_cast<uint32_t>(button)];
    }

    bool Input::getGamepadButtonReleased(GamepadButton button) const noexcept
    {
        return m_currFrameState.gamepad.released[static_cast<uint32_t>(button)];
    }

    InputSourceState Input::getGenericInputSourceState(InputSource inputSource) const noexcept
    {
        InputSourceState state{};

        switch (inputSource.type)
        {
        case InputSourceType::Key:
            state.pressed = getKeyPressed(static_cast<litl::Key>(inputSource.code));
            state.held = getKeyHeld(static_cast<litl::Key>(inputSource.code));
            state.released = getKeyReleased(static_cast<litl::Key>(inputSource.code));
            break;

        case InputSourceType::MouseButton:
            state.pressed = getMouseButtonPressed(static_cast<litl::MouseButton>(inputSource.code));
            state.held = getMouseButtonHeld(static_cast<litl::MouseButton>(inputSource.code));
            state.released = getMouseButtonReleased(static_cast<litl::MouseButton>(inputSource.code));
            break;

        case InputSourceType::MouseDelta:
            state.xyDelta = m_currFrameState.mouse.position.xyDelta;
            break;

        case InputSourceType::MouseScroll:
            state.xyDelta = m_currFrameState.mouse.scroll;
            break;

        case InputSourceType::GamepadButton:
            state.pressed = getGamepadButtonPressed(static_cast<litl::GamepadButton>(inputSource.code));
            state.held = getGamepadButtonHeld(static_cast<litl::GamepadButton>(inputSource.code));
            state.released = getGamepadButtonReleased(static_cast<litl::GamepadButton>(inputSource.code));
            break;

        case InputSourceType::GamepadAxis:
            logWarning("Requesting getGenericInputSourceState for GamepadAxis. This is not yet implemented.");
            break;

        default:
            break;
        }

        return state;
    }

    ActionMapHandle Input::getMap(StringId id) noexcept
    {
        return m_inputActions.getMap(id);
    }

    void Input::pushMap(ActionMapHandle handle) noexcept
    {
        m_inputActions.pushMap(handle);
    }

    void Input::popMap(ActionMapHandle handle) noexcept
    {
        m_inputActions.popMap(handle);
    }

    std::optional<ActionMapState> Input::getActionState(ActionMapHandle handle, StringId binding) noexcept
    {
        return m_inputActions.getActionState(handle, binding);
    }
}