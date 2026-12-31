#include <cfloat>
#include <imgui.h>

#include "litl-editor/uiInput.hpp"
#include "litl-editor/panels/outputPanel.hpp"

namespace litl::editor
{
    namespace
    {
        [[nodiscard]] constexpr bool isInRange(Key key, Key first, Key last) noexcept
        {
            return (key >= first) && (key <= last);
        }

        [[nodiscard]] constexpr ImGuiKey offsetKey(ImGuiKey base, Key key, Key first) noexcept
        {
            return static_cast<ImGuiKey>(static_cast<int>(base) + (static_cast<int>(key) - static_cast<int>(first)));
        }

        /// <summary>
        /// Both name a key by its position on a US keyboard. So on other layouts, a shortcut may be on a different key than the letter it is named after.
        /// </summary>
        [[nodiscard]] constexpr ImGuiKey toImGuiKey(Key key) noexcept
        {
            if (isInRange(key, Key::A, Key::Z))                 { return offsetKey(ImGuiKey_A, key, Key::A); }
            if (isInRange(key, Key::D0, Key::D9))               { return offsetKey(ImGuiKey_0, key, Key::D0); }
            if (isInRange(key, Key::F1, Key::F12))              { return offsetKey(ImGuiKey_F1, key, Key::F1); }
            if (isInRange(key, Key::NumPad0, Key::NumPad9))     { return offsetKey(ImGuiKey_Keypad0, key, Key::NumPad0); }

            switch (key)
            {
            case Key::Escape:           return ImGuiKey_Escape;
            case Key::Tab:              return ImGuiKey_Tab;
            case Key::CapsLock:         return ImGuiKey_CapsLock;
            case Key::Space:            return ImGuiKey_Space;
            case Key::Enter:            return ImGuiKey_Enter;
            case Key::Backspace:        return ImGuiKey_Backspace;
            case Key::PrintScreen:      return ImGuiKey_PrintScreen;
            case Key::ScrollLock:       return ImGuiKey_ScrollLock;
            case Key::Pause:            return ImGuiKey_Pause;
            case Key::Apps:             return ImGuiKey_Menu;
            case Key::LeftShift:        return ImGuiKey_LeftShift;
            case Key::RightShift:       return ImGuiKey_RightShift;
            case Key::LeftCtrl:         return ImGuiKey_LeftCtrl;
            case Key::RightCtrl:        return ImGuiKey_RightCtrl;
            case Key::LeftAlt:          return ImGuiKey_LeftAlt;
            case Key::RightAlt:         return ImGuiKey_RightAlt;
            case Key::LeftSuper:        return ImGuiKey_LeftSuper;
            case Key::RightSuper:       return ImGuiKey_RightSuper;
            case Key::Insert:           return ImGuiKey_Insert;
            case Key::Delete:           return ImGuiKey_Delete;
            case Key::Home:             return ImGuiKey_Home;
            case Key::End:              return ImGuiKey_End;
            case Key::PageUp:           return ImGuiKey_PageUp;
            case Key::PageDown:         return ImGuiKey_PageDown;
            case Key::Left:             return ImGuiKey_LeftArrow;
            case Key::Up:               return ImGuiKey_UpArrow;
            case Key::Right:            return ImGuiKey_RightArrow;
            case Key::Down:             return ImGuiKey_DownArrow;
            case Key::Grave:            return ImGuiKey_GraveAccent;
            case Key::Minus:            return ImGuiKey_Minus;
            case Key::Equals:           return ImGuiKey_Equal;
            case Key::LeftBracket:      return ImGuiKey_LeftBracket;
            case Key::RightBracket:     return ImGuiKey_RightBracket;
            case Key::Backslash:        return ImGuiKey_Backslash;
            case Key::Semicolon:        return ImGuiKey_Semicolon;
            case Key::Apostrophe:       return ImGuiKey_Apostrophe;
            case Key::Comma:            return ImGuiKey_Comma;
            case Key::Period:           return ImGuiKey_Period;
            case Key::Slash:            return ImGuiKey_Slash;
            case Key::NumLock:          return ImGuiKey_NumLock;
            case Key::NumPadDivide:     return ImGuiKey_KeypadDivide;
            case Key::NumPadMultiply:   return ImGuiKey_KeypadMultiply;
            case Key::NumPadSubtract:   return ImGuiKey_KeypadSubtract;
            case Key::NumPadAdd:        return ImGuiKey_KeypadAdd;
            case Key::NumPadDecimal:    return ImGuiKey_KeypadDecimal;
            case Key::NumPadEnter:      return ImGuiKey_KeypadEnter;
            default:                    return ImGuiKey_None;
            }
        }

