#ifndef LITL_ENGINE_INPUT_ACTIONS_H__
#define LITL_ENGINE_INPUT_ACTIONS_H__

#include <span>
#include <memory>
#include <optional>

#include "litl-core/api.hpp"
#include "litl-core/authority.hpp"
#include "litl-core/stringId.hpp"
#include "litl-platform/input/inputSource.hpp"
#include "litl-platform/input/actionMapHandle.hpp"
#include "litl-platform/input/actionMapState.hpp"

namespace litl
{
    class Engine;
    class EngineCallbacks;
    class ServiceProvider;
    class Input;
    class InputCallbacks;
    struct InputConfiguration;

    /// <summary>
    /// Service built on top of Input that allows for more sophisticated input operations.
    /// It does not replace raw Input queries or callbacks, but allows for features such as:
    /// 
    /// * Unified Input: Multiple input sources tied to the same event. For example, both W and UpArrow keys tied to "MoveForward".
    /// * Automatic Cursor Mode Update: Cursor mode is updated to match whichever ActionMap is the active map.
    /// * Down-Stack Propagation: ActionMaps can allow, or prevent, cascading action propagation. For example, menus may want to prevent actions from reaching underlying gameplay action maps.
    /// 
    /// InputActions manages active/propagating actions via an internal stack. The map at the top of the stack is the current active map
    /// and controls setting such as cursor mode. Each map can allow, or disallow, unconsumed actions from propagating down the stack.
    /// To enable an action map, the caller must invoke pushMap. This will enqueue a command to place the map at the top of the stack.
    /// When the map is no longer in use, the caller is then responsible for calling popMap.
    /// 
    /// Note that the push/pop does not have to be in-sync. For example if the game allows for multiple menus which do not take over
    /// input, the menus can be closed in whichever order that the player wishes.
    /// 
    /// Additionally, the same action map may be present in the stack at the same time. If multiple GUI elements all call pushMap("Menu")
    /// then "Menu" will be in the stack more than once. This is fine as consumed actions, even if propagation is allowed, do not fall down the stack.
    /// So even with multiple instances of "Menu" on the stack, the actual "Menu" action map will only trigger once per action.
    /// 
    /// Finally, InputActions is thread-safe and can be safely used from a parallel ECS system. Pushing and popping maps are both deferred commands that are not processed until a safe sync point.
    /// </summary>
    class InputActions final
    {
    public:

        LITL_API InputActions();
        LITL_API ~InputActions();

        InputActions(InputActions const&) = delete;
        InputActions operator=(InputActions const&) = delete;

        /// <summary>
        /// Sets up InputActions with DI services.
        /// All action maps are created from those defined in the injected Configuration's InputConfiguration.
        /// </summary>
        LITL_API void setup(InputConfiguration const& config) noexcept;

        /// <summary>
        /// Updates the action callbacks once per frame.
        /// </summary>
        LITL_API void update(Input const& input) noexcept;

        /// <summary>
        /// Triggers the callbacks for everything that happened since the last update.
        /// The collections are called in order, and once an event is consumed it does not reach the ones after.
        /// </summary>
        LITL_API void triggerCallbacks(ServiceProvider& services, std::span<InputCallbacks* const> callbacks) noexcept;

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

    private:

        struct Impl;
        std::unique_ptr<Impl> m_pImpl{ nullptr };
    };
}

#endif