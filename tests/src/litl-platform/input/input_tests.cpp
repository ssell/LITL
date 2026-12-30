#include <string>
#include <thread>

#include "litl-core/thread.hpp"
#include "litl-platform/tests-input.hpp"
#include "litl-platform/input/processedInputTracker.hpp"

namespace litl::tests
{
    // -------------------------------------------------------------------------------------
    // Raw key / mouse state
    // -------------------------------------------------------------------------------------

    LITL_TEST_CASE_METHOD(InputFixture, "key press, hold, and release", "[platform::input]")
    {
        start();

        backend.pressKey(Key::W);
        frame();
        REQUIRE(input.getKeyPressed(Key::W));
        REQUIRE(input.getKeyHeld(Key::W));
        REQUIRE_FALSE(input.getKeyReleased(Key::W));

        frame();
        REQUIRE_FALSE(input.getKeyPressed(Key::W));
        REQUIRE(input.getKeyHeld(Key::W));
        REQUIRE_FALSE(input.getKeyReleased(Key::W));

        backend.releaseKey(Key::W);
        frame();
        REQUIRE_FALSE(input.getKeyPressed(Key::W));
        REQUIRE_FALSE(input.getKeyHeld(Key::W));
        REQUIRE(input.getKeyReleased(Key::W));

        frame();
        REQUIRE_FALSE(input.getKeyPressed(Key::W));
        REQUIRE_FALSE(input.getKeyHeld(Key::W));
        REQUIRE_FALSE(input.getKeyReleased(Key::W));
    }
    LITL_END_TEST_CASE

    LITL_TEST_CASE_METHOD(InputFixture, "single-frame tap is pressed and released but not held", "[platform::input]")
    {
        start();

        backend.tapKey(Key::Space);
        frame();

        REQUIRE(input.getKeyPressed(Key::Space));
        REQUIRE(input.getKeyReleased(Key::Space));
        REQUIRE_FALSE(input.getKeyHeld(Key::Space));
    }
    LITL_END_TEST_CASE

    LITL_TEST_CASE_METHOD(InputFixture, "mouse button press and release", "[platform::input]")
    {
        start();

        backend.pressMouseButton(MouseButton::Left);
        frame();
        REQUIRE(input.getMouseButtonPressed(MouseButton::Left));
        REQUIRE(input.getMouseButtonHeld(MouseButton::Left));

        backend.releaseMouseButton(MouseButton::Left);
        frame();
        REQUIRE(input.getMouseButtonReleased(MouseButton::Left));
        REQUIRE_FALSE(input.getMouseButtonHeld(MouseButton::Left));
    }
    LITL_END_TEST_CASE

    // -------------------------------------------------------------------------------------
    // Mouse delta and scroll
    // -------------------------------------------------------------------------------------

    LITL_TEST_CASE_METHOD(InputFixture, "mouse delta is the change in position between polls", "[platform::input]")
    {
        start();

        backend.enterWindowAt(100.0f, 100.0f);
        frame();

        backend.moveMouseTo(110.0f, 95.0f);
        frame();
        REQUIRE(input.getMousePosition().xyDelta.x() == 10.0f);
        REQUIRE(input.getMousePosition().xyDelta.y() == -5.0f);

        frame();
        REQUIRE(input.getMousePosition().xyDelta.isZeroed());
    }
    LITL_END_TEST_CASE

    LITL_TEST_CASE_METHOD(InputFixture, "entering the window suppresses the delta for that poll", "[platform::input]")
    {
        start();

        backend.moveMouseTo(10.0f, 10.0f);
        frame();

        backend.enterWindowAt(500.0f, 500.0f);
        frame();
        REQUIRE(input.getMouseEntered());
        REQUIRE(input.getMousePosition().xyDelta.isZeroed());

        backend.moveMouseTo(505.0f, 500.0f);
        frame();
        REQUIRE(input.getMousePosition().xyDelta.x() == 5.0f);
    }
    LITL_END_TEST_CASE

