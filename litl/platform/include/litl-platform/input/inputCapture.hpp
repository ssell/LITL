#ifndef LITL_PLATFORM_INPUT_CAPTURE_H__
#define LITL_PLATFORM_INPUT_CAPTURE_H__

#include <optional>

#include "litl-core/inlineFunc.hpp"
#include "litl-platform/input/inputState.hpp"

namespace litl
{
    /// <summary>
    /// The part of the window that shows the game, if the UI does not leave it the whole window.
    /// </summary>
    struct InputMouseArea
    {
        vec2 offset{};                  // Pixels from the top left corner of the window
        vec2 size{};                    // In pixels of the window
        vec2 scale{ 1.0f, 1.0f };       // Pixels of the game for each pixel of the window

        [[nodiscard]] bool operator==(InputMouseArea const& other) const noexcept
        {
            return (offset == other.offset) && (size == other.size) && (scale == other.scale);
        }
    };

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

        /// <summary>
        /// If set, then the position of the mouse is changed to be relative to this area, and a mouse outside of it has left the window.
        /// </summary>
        std::optional<InputMouseArea> mouseArea{};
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
    ///     - The mouse can be limited to an area of the window, which then is the whole window as far as the game knows.
    /// </summary>
    class InputFilter
    {
    public:

        /// <summary>
        /// Must be called once every frame, also if nothing is captured.
        /// </summary>
        void apply(InputState& state, InputCapture const& capture) noexcept;

        /// <summary>
        /// Did the last position change for another reason than that the mouse was moved? It is then not a movement.
        /// </summary>
        [[nodiscard]] bool hasMouseJumped() const noexcept;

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
        bool m_mouseJumped{ false };
        std::optional<InputMouseArea> m_mouseArea{};
    };
}

#endif
