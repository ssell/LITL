#include <vector>

#include "litl-platform/tests-input.hpp"

namespace litl::tests
{
    namespace
    {
        constexpr StringId MapId = "game"_sid;
        constexpr StringId Jump = "jump"_sid;
        constexpr StringId Fire = "fire"_sid;
        constexpr StringId Look = "look"_sid;
        constexpr StringId Zoom = "zoom"_sid;

        /// <summary>
        /// Counts what arrives through the callbacks. The functions and action maps are read directly.
        /// </summary>
        struct InputCaptureFixture : InputFixture
        {
            InputCapture capture{};
            InputState seenByUi{};

            uint32_t keyPresses{ 0u };
            uint32_t keyReleases{ 0u };
            uint32_t buttonPresses{ 0u };
            uint32_t buttonReleases{ 0u };
            uint32_t buttonReleasesInWindow{ 0u };
            uint32_t enters{ 0u };
            uint32_t exits{ 0u };
            uint32_t moves{ 0u };
            uint32_t scrolls{ 0u };
            uint32_t jumpPresses{ 0u };
            uint32_t jumpReleases{ 0u };
            uint32_t firePresses{ 0u };
            uint32_t fireReleases{ 0u };

            void startCapture()
            {
                start(InputConfiguration{
                    .actionMaps = { ActionMapDescriptor{
                        .name = "game",
                        .bindings = {
                            { "jump", { InputSource::fromKey(Key::Space) } },
                            { "fire", { InputSource::fromMouseButton(MouseButton::Left) } },
                            { "look", { InputSource::fromMouseDelta() } },
                            { "zoom", { InputSource::fromMouseScroll() } }
                        } } },
                    .defaultActionMap = "game" });

                callbacks.registerKeyCallback(Key::Space, [this](ServiceProvider&, Key, bool pressed, bool released, bool)
                    {
                        keyPresses += pressed ? 1u : 0u;
                        keyReleases += released ? 1u : 0u;
                        return InputCallbackResult::Continue;
                    });
                callbacks.registerMouseButtonCallback(MouseButton::Left, [this](ServiceProvider&, MousePosition const& mouse, MouseButton, bool pressed, bool released, bool)
                    {
                        buttonPresses += pressed ? 1u : 0u;
                        buttonReleases += released ? 1u : 0u;
                        buttonReleasesInWindow += (released && mouse.inWindow) ? 1u : 0u;
                        return InputCallbackResult::Continue;
                    });
                callbacks.registerMouseEnterExitCallback([this](ServiceProvider&, MousePosition const& mouse)
                    {
                        enters += mouse.enteredWindow ? 1u : 0u;
                        exits += mouse.exitedWindow ? 1u : 0u;
                        return InputCallbackResult::Continue;
                    });
                callbacks.registerMouseMoveCallback([this](ServiceProvider&, MousePosition const&) { ++moves; return InputCallbackResult::Continue; });
                callbacks.registerMouseScrollCallback([this](ServiceProvider&, MousePosition const&, vec2) { ++scrolls; return InputCallbackResult::Continue; });

                input.setCaptureFunction([this](InputState const& all) { seenByUi = all; return capture; });

                backend.enterWindowAt(100.0f, 100.0f);
                captureFrame();
                captureFrame();
                REQUIRE(enters == 1u);
                enters = 0u;
            }

            void captureFrame()
            {
                frame();

                const auto jump = action(MapId, Jump);
                const auto fire = action(MapId, Fire);
                jumpPresses += jump.pressed ? 1u : 0u;
                jumpReleases += jump.released ? 1u : 0u;
                firePresses += fire.pressed ? 1u : 0u;
                fireReleases += fire.released ? 1u : 0u;
            }

            void requireKeyCounts(uint32_t presses, uint32_t releases)
            {
                REQUIRE(keyPresses == presses);
                REQUIRE(jumpPresses == presses);
                REQUIRE(keyReleases == releases);
                REQUIRE(jumpReleases == releases);
            }

            void requireButtonCounts(uint32_t presses, uint32_t releases)
            {
                REQUIRE(buttonPresses == presses);
                REQUIRE(firePresses == presses);
                REQUIRE(buttonReleases == releases);
                REQUIRE(fireReleases == releases);
            }
        };
    }

