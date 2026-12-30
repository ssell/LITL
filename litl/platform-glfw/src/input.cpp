#include <array>

#include "litl-core/logging/logging.hpp"
#include "litl-platform-glfw/input.hpp"
#include "litl-platform-glfw/window.hpp"
#include "glfw.hpp"
#include "inputMappings.hpp"

namespace litl
{
    struct InputContext
    {
        Input litlInput{};
        InputState frameState{};
        GLFWwindow* glfwWindow{ nullptr };

        /// <summary>
        /// Created when first used. Null for those not yet used, or that the system does not have.
        /// </summary>
        std::array<GLFWcursor*, static_cast<size_t>(CursorShape::Count)> glfwCursors{};
        CursorShape cursorShape{ CursorShape::Arrow };
    };

    InputContext& getGlfwInputContext() noexcept
    {
        static InputContext context{};
        return context;
    }
}

namespace litl::glfw
{
    // -------------------------------------------------------------------------------------
    // Creation
    // -------------------------------------------------------------------------------------

    Input* createGlfwInput() noexcept
    {
        InputContext& context = getGlfwInputContext();

        if (!context.litlInput.setup(&GlfwInputOps, &context))
        {
            logError("Failed to setup GLFW input.");
            return nullptr;
        }

        return &context.litlInput;
    }

    // -------------------------------------------------------------------------------------
    // Input Ops Implementation
    // -------------------------------------------------------------------------------------

    void destroy(InputContext* context) noexcept
    {
        for (GLFWcursor*& cursor : context->glfwCursors)
        {
            if (cursor != nullptr)
            {
                glfwDestroyCursor(cursor);
                cursor = nullptr;
            }
        }

        context->cursorShape = CursorShape::Arrow;
        context->glfwWindow = nullptr;
    }

    void setActiveWindow(InputContext* context, Window* window) noexcept
    {
        if (window == nullptr)
        {
            context->glfwWindow = nullptr;
        }
        else
        {
            context->glfwWindow = getGlfwWindow(window->getContext());
        }
    }

    void poll(InputContext* context) noexcept
    {
        // Most input polling is done by the glfwPollEvents in the window, except for gamepad input.
        // That is a ... todo ... and uses glfwGetGamepadState which will be done in here.
    }

    InputState getAccumulatedState(InputContext* context, bool reset) noexcept
    {
        InputState accumulated = context->frameState;
        context->frameState.reset();
        return accumulated;
    }