        // The ranges above only work if both enums have the same order.
        static_assert(toImGuiKey(Key::Z) == ImGuiKey_Z);
        static_assert(toImGuiKey(Key::D9) == ImGuiKey_9);
        static_assert(toImGuiKey(Key::F12) == ImGuiKey_F12);
        static_assert(toImGuiKey(Key::NumPad9) == ImGuiKey_Keypad9);

        /// <summary>
        /// The ImGui button (0 = left, 1 = right, 2 = middle, then the side buttons), or -1 if it has none.
        /// </summary>
        [[nodiscard]] constexpr int toImGuiMouseButton(MouseButton button) noexcept
        {
            switch (button)
            {
            case MouseButton::Left:     return ImGuiMouseButton_Left;
            case MouseButton::Right:    return ImGuiMouseButton_Right;
            case MouseButton::Middle:   return ImGuiMouseButton_Middle;
            case MouseButton::Back:     return 3;
            case MouseButton::Forward:  return 4;
            default:                    return -1;
            }
        }

        [[nodiscard]] constexpr CursorShape toCursorShape(ImGuiMouseCursor cursor) noexcept
        {
            switch (cursor)
            {
            case ImGuiMouseCursor_TextInput:    return CursorShape::Text;
            case ImGuiMouseCursor_ResizeAll:    return CursorShape::ResizeAll;
            case ImGuiMouseCursor_ResizeNS:     return CursorShape::ResizeVertical;
            case ImGuiMouseCursor_ResizeEW:     return CursorShape::ResizeHorizontal;
            case ImGuiMouseCursor_ResizeNESW:   return CursorShape::ResizeDiagonalUp;
            case ImGuiMouseCursor_ResizeNWSE:   return CursorShape::ResizeDiagonalDown;
            case ImGuiMouseCursor_Hand:         return CursorShape::Hand;
            case ImGuiMouseCursor_NotAllowed:   return CursorShape::NotAllowed;
            default:                            return CursorShape::Arrow;
            }
        }

        /// <summary>
        /// Calls addEvent(isDown) for what happened during the frame. Something can be both pressed and released within one frame,
        /// and whether it is down at the end tells in which order.
        /// </summary>
        template<typename AddEvent>
        void addButtonEvents(bool pressed, bool released, bool down, AddEvent&& addEvent) noexcept
        {
            if (pressed && released)
            {
                addEvent(!down);
            }

            // Also without a change, as ImGui ignores repeated events. So the two can never disagree for more than a frame.
            addEvent(down);
        }

        /// <summary>
        /// The game hides and locks the cursor, for example to look around. The mouse then belongs to the game.
        /// </summary>
        [[nodiscard]] bool isCursorLocked(InputState const& state) noexcept
        {
            return (state.mouse.mode == CursorMode::Disabled);
        }
    }

    void UiInput::setup(Input& input) noexcept
    {
        m_pInput = &input;

        ImGui::GetIO().BackendPlatformName = "litl-platform";
        ImGui::GetIO().BackendFlags |= ImGuiBackendFlags_HasMouseCursors;

        ImGuiPlatformIO& platformIO = ImGui::GetPlatformIO();
        platformIO.Platform_ClipboardUserData = this;

        platformIO.Platform_GetClipboardTextFn = [](ImGuiContext*) -> char const*
            {
                auto* self = static_cast<UiInput*>(ImGui::GetPlatformIO().Platform_ClipboardUserData);
                self->m_clipboardText = self->m_pInput->getClipboardText();
                return self->m_clipboardText.c_str();
            };

        platformIO.Platform_SetClipboardTextFn = [](ImGuiContext*, char const* text)
            {
                static_cast<UiInput*>(ImGui::GetPlatformIO().Platform_ClipboardUserData)->m_pInput->setClipboardText(text);
            };
    }