    LITL_TEST_CASE_METHOD(InputFixture, "cursor mode changes suppress the delta for that poll", "[platform::input]")
    {
        start();

        backend.enterWindowAt(100.0f, 100.0f);
        frame();

        // Entering Disabled jumps to a virtual cursor position.
        input.setCursorMode(CursorMode::Disabled);
        backend.moveMouseTo(4000.0f, 3000.0f);
        frame();
        REQUIRE(input.getMousePosition().xyDelta.isZeroed());

        backend.moveMouseTo(4010.0f, 3000.0f);
        frame();
        REQUIRE(input.getMousePosition().xyDelta.x() == 10.0f);

        // Leaving Disabled restores the real cursor position, which can also jump.
        input.setCursorMode(CursorMode::Normal);
        backend.moveMouseTo(100.0f, 100.0f);
        frame();
        REQUIRE(input.getMousePosition().xyDelta.isZeroed());
    }
    LITL_END_TEST_CASE

    LITL_TEST_CASE_METHOD(InputFixture, "scroll is reported for a single poll", "[platform::input]")
    {
        start();

        backend.scroll(0.0f, 2.0f);
        frame();
        REQUIRE(input.getMouseScroll().y() == 2.0f);

        frame();
        REQUIRE(input.getMouseScroll().isZeroed());
    }
    LITL_END_TEST_CASE

    // -------------------------------------------------------------------------------------
    // Generic input sources
    // -------------------------------------------------------------------------------------

    LITL_TEST_CASE_METHOD(InputFixture, "generic input source state matches the typed queries", "[platform::input]")
    {
        start();

        backend.enterWindowAt(0.0f, 0.0f);
        frame();

        backend.pressKey(Key::W);
        backend.pressMouseButton(MouseButton::Right);
        backend.moveMouseTo(3.0f, 4.0f);
        backend.scroll(0.0f, -1.0f);
        frame();

        const auto key = input.getGenericInputSourceState(InputSource::fromKey(Key::W));
        REQUIRE(key.pressed);
        REQUIRE(key.held);
        REQUIRE_FALSE(key.released);

        const auto button = input.getGenericInputSourceState(InputSource::fromMouseButton(MouseButton::Right));
        REQUIRE(button.pressed);
        REQUIRE(button.held);

        const auto delta = input.getGenericInputSourceState(InputSource::fromMouseDelta());
        REQUIRE(delta.xyDelta.x() == 3.0f);
        REQUIRE(delta.xyDelta.y() == 4.0f);

        const auto scroll = input.getGenericInputSourceState(InputSource::fromMouseScroll());
        REQUIRE(scroll.xyDelta.y() == -1.0f);

        const auto idle = input.getGenericInputSourceState(InputSource::fromKey(Key::Q));
        REQUIRE_FALSE(idle.isActive());
    }
    LITL_END_TEST_CASE

    LITL_TEST_CASE("input source state merge", "[platform::input]")
    {
        const InputSourceState a{ .pressed = true, .held = true, .released = false, .xyDelta = vec2{ 1.0f, 2.0f } };
        const InputSourceState b{ .pressed = false, .held = false, .released = true, .xyDelta = vec2{ 3.0f, -1.0f } };

        const auto merged = InputSourceState::merge(a, b);

        REQUIRE(merged.pressed);
        REQUIRE(merged.held);
        REQUIRE(merged.released);
        REQUIRE(merged.xyDelta.x() == 4.0f);
        REQUIRE(merged.xyDelta.y() == 1.0f);
    }
    LITL_END_TEST_CASE

    // -------------------------------------------------------------------------------------
    // Raw callbacks dispatched through Input
    // -------------------------------------------------------------------------------------

    LITL_TEST_CASE_METHOD(InputFixture, "raw key callbacks fire on edges only", "[platform::input]")
    {
        start();

        uint32_t count = 0u;
        callbacks.registerKeyCallback(Key::W, [&count](ServiceProvider&, Key, bool, bool, bool) { ++count; return InputCallbackResult::Continue; });

        backend.pressKey(Key::W);
        frame();
        REQUIRE(count == 1u);

        frame();                // held, no edge
        REQUIRE(count == 1u);

        backend.releaseKey(Key::W);
        frame();
        REQUIRE(count == 2u);
    }
    LITL_END_TEST_CASE

