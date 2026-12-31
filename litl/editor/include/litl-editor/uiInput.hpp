#ifndef LITL_EDITOR_UI_INPUT_H__
#define LITL_EDITOR_UI_INPUT_H__

#include <string>

#include "litl-platform/input/input.hpp"

namespace litl::editor
{
    class OutputPanel;

    /// <summary>
    /// Connects ImGui to the input of the engine: keys, text, the mouse, the clipboard, and the shape of the cursor.
    /// </summary>
    class UiInput final
    {
    public:

        /// <summary>
        /// Requires a current ImGui context.
        /// </summary>
        void setup(Input& input) noexcept;

        /// <summary>
        /// Passes the input of the frame to ImGui. Call before ImGui::NewFrame.
        /// </summary>
        void addEvents(InputState const& state) noexcept;

        /// <summary>
        /// Updates the shape of the cursor, and returns which input the UI uses. Call once the UI of the frame is built.
        /// Input on the image of the game is not used by the UI, although that is one of its panels:
        ///
        ///     - The mouse is the game's while it is over the image, or was pressed there and is still held.
        ///     - The keyboard is the game's while its panel has the focus.
        ///     - Both are the game's while it locks the cursor, as no other panel can be clicked then.
        ///
        /// A text box that is being edited always keeps the keyboard.
        /// </summary>
        [[nodiscard]] InputCapture finishFrame(InputState const& state, OutputPanel const& gamePanel) noexcept;

    private:

        Input* m_pInput{ nullptr };
        std::string m_clipboardText;            // ImGui expects a pointer that stays valid
        bool m_setsCursorShape{ false };
    };
}

#endif