    void setCursorMode(InputContext* context, CursorMode mode) noexcept
    {
        if (context->frameState.mouse.mode == mode)
        {
            return;
        }

        if (context->glfwWindow == nullptr)
        {
            return;
        }

        context->frameState.mouse.mode = mode;

        switch (mode)
        {
        case CursorMode::Captured:
            glfwSetInputMode(context->glfwWindow, GLFW_CURSOR, GLFW_CURSOR_CAPTURED);
            break;

        case CursorMode::Hidden:
            glfwSetInputMode(context->glfwWindow, GLFW_CURSOR, GLFW_CURSOR_HIDDEN);
            break;

        case CursorMode::Disabled:
            glfwSetInputMode(context->glfwWindow, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
            break;

        case CursorMode::Normal:
        case CursorMode::Unknown:
        default:
            glfwSetInputMode(context->glfwWindow, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
            break;
        }
    }

    namespace
    {
        [[nodiscard]] int toGlfwCursorShape(CursorShape shape) noexcept
        {
            switch (shape)
            {
            case CursorShape::Text:                 return GLFW_IBEAM_CURSOR;
            case CursorShape::Crosshair:            return GLFW_CROSSHAIR_CURSOR;
            case CursorShape::Hand:                 return GLFW_POINTING_HAND_CURSOR;
            case CursorShape::ResizeHorizontal:     return GLFW_RESIZE_EW_CURSOR;
            case CursorShape::ResizeVertical:       return GLFW_RESIZE_NS_CURSOR;
            case CursorShape::ResizeDiagonalDown:   return GLFW_RESIZE_NWSE_CURSOR;
            case CursorShape::ResizeDiagonalUp:     return GLFW_RESIZE_NESW_CURSOR;
            case CursorShape::ResizeAll:            return GLFW_RESIZE_ALL_CURSOR;
            case CursorShape::NotAllowed:           return GLFW_NOT_ALLOWED_CURSOR;
            case CursorShape::Arrow:
            case CursorShape::Count:
            default:                                return GLFW_ARROW_CURSOR;
            }
        }
    }

    void setCursorShape(InputContext* context, CursorShape shape) noexcept
    {
        if ((context->cursorShape == shape) || (context->glfwWindow == nullptr))
        {
            return;
        }

        context->cursorShape = shape;

        GLFWcursor*& cursor = context->glfwCursors[static_cast<size_t>(shape)];

        if (cursor == nullptr)
        {
            cursor = glfwCreateStandardCursor(toGlfwCursorShape(shape));
        }

        glfwSetCursor(context->glfwWindow, cursor);     // The default arrow if null
    }

    std::string getClipboardText(InputContext* context) noexcept
    {
        const char* text = glfwGetClipboardString(context->glfwWindow);

        if (text != nullptr)
        {
            return std::string{ text };
        }

        const char* description = nullptr;
        const int error = glfwGetError(&description);

        // It is normal for the clipboard to be empty or to not hold text.
        if ((error != GLFW_NO_ERROR) && (error != GLFW_FORMAT_UNAVAILABLE))
        {
            logWarning("Failed to read the clipboard: ", (description != nullptr) ? description : "unknown error");
        }

        return {};
    }

    void setClipboardText(InputContext* context, std::string const& text) noexcept
    {
        glfwGetError(nullptr);      // Clears an earlier and unrelated error
        glfwSetClipboardString(context->glfwWindow, text.c_str());

        const char* description = nullptr;

        if (glfwGetError(&description) != GLFW_NO_ERROR)
        {
            logWarning("Failed to set the clipboard: ", (description != nullptr) ? description : "unknown error");
        }
    }

    // -------------------------------------------------------------------------------------
    // GLFW Events
    // https://www.glfw.org/docs/3.3/input_guide.html
    // -------------------------------------------------------------------------------------

    void onGlfwKeyEvent(InputContext* context, int key, int action) noexcept
    {
        if (key < 0 || key > GLFW_KEY_LAST)
        {
            return;
        }

        const Key litlKey = g_GlfwKeyMap[key];

        if (litlKey == Key::Unknown)
        {
            return;
        }

        if (action == GLFW_PRESS)
        {
            context->frameState.keyboard.pressed[static_cast<uint32_t>(litlKey)] = true;
            context->frameState.keyboard.down[static_cast<uint32_t>(litlKey)] = true;
        }
        else if (action == GLFW_RELEASE)
        {
            context->frameState.keyboard.released[static_cast<uint32_t>(litlKey)] = true;
            context->frameState.keyboard.down[static_cast<uint32_t>(litlKey)] = false;
        }
    }

    void onGlfwCharacterEvent(InputContext* context, uint32_t codepoint) noexcept
    {
        context->frameState.text.add(static_cast<char32_t>(codepoint));
    }

    void onGlfwMouseButtonEvent(InputContext* context, int button, int action) noexcept
    {
        if (button < 0 || button > GLFW_MOUSE_BUTTON_LAST)
        {
            return;
        }

        const MouseButton litlButton = g_GlfwMouseButtonMap[button];

        if (litlButton == MouseButton::Unknown)
        {
            return;
        }

        if (action == GLFW_PRESS)
        {
            context->frameState.mouse.pressed[static_cast<uint32_t>(litlButton)] = true;
            context->frameState.mouse.down[static_cast<uint32_t>(litlButton)] = true;
        }
        else if (action == GLFW_RELEASE)
        {
            context->frameState.mouse.released[static_cast<uint32_t>(litlButton)] = true;
            context->frameState.mouse.down[static_cast<uint32_t>(litlButton)] = false;
        }
    }

    void onGlfwCursorPositionEvent(InputContext* context, double xpos, double ypos) noexcept
    {
        context->frameState.mouse.position.xy = vec2{ static_cast<float>(xpos), static_cast<float>(ypos) };
    }

    void onGlfwCursorEnterEvent(InputContext* context, int entered) noexcept
    {
        if (entered != 0)
        {
            context->frameState.mouse.position.enteredWindow = true;
            context->frameState.mouse.position.inWindow = true;
        }
        else
        {
            context->frameState.mouse.position.exitedWindow = true;
            context->frameState.mouse.position.inWindow = false;
        }
    }

    void onGlfwScrollEvent(InputContext* context, double xoffset, double yoffset) noexcept
    {
        context->frameState.mouse.scroll += vec2{ static_cast<float>(xoffset), static_cast<float>(yoffset) };
    }
}