    void UiInput::addEvents(InputState const& state) noexcept
    {
        ImGuiIO& io = ImGui::GetIO();

        // ---------------------------------------------------------------------------------
        // Keyboard

        const auto isDown = [&state](Key key) -> bool { return state.keyboard.down[static_cast<uint32_t>(key)]; };

        // Before the keys, so that shortcuts see them.
        io.AddKeyEvent(ImGuiMod_Ctrl, isDown(Key::LeftCtrl) || isDown(Key::RightCtrl));
        io.AddKeyEvent(ImGuiMod_Shift, isDown(Key::LeftShift) || isDown(Key::RightShift));
        io.AddKeyEvent(ImGuiMod_Alt, isDown(Key::LeftAlt) || isDown(Key::RightAlt));
        io.AddKeyEvent(ImGuiMod_Super, isDown(Key::LeftSuper) || isDown(Key::RightSuper));

        for (uint32_t i = 0u; i < static_cast<uint32_t>(Key::Count); ++i)
        {
            const ImGuiKey key = toImGuiKey(static_cast<Key>(i));

            if (key != ImGuiKey_None)
            {
                addButtonEvents(state.keyboard.pressed[i], state.keyboard.released[i], state.keyboard.down[i], [&io, key](bool down) { io.AddKeyEvent(key, down); });
            }
        }

        for (const char32_t character : state.text.view())
        {
            io.AddInputCharacter(static_cast<unsigned int>(character));
        }

        // ---------------------------------------------------------------------------------
        // Mouse

        const bool isLocked = isCursorLocked(state);

        // While a button is held, dragging continues outside of the window. That includes the frame of the release.
        if (!isLocked && (state.mouse.position.inWindow || state.mouse.down.any() || state.mouse.released.any()))
        {
            io.AddMousePosEvent(state.mouse.position.xy.x(), state.mouse.position.xy.y());
        }
        else
        {
            io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);        // ImGui's way to say that there is no mouse
        }

        for (uint32_t i = 0u; i < static_cast<uint32_t>(MouseButton::Count); ++i)
        {
            const int button = toImGuiMouseButton(static_cast<MouseButton>(i));

            if (button < 0)
            {
                continue;
            }

            if (isLocked)
            {
                io.AddMouseButtonEvent(button, false);
            }
            else
            {
                addButtonEvents(state.mouse.pressed[i], state.mouse.released[i], state.mouse.down[i], [&io, button](bool down) { io.AddMouseButtonEvent(button, down); });
            }
        }

        if (!isLocked)
        {
            io.AddMouseWheelEvent(state.mouse.scroll.x(), state.mouse.scroll.y());
        }
    }

    InputCapture UiInput::finishFrame(InputState const& state, OutputPanel const& gamePanel) noexcept
    {
        const ImGuiIO& io = ImGui::GetIO();

        const bool isLocked = isCursorLocked(state);

        const bool isUsedByWidget = io.WantCaptureKeyboard && !gamePanel.isActive();       // ImGui also wants it while any mouse button is held

        InputCapture capture{
            .mouse = !gamePanel.hasMouse() && !isLocked,
            .keyboard = isUsedByWidget || (!gamePanel.hasKeyboard() && !isLocked)
        };

        if (!isLocked)          // A locked cursor has no position within the window
        {
            capture.mouseArea = gamePanel.getMouseArea();
        }

        // The shape is only the UI's while it uses the mouse. Otherwise it would overwrite what the game sets.
        if (capture.mouse)
        {
            m_pInput->setCursorShape(toCursorShape(ImGui::GetMouseCursor()));
        }
        else if (m_setsCursorShape)
        {
            m_pInput->setCursorShape(CursorShape::Arrow);
        }

        m_setsCursorShape = capture.mouse;

        return capture;
    }
}