    LITL_TEST_CASE_METHOD(InputCaptureFixture, "captured keyboard input is only seen by the UI", "[platform::input]")
    {
        startCapture();
        capture.keyboard = true;

        backend.pressKey(Key::Space);
        backend.type(U" ");
        captureFrame();

        REQUIRE(seenByUi.keyboard.pressed[static_cast<uint32_t>(Key::Space)]);
        REQUIRE(seenByUi.text.view() == U" ");
        REQUIRE_FALSE(input.getKeyPressed(Key::Space));
        REQUIRE_FALSE(input.getKeyHeld(Key::Space));
        REQUIRE(input.getTypedText().empty());

        backend.releaseKey(Key::Space);
        captureFrame();
        REQUIRE(seenByUi.keyboard.released[static_cast<uint32_t>(Key::Space)]);
        REQUIRE_FALSE(input.getKeyReleased(Key::Space));

        backend.tapKey(Key::Space);
        captureFrame();
        requireKeyCounts(0u, 0u);

        // The mouse is not affected
        backend.pressMouseButton(MouseButton::Left);
        captureFrame();
        REQUIRE(input.getMouseButtonHeld(MouseButton::Left));
        REQUIRE(input.getMouseInWindow());
        requireButtonCounts(1u, 0u);
    }
    LITL_END_TEST_CASE

    LITL_TEST_CASE_METHOD(InputCaptureFixture, "captured mouse input is only seen by the UI", "[platform::input]")
    {
        startCapture();
        capture.mouse = true;

        backend.moveMouseTo(150.0f, 100.0f);
        backend.pressMouseButton(MouseButton::Left);
        backend.scroll(0.0f, 1.0f);
        captureFrame();

        REQUIRE(seenByUi.mouse.position.xy.x() == 150.0f);
        REQUIRE(seenByUi.mouse.position.inWindow);
        REQUIRE(seenByUi.mouse.pressed[static_cast<uint32_t>(MouseButton::Left)]);
        REQUIRE(seenByUi.mouse.scroll.y() == 1.0f);

        REQUIRE_FALSE(input.getMouseButtonPressed(MouseButton::Left));
        REQUIRE_FALSE(input.getMouseButtonHeld(MouseButton::Left));
        REQUIRE(input.getMouseScroll().isZeroed());
        REQUIRE(input.getMousePosition().xyDelta.isZeroed());
        REQUIRE(input.getMousePosition().xy.x() == 100.0f);
        REQUIRE(action(MapId, Look).value.isZeroed());
        REQUIRE(action(MapId, Zoom).value.isZeroed());

        backend.releaseMouseButton(MouseButton::Left);
        captureFrame();
        requireButtonCounts(0u, 0u);
        REQUIRE(moves == 0u);
        REQUIRE(scrolls == 0u);

        // The keyboard is not affected
        backend.pressKey(Key::Space);
        backend.type(U" ");
        captureFrame();
        REQUIRE(input.getTypedText() == U" ");
        requireKeyCounts(1u, 0u);
    }
    LITL_END_TEST_CASE

    LITL_TEST_CASE_METHOD(InputCaptureFixture, "held input is released once when the capture starts", "[platform::input]")
    {
        startCapture();
        backend.pressKey(Key::Space);
        backend.pressMouseButton(MouseButton::Left);
        captureFrame();
        captureFrame();
        requireKeyCounts(1u, 0u);
        requireButtonCounts(1u, 0u);

        capture = InputCapture{ .mouse = true, .keyboard = true };

        captureFrame();
        REQUIRE(input.getKeyReleased(Key::Space));
        REQUIRE_FALSE(input.getKeyHeld(Key::Space));
        REQUIRE(input.getMouseButtonReleased(MouseButton::Left));
        REQUIRE_FALSE(input.getMouseButtonHeld(MouseButton::Left));

        captureFrame();
        captureFrame();
        backend.releaseKey(Key::Space);
        backend.releaseMouseButton(MouseButton::Left);
        captureFrame();
        capture = {};
        captureFrame();

        requireKeyCounts(1u, 1u);
        requireButtonCounts(1u, 1u);

        // Outside of the window, so that it is not mistaken for a click
        REQUIRE(buttonReleasesInWindow == 0u);
    }
    LITL_END_TEST_CASE