    LITL_TEST_CASE_METHOD(InputFixture, "raw mouse move callback receives the delta", "[platform::input]")
    {
        start();

        vec2 received{};
        callbacks.registerMouseMoveCallback([&received](ServiceProvider&, MousePosition const& mouse) { received = mouse.xyDelta; return InputCallbackResult::Continue; });

        backend.enterWindowAt(50.0f, 50.0f);
        frame();

        backend.moveMouseTo(52.0f, 47.0f);
        frame();

        REQUIRE(received.x() == 2.0f);
        REQUIRE(received.y() == -3.0f);
    }
    LITL_END_TEST_CASE

    // -------------------------------------------------------------------------------------
    // ProcessedInputTracker
    // -------------------------------------------------------------------------------------

    LITL_TEST_CASE("processed input tracker", "[platform::input]")
    {
        ProcessedInputTracker tracker{};

        const auto key = InputSource::fromKey(Key::W);
        const auto delta = InputSource::fromMouseDelta();
        const auto scroll = InputSource::fromMouseScroll();

        SECTION("starts with nothing processed")
        {
            REQUIRE_FALSE(tracker.isProcessed(key));
            REQUIRE_FALSE(tracker.isProcessed(delta));
            REQUIRE_FALSE(tracker.isProcessed(scroll));
        }

        SECTION("unknown sources are always treated as processed")
        {
            REQUIRE(tracker.isProcessed(InputSource{}));
        }

        SECTION("marking mouse delta does not mark scroll")
        {
            tracker.markProcessed(delta);
            REQUIRE(tracker.isProcessed(delta));
            REQUIRE_FALSE(tracker.isProcessed(scroll));
        }

        SECTION("sources with equal codes but different types do not alias")
        {
            const auto sameCodeKey = InputSource::fromKey(static_cast<Key>(static_cast<uint32_t>(MouseButton::Left)));
            const auto button = InputSource::fromMouseButton(MouseButton::Left);
            const auto gamepadButton = InputSource::fromGamepadButton(static_cast<GamepadButton>(0u));
            const auto gamepadAxis = InputSource::fromGamepadAxis(static_cast<GamepadAxis>(0u));

            tracker.markProcessed(button);
            tracker.markProcessed(gamepadButton);

            REQUIRE(tracker.isProcessed(button));
            REQUIRE(tracker.isProcessed(gamepadButton));
            REQUIRE_FALSE(tracker.isProcessed(sameCodeKey));
            REQUIRE_FALSE(tracker.isProcessed(gamepadAxis));
        }

        SECTION("last gamepad axis is in range")
        {
            const auto lastAxis = InputSource::fromGamepadAxis(static_cast<GamepadAxis>(static_cast<uint32_t>(GamepadAxis::Count) - 1u));
            tracker.markProcessed(lastAxis);
            REQUIRE(tracker.isProcessed(lastAxis));
        }

        SECTION("reset clears everything")
        {
            tracker.markProcessed(key);
            tracker.markProcessed(delta);
            tracker.reset();

            REQUIRE_FALSE(tracker.isProcessed(key));
            REQUIRE_FALSE(tracker.isProcessed(delta));
        }
    }
    LITL_END_TEST_CASE

    // -------------------------------------------------------------------------------------
    // Text, clipboard, and cursor shape
    // -------------------------------------------------------------------------------------

    LITL_TEST_CASE_METHOD(InputFixture, "typed text is in order and only there for one frame", "[platform::input]")
    {
        start();
        REQUIRE(input.getTypedText().empty());

        backend.type(U"h\u00E9");
        backend.type(U"\U0001F600!");
        frame();
        REQUIRE(input.getTypedText() == U"h\u00E9\U0001F600!");

        backend.type(U"a");
        frame();
        REQUIRE(input.getTypedText() == U"a");

        frame();
        REQUIRE(input.getTypedText().empty());
    }
    LITL_END_TEST_CASE

    LITL_TEST_CASE_METHOD(InputFixture, "typed text that does not fit is dropped", "[platform::input]")
    {
        start();
        const std::u32string full(TextState::MaxCharacters, U'a');

        backend.type(full);
        REQUIRE(backend.next.text.droppedCount == 0u);
        backend.type(U"bc");
        REQUIRE(backend.next.text.droppedCount == 2u);
        frame();
        REQUIRE(input.getTypedText() == full);

        backend.type(U"d");
        REQUIRE(backend.next.text.droppedCount == 0u);
        frame();
        REQUIRE(input.getTypedText() == U"d");
    }
    LITL_END_TEST_CASE

