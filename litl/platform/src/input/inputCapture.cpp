#include "litl-platform/input/inputCapture.hpp"

namespace litl
{
    template<size_t N>
    void InputFilter::ButtonFilter<N>::apply(std::bitset<N>& pressed, std::bitset<N>& down, std::bitset<N>& released, bool captured) noexcept
    {
        if (captured)
        {
            hiddenDown = down;

            pressed.reset();
            down.reset();
            released = visibleDown;
        }
        else
        {
            // A button that was held can only be pressed if it was released first, so from then on it is visible again.
            const auto pressedAgain = hiddenDown & pressed;
            const auto stillHidden = hiddenDown & ~pressed;

            // If it is still down, then the release was the one before the press. That one belongs to the hidden press.
            released &= ~(stillHidden | (pressedAgain & down));
            hiddenDown = stillHidden & down;
            down &= ~stillHidden;
        }

        visibleDown = down;
    }

    void InputFilter::apply(InputState& state, InputCapture capture) noexcept
    {
        m_keys.apply(state.keyboard.pressed, state.keyboard.down, state.keyboard.released, capture.keyboard);
        m_mouseButtons.apply(state.mouse.pressed, state.mouse.down, state.mouse.released, capture.mouse);

        if (capture.keyboard)
        {
            state.text.reset();
        }

        MousePosition& position = state.mouse.position;

        if (capture.mouse)
        {
            position.xy = m_visibleMousePosition;
            position.enteredWindow = false;
            position.exitedWindow = m_visibleMouseInWindow;
            position.inWindow = false;
            state.mouse.scroll.setZero();
        }
        else if (m_mouseCaptured)
        {
            // It already left the window when the capture started.
            position.enteredWindow = position.inWindow;
            position.exitedWindow = false;
        }

        m_mouseCaptured = capture.mouse;
        m_visibleMousePosition = position.xy;
        m_visibleMouseInWindow = position.inWindow;
    }

    bool InputFilter::isMouseCaptured() const noexcept
    {
        return m_mouseCaptured;
    }
}