    LITL_TEST_CASE_METHOD(InputCaptureFixture, "input released on the frame that the capture starts is released once", "[platform::input]")
    {
        startCapture();
        backend.pressKey(Key::Space);
        captureFrame();

        capture.keyboard = true;
        backend.releaseKey(Key::Space);
        captureFrame();
        captureFrame();
        requireKeyCounts(1u, 1u);
    }
    LITL_END_TEST_CASE

    LITL_TEST_CASE_METHOD(InputCaptureFixture, "input held when the capture ends is hidden until pressed again", "[platform::input]")
    {
        startCapture();
        capture = InputCapture{ .mouse = true, .keyboard = true };
        backend.pressKey(Key::Space);
        backend.pressMouseButton(MouseButton::Left);
        captureFrame();

        capture = {};
        captureFrame();
        captureFrame();
        REQUIRE_FALSE(input.getKeyHeld(Key::Space));
        REQUIRE_FALSE(input.getMouseButtonHeld(MouseButton::Left));

        // Others are not
        backend.pressKey(Key::A);
        captureFrame();
        REQUIRE(input.getKeyPressed(Key::A));

        backend.releaseKey(Key::Space);
        backend.releaseMouseButton(MouseButton::Left);
        captureFrame();
        REQUIRE_FALSE(input.getKeyReleased(Key::Space));
        REQUIRE_FALSE(input.getMouseButtonReleased(MouseButton::Left));
        requireKeyCounts(0u, 0u);
        requireButtonCounts(0u, 0u);

        backend.pressKey(Key::Space);
        backend.pressMouseButton(MouseButton::Left);
        captureFrame();
        requireKeyCounts(1u, 0u);
        requireButtonCounts(1u, 0u);

        backend.releaseKey(Key::Space);
        backend.releaseMouseButton(MouseButton::Left);
        captureFrame();
        requireKeyCounts(1u, 1u);
        requireButtonCounts(1u, 1u);
        REQUIRE(buttonReleasesInWindow == 1u);
    }
    LITL_END_TEST_CASE

    LITL_TEST_CASE_METHOD(InputCaptureFixture, "hidden key that is released and pressed in one frame", "[platform::input]")
    {
        startCapture();
        capture.keyboard = true;
        backend.pressKey(Key::Space);
        captureFrame();
        capture = {};
        captureFrame();

        // Released and pressed, and still held. Only the press is new.
        backend.releaseKey(Key::Space);
        backend.pressKey(Key::Space);
        captureFrame();
        REQUIRE(input.getKeyPressed(Key::Space));
        REQUIRE(input.getKeyHeld(Key::Space));
        REQUIRE_FALSE(input.getKeyReleased(Key::Space));
        requireKeyCounts(1u, 0u);

        // The same, but also released again
        capture.keyboard = true;
        captureFrame();
        capture = {};
        captureFrame();
        requireKeyCounts(1u, 1u);
        backend.releaseKey(Key::Space);
        backend.tapKey(Key::Space);
        captureFrame();
        REQUIRE(input.getKeyPressed(Key::Space));
        REQUIRE(input.getKeyReleased(Key::Space));
        REQUIRE_FALSE(input.getKeyHeld(Key::Space));
        captureFrame();
        requireKeyCounts(2u, 2u);
    }
    LITL_END_TEST_CASE

