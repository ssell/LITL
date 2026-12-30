#ifndef LITL_PLATFORM_INPUT_CAPTURE_H__
#define LITL_PLATFORM_INPUT_CAPTURE_H__

#include "litl-core/inlineFunc.hpp"
#include "litl-platform/input/inputState.hpp"

namespace litl
{
    /// <summary>
    /// Which input is used by the UI this frame, and so hidden from everything else.
    /// </summary>
    struct InputCapture
    {
        bool mouse{ false };

        /// <summary>
        /// Also includes the typed text.
        /// </summary>
        bool keyboard{ false };
    };

    /// <summary>
    /// Called by Input::poll with all input of the frame, and returns what to hide. The mouse delta is not yet set.
    /// </summary>
    using InputCaptureFunc = inline_function<InputCapture(InputState const& allInput)>;

    /// <summary>
    /// Removes the captured input from the state of each frame, before anything else sees it.
    /// 
    ///     - Keys and buttons that are held when the capture starts are released once.
    ///     - Those that are held when it ends stay hidden, until they are released and pressed again.
    ///     - A captured mouse is the same as one that has left the window.
    /// </summary>
    class InputFilter
    {
    public:

        /// <summary>
        /// Must be called once every frame, also if nothing is captured.
        /// </summary>
        void apply(InputState& state, InputCapture capture) noexcept;

        [[nodiscard]] bool isMouseCaptured() const noexcept;

    private:

        /// <summary>
        /// Used for both the keys and the mouse buttons.
        /// </summary>
        template<size_t N>
        struct ButtonFilter
        {
            std::bitset<N> visibleDown{};       // Held according to those that receive the filtered input.
            std::bitset<N> hiddenDown{};        // Held since the capture, and hidden until released.

            void apply(std::bitset<N>& pressed, std::bitset<N>& down, std::bitset<N>& released, bool captured) noexcept;
        };

        ButtonFilter<static_cast<size_t>(Key::Count)> m_keys{};
        ButtonFilter<static_cast<size_t>(MouseButton::Count)> m_mouseButtons{};
        vec2 m_visibleMousePosition{};
        bool m_visibleMouseInWindow{ false };
        bool m_mouseCaptured{ false };
    };
}

#endif
