#ifndef LITL_PLATFORM_INPUT_STATE_H__
#define LITL_PLATFORM_INPUT_STATE_H__

#include <array>
#include <bitset>
#include <cstdint>
#include <string_view>

#include "litl-core/math/types/vec2.hpp"
#include "litl-platform/input/inputEnums.hpp"

namespace litl
{
    struct KeyboardState
    {
        /// <summary>
        /// Was the key pressed this frame? This is not exclusive to released and both can occur during the same frame.
        /// </summary>
        std::bitset<static_cast<uint32_t>(Key::Count)> pressed{};

        /// <summary>
        /// The state of the button at the last poll and is directly set by whether the last received event for the key was a press or release.
        /// </summary>
        std::bitset<static_cast<uint32_t>(Key::Count)> down{};

        /// <summary>
        /// Was the key released this frame? This is not exclusive to pressed and both can occur during the same frame.
        /// </summary>
        std::bitset<static_cast<uint32_t>(Key::Count)> released{};

        /// <summary>
        /// Clears the pressed and released states, but keeps the down states.
        /// A key being held down can be interpreted as one that is down but was not pressed this frame.
        /// </summary>
        void reset() noexcept
        {
            pressed.reset();
            released.reset();
        }
    };

    /// <summary>
    /// The text typed this frame. Unlike the keys, this takes the keyboard layout, shift, accents, etc. into account, and includes the repeats of a held key.
    /// 
    /// The order of the characters is kept, but not their order relative to the pressed keys.
    /// </summary>
    struct TextState
    {
        /// <summary>
        /// More than can be typed in a frame. Pasted text does not go through here, but is read from the clipboard.
        /// </summary>
        static constexpr uint32_t MaxCharacters = 32u;

        /// <summary>
        /// Each is a full Unicode code point.
        /// </summary>
        std::array<char32_t, MaxCharacters> characters{};
        uint32_t count{ 0u };

        /// <summary>
        /// The number of characters that no longer fit.
        /// </summary>
        uint32_t droppedCount{ 0u };

        void add(char32_t character) noexcept
        {
            if (count < MaxCharacters)
            {
                characters[count++] = character;
            }
            else
            {
                ++droppedCount;
            }
        }

        [[nodiscard]] std::u32string_view view() const noexcept
        {
            return std::u32string_view{ characters.data(), count };
        }

        void reset() noexcept
        {
            count = 0u;
            droppedCount = 0u;
        }
    };

    struct MousePosition
    {
        /// <summary>
        /// The current position of the mouse.
        /// </summary>
        vec2 xy{};

        /// <summary>
        /// The change in mouse position since the last capture.
        /// </summary>
        vec2 xyDelta{};

        /// <summary>
        /// Did the mouse enter the window since the last capture?
        /// </summary>
        bool enteredWindow{ false };

        /// <summary>
        /// Is the mouse currently in the window?
        /// </summary>
        bool inWindow{ false };

        /// <summary>
        /// Did the mouse exit the window since the last capture?
        /// </summary>
        bool exitedWindow{ false };

        void reset()
        {
            enteredWindow = false;
            exitedWindow = false;
            xyDelta.setZero();
        }
    };

    struct MouseState
    {
        /// <summary>
        /// Was the button pressed this frame? This is not exclusive to released and both can occur during the same frame.
        /// </summary>
        std::bitset<static_cast<uint32_t>(MouseButton::Count)> pressed{};

        /// <summary>
        /// The state of the button at the last poll and is directly set by whether the last received event for the key was a press or release.
        /// </summary>
        std::bitset<static_cast<uint32_t>(MouseButton::Count)> down{};

        /// <summary>
        /// Was the button released this frame? This is not exclusive to pressed and both can occur during the same frame.
        /// </summary>
        std::bitset<static_cast<uint32_t>(MouseButton::Count)> released{};

        /// <summary>
        /// Position information for the mouse.
        /// </summary>
        MousePosition position{};

        /// <summary>
        /// Change in xy offset of the scroll wheel since the last capture.
        /// .x = horizontal scroll amount, which is typically 0.
        /// .y = vertical scroll amout, where positive is up/forward and negative is down/backward.
        /// </summary>
        vec2 scroll{};

        /// <summary>
        /// Current mouse capture mode.
        /// </summary>
        CursorMode mode{ CursorMode::Normal };

        /// <summary>
        /// Clears the pressed and released states, but keeps the down states.
        /// A button being held down can be interpreted as one that is down but was not pressed this frame.
        /// </summary>
        void reset() noexcept
        {
            pressed.reset();
            released.reset();
            position.reset();
            scroll.setZero();
        }
    };

    struct GamepadState
    {
        /// <summary>
        /// Was the button pressed this frame? This is not exclusive to released and both can occur during the same frame.
        /// </summary>
        std::bitset<static_cast<uint32_t>(GamepadButton::Count)> pressed{};

        /// <summary>
        /// The state of the button at the last poll and is directly set by whether the last received event for the key was a press or release.
        /// </summary>
        std::bitset<static_cast<uint32_t>(GamepadButton::Count)> down{};

        /// <summary>
        /// Was the button released this frame? This is not exclusive to pressed and both can occur during the same frame.
        /// </summary>
        std::bitset<static_cast<uint32_t>(GamepadButton::Count)> released{};

        /// <summary>
        /// Clears the pressed and released states, but keeps the down states.
        /// A button being held down can be interpreted as one that is down but was not pressed this frame.
        /// </summary>
        void reset() noexcept
        {
            pressed.reset();
            released.reset();
        }
    };

    /// <summary>
    /// The current state of input for a frame.
    /// This is the raw state the simply records which buttons on currently down and does not discern between press, held, or release.
    /// </summary>
    struct InputState
    {
        KeyboardState keyboard{};
        TextState text{};
        MouseState mouse{};
        GamepadState gamepad{};

        void reset() noexcept
        {
            keyboard.reset();
            text.reset();
            mouse.reset();
            gamepad.reset();
        }
    };
}

#endif