    LITL_TEST_CASE_METHOD(InputCaptureFixture, "captured mouse leaves the window and enters it again", "[platform::input]")
    {
        startCapture();
        capture.mouse = true;
        captureFrame();
        captureFrame();
        REQUIRE(exits == 1u);
        REQUIRE_FALSE(input.getMouseInWindow());

        // Really leaving the window meanwhile is not a second exit
        backend.moveMouseTo(700.0f, 700.0f);
        backend.next.mouse.position.inWindow = false;
        backend.next.mouse.position.exitedWindow = true;
        captureFrame();
        backend.enterWindowAt(500.0f, 500.0f);
        captureFrame();
        REQUIRE(exits == 1u);
        REQUIRE(enters == 0u);

        capture = {};
        captureFrame();
        REQUIRE(enters == 1u);
        REQUIRE(input.getMouseInWindow());
        REQUIRE(input.getMousePosition().xy.x() == 500.0f);
        REQUIRE(input.getMousePosition().xyDelta.isZeroed());       // No jump

        backend.moveMouseTo(505.0f, 500.0f);
        captureFrame();
        REQUIRE(input.getMousePosition().xyDelta.x() == 5.0f);
        REQUIRE(action(MapId, Look).value.x() == 5.0f);
        REQUIRE(exits == 1u);
        REQUIRE(enters == 1u);
        REQUIRE(moves == 1u);
    }
    LITL_END_TEST_CASE

    LITL_TEST_CASE_METHOD(InputCaptureFixture, "mouse that is outside of the window when the capture ends", "[platform::input]")
    {
        startCapture();
        capture.mouse = true;
        captureFrame();

        // Such as when dragging something in the UI out of the window
        backend.moveMouseTo(900.0f, 900.0f);
        backend.next.mouse.position.inWindow = false;
        backend.next.mouse.position.exitedWindow = true;
        capture = {};
        captureFrame();
        REQUIRE(exits == 1u);
        REQUIRE(enters == 0u);
        REQUIRE_FALSE(input.getMouseInWindow());
        REQUIRE(input.getMousePosition().xyDelta.isZeroed());
    }
    LITL_END_TEST_CASE

    LITL_TEST_CASE_METHOD(InputCaptureFixture, "removing the capture function ends the capture", "[platform::input]")
    {
        startCapture();
        capture.keyboard = true;
        backend.pressKey(Key::Space);
        captureFrame();

        input.removeCaptureFunction();
        captureFrame();
        backend.releaseKey(Key::Space);
        captureFrame();
        requireKeyCounts(0u, 0u);

        backend.pressKey(Key::Space);
        captureFrame();
        requireKeyCounts(1u, 0u);
    }
    LITL_END_TEST_CASE

    LITL_TEST_CASE_METHOD(InputCaptureFixture, "only one capture function can be set", "[platform::input]")
    {
        startCapture();
        capture.keyboard = true;

        LITL_START_ASSERT_CAPTURE
        input.setCaptureFunction([](InputState const&) { return InputCapture{}; });
        LITL_END_ASSERT_CAPTURE

        // The first is still used
        backend.pressKey(Key::Space);
        captureFrame();
        requireKeyCounts(0u, 0u);
    }
    LITL_END_TEST_CASE

    LITL_TEST_CASE_METHOD(InputCaptureFixture, "the mouse is relative to its area", "[platform::input]")
    {
        startCapture();

        // Shown at half its size
        capture.mouseArea = InputMouseArea{ .offset = vec2{ 40.0f, 60.0f }, .size = vec2{ 200.0f, 100.0f }, .scale = vec2{ 2.0f, 2.0f } };

        // The mouse did not move, only the area did.
        captureFrame();
        REQUIRE(input.getMousePosition().xy == vec2{ 120.0f, 80.0f });
        REQUIRE(input.getMousePosition().xyDelta == vec2{ 0.0f, 0.0f });
        REQUIRE(enters == 0u);
        REQUIRE(exits == 0u);

        backend.moveMouseTo(105.0f, 99.0f);
        captureFrame();
        REQUIRE(seenByUi.mouse.position.xy == vec2{ 105.0f, 99.0f });
        REQUIRE(input.getMousePosition().xy == vec2{ 130.0f, 78.0f });
        REQUIRE(input.getMousePosition().xyDelta == vec2{ 10.0f, -2.0f });

        // The panel is moved
        capture.mouseArea->offset = vec2{ 0.0f, 0.0f };
        captureFrame();
        REQUIRE(input.getMousePosition().xy == vec2{ 210.0f, 198.0f });
        REQUIRE(input.getMousePosition().xyDelta == vec2{ 0.0f, 0.0f });
    }
    LITL_END_TEST_CASE