    LITL_TEST_CASE_METHOD(InputFixture, "typing does not press keys", "[platform::input]")
    {
        start();

        backend.type(U"a");
        frame();
        REQUIRE_FALSE(input.getKeyPressed(Key::A));

        backend.tapKey(Key::A);
        frame();
        REQUIRE(input.getKeyPressed(Key::A));
        REQUIRE(input.getTypedText().empty());
    }
    LITL_END_TEST_CASE

    LITL_TEST_CASE_METHOD(InputFixture, "clipboard and cursor shape only work on the main thread", "[platform::input]")
    {
        ThreadInfo::setMainThread();
        start();

        input.setClipboardText(std::string_view{ "not this" }.substr(4u));
        REQUIRE(backend.clipboard == "this");
        REQUIRE(input.getClipboardText() == "this");
        input.setCursorShape(CursorShape::Hand);
        REQUIRE(backend.cursorShape == CursorShape::Hand);

        const auto onOtherThread = [](auto&& func) { std::thread thread{ func }; thread.join(); };

        LITL_START_ASSERT_CAPTURE
        onOtherThread([&]() { input.setClipboardText("other"); });
        LITL_END_ASSERT_CAPTURE

        LITL_START_ASSERT_CAPTURE
        onOtherThread([&]() { input.setCursorShape(CursorShape::Text); });
        LITL_END_ASSERT_CAPTURE

        std::string text{ "before" };
        LITL_START_ASSERT_CAPTURE
        onOtherThread([&]() { text = input.getClipboardText(); });
        LITL_END_ASSERT_CAPTURE

        REQUIRE(text.empty());
        REQUIRE(backend.clipboard == "this");
        REQUIRE(backend.cursorShape == CursorShape::Hand);
    }
    LITL_END_TEST_CASE

    // -------------------------------------------------------------------------------------
    // Multiple Collections (engine and user)
    // -------------------------------------------------------------------------------------

    LITL_TEST_CASE_METHOD(InputFixture, "input events reach each collection until consumed", "[platform::input]")
    {
        start();

        InputCallbacks userCallbacks{};
        InputCallbacks* const collections[]{ &callbacks, &userCallbacks };
        uint32_t engineCount = 0u;
        uint32_t userKeyCount = 0u;
        uint32_t userButtonCount = 0u;

        callbacks.registerKeyCallback(Key::A, [&](ServiceProvider&, Key, bool, bool, bool) { ++engineCount; return InputCallbackResult::Continue; });
        callbacks.registerKeyCallback(Key::B, [&](ServiceProvider&, Key, bool, bool, bool) { ++engineCount; return InputCallbackResult::Consume; });
        callbacks.registerMouseButtonCallback(MouseButton::Left, [&](ServiceProvider&, MousePosition const&, MouseButton, bool, bool, bool) { ++engineCount; return InputCallbackResult::Consume; });

        userCallbacks.registerKeyCallback(Key::A, [&](ServiceProvider&, Key, bool, bool, bool) { ++userKeyCount; return InputCallbackResult::Continue; });
        userCallbacks.registerKeyCallback(Key::B, [&](ServiceProvider&, Key, bool, bool, bool) { ++userKeyCount; return InputCallbackResult::Continue; });
        userCallbacks.registerMouseButtonCallback(MouseButton::Left, [&](ServiceProvider&, MousePosition const&, MouseButton, bool, bool, bool) { ++userButtonCount; return InputCallbackResult::Continue; });

        backend.tapKey(Key::A);
        backend.tapKey(Key::B);
        backend.pressMouseButton(MouseButton::Left);
        input.poll();
        input.triggerCallbacks(*services, collections);

        REQUIRE(engineCount == 3u);
        REQUIRE(userKeyCount == 1u);            // Only A, as the first collection consumed B
        REQUIRE(userButtonCount == 0u);
    }
    LITL_END_TEST_CASE
}