    LITL_TEST_CASE_METHOD(InputCaptureFixture, "a mouse outside of its area has left the window", "[platform::input]")
    {
        startCapture();
        capture.mouseArea = InputMouseArea{ .offset = vec2{ 50.0f, 50.0f }, .size = vec2{ 100.0f, 100.0f } };
        captureFrame();

        // Dragged out of the area and released there
        backend.pressMouseButton(MouseButton::Left);
        captureFrame();
        backend.moveMouseTo(200.0f, 100.0f);
        captureFrame();
        REQUIRE(input.getMouseButtonHeld(MouseButton::Left));
        REQUIRE_FALSE(input.getMouseInWindow());
        REQUIRE(exits == 1u);

        backend.releaseMouseButton(MouseButton::Left);
        captureFrame();
        requireButtonCounts(1u, 1u);
        REQUIRE(buttonReleasesInWindow == 0u);
        REQUIRE(exits == 1u);

        // The left edge belongs to the area, and the right edge does not.
        backend.moveMouseTo(50.0f, 100.0f);
        captureFrame();
        REQUIRE(input.getMouseInWindow());
        REQUIRE(input.getMousePosition().xyDelta == vec2{ 0.0f, 0.0f });
        REQUIRE(enters == 1u);

        backend.moveMouseTo(150.0f, 100.0f);
        captureFrame();
        REQUIRE_FALSE(input.getMouseInWindow());
        REQUIRE(exits == 2u);

        // Captured while it is outside, and back inside afterwards
        capture.mouse = true;
        captureFrame();
        REQUIRE(exits == 2u);

        capture.mouse = false;
        backend.moveMouseTo(100.0f, 100.0f);
        captureFrame();
        REQUIRE(input.getMouseInWindow());
        REQUIRE(enters == 2u);
        REQUIRE(input.getMousePosition().xyDelta == vec2{ 0.0f, 0.0f });
    }
    LITL_END_TEST_CASE

    LITL_TEST_CASE("input filter changes nothing without a capture", "[platform::input]")
    {
        // Every combination of the three bits of two keys, for each pair of following frames.
        InputFilter filter{};
        uint32_t differences = 0u;

        for (uint32_t previous = 0u; previous < 64u; ++previous)
        {
            for (uint32_t current = 0u; current < 64u; ++current)
            {
                for (const uint32_t bits : { previous, current })
                {
                    InputState state{};
                    for (uint32_t key = 0u; key < 2u; ++key)
                    {
                        const uint32_t keyBits = bits >> (key * 3u);
                        state.keyboard.pressed[key + 1u] = (keyBits & 1u) != 0u;
                        state.keyboard.down[key + 1u] = (keyBits & 2u) != 0u;
                        state.keyboard.released[key + 1u] = (keyBits & 4u) != 0u;
                    }

                    state.mouse.position.xy = vec2{ static_cast<float>(bits), 1.0f };
                    state.mouse.position.enteredWindow = (bits & 1u) != 0u;
                    state.mouse.position.exitedWindow = (bits & 2u) != 0u;
                    state.mouse.position.inWindow = (bits & 4u) != 0u;
                    state.mouse.scroll = vec2{ 0.0f, 1.0f };
                    state.text.add(U'a');

                    InputState filtered = state;
                    filter.apply(filtered, {});

                    const bool same =
                        (filtered.keyboard.pressed == state.keyboard.pressed) &&
                        (filtered.keyboard.down == state.keyboard.down) &&
                        (filtered.keyboard.released == state.keyboard.released) &&
                        (filtered.mouse.position.xy.x() == state.mouse.position.xy.x()) &&
                        (filtered.mouse.position.enteredWindow == state.mouse.position.enteredWindow) &&
                        (filtered.mouse.position.exitedWindow == state.mouse.position.exitedWindow) &&
                        (filtered.mouse.position.inWindow == state.mouse.position.inWindow) &&
                        (filtered.mouse.scroll.y() == 1.0f) &&
                        (filtered.text.view() == state.text.view());

                    differences += same ? 0u : 1u;
                }
            }
        }

        REQUIRE(differences == 0u);
    }
    LITL_END_TEST_CASE
}
