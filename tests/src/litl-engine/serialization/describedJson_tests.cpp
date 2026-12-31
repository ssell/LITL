#include <bit>
#include <cmath>
#include <limits>
#include <memory>
#include <string>
#include <vector>

#include "tests.hpp"
#include "litl-core/job/jobScheduler.hpp"
#include "litl-core/reflection.hpp"
#include "litl-core/services/serviceCollection.hpp"
#include "litl-core/services/serviceProvider.hpp"
#include "litl-core/shortText.hpp"
#include "litl-ecs/frameCallbacks.hpp"
#include "litl-ecs/world.hpp"
#include "litl-engine/ecs/components/transform.hpp"
#include "litl-engine/lights/directional/directionalLight.hpp"
#include "litl-engine/lights/point/pointLight.hpp"
#include "litl-engine/render/postProcessSettings.hpp"
#include "litl-engine/serialization/describedJson.hpp"

namespace litl::tests::DescribedJsonTest
{
    enum class Shape : uint8_t
    {
        Circle,
        Square,
        Count
    };

    struct Inner
    {
        float start{ 1.0f };
        float end{ 2.0f };

        bool operator==(Inner const&) const = default;
    };

    /// <summary>
    /// Has every kind of field.
    /// </summary>
    struct Everything
    {
        bool enabled{ false };
        int32_t offset{ 0 };
        uint32_t count{ 0u };
        float intensity{ 0.0f };
        vec2 size{ 0.0f, 0.0f };
        vec3 position{ 0.0f, 0.0f, 0.0f };
        vec4 plane{ 0.0f, 0.0f, 0.0f, 0.0f };
        quat rotation{ quat::identity() };
        color tint{ 0.0f, 0.0f, 0.0f, 0.0f };
        Shape shape{ Shape::Circle };
        ShortText title{};
        Inner inner{};
        float hidden{ 7.0f };

        bool operator==(Everything const&) const = default;
    };

    using Problems = std::vector<std::string>;
}

LITL_DESCRIBE_ENUM(litl::tests::DescribedJsonTest::Shape,
    LITL_ENUM_VALUE(Circle, "Circle"),
    LITL_ENUM_VALUE(Square, "Square"));

LITL_DESCRIBE(litl::tests::DescribedJsonTest::Inner,
    LITL_FIELD(start),
    LITL_FIELD(end));

LITL_DESCRIBE(litl::tests::DescribedJsonTest::Everything,
    LITL_FIELD(enabled),
    LITL_FIELD(offset),
    LITL_FIELD(count),
    LITL_FIELD(intensity, { .min = 0.0f, .max = 1.0f }),
    LITL_FIELD(size),
    LITL_FIELD(position),
    LITL_FIELD(plane),
    LITL_FIELD(rotation),
    LITL_FIELD(tint),
    LITL_FIELD(shape),
    LITL_FIELD(title),
    LITL_FIELD(inner),
    LITL_FIELD(hidden, { .notSaved = true }));

namespace litl::tests::DescribedJsonTest
{
    namespace
    {
        [[nodiscard]] Everything createEverything()
        {
            return Everything{
                .enabled = true,
                .offset = std::numeric_limits<int32_t>::lowest(),
                .count = std::numeric_limits<uint32_t>::max(),
                .intensity = 0.95f,
                .size = vec2{ 0.1f, -0.2f },
                .position = vec3{ 1.0f, 1e-20f, 1e20f },
                .plane = vec4{ 1.0f / 3.0f, 2.0f, 3.0f, 4.5f },
                .rotation = quat::fromEuler(10.0f, 20.0f, 30.0f),
                .tint = color{ 0.1f, 0.2f, 0.3f, 0.4f },
                .shape = Shape::Square,
                .title = "A \"quoted\" \\ caf\xC3\xA9\n",
                .inner = Inner{ 3.0f, 4.0f }
            };
        }

        /// <summary>
        /// Exactly equal, unlike the == of the math types.
        /// </summary>
        [[nodiscard]] bool sameBits(quat const& a, quat const& b)
        {
            return (a.x() == b.x()) && (a.y() == b.y()) && (a.z() == b.z()) && (a.w() == b.w());
        }

        /// <summary>
        /// The JSON of a changed Everything, with one part of it replaced.
        /// </summary>
        [[nodiscard]] std::string createJsonWith(std::string_view part, std::string_view replacement)
        {
            Problems problems{};
            std::string json = writeDescribedJson(createEverything(), problems);
            const auto position = json.find(part);

            INFO(json);
            INFO(part);
            REQUIRE(position != std::string::npos);
            return json.replace(position, part.size(), replacement);
        }

        /// <summary>
        /// Requires that there is one problem, that it names the field, and that all other fields are still read.
        /// </summary>
        /// <param name="reset">Gives the field its default value, which it should have after reading.</param>
        template<typename Reset>
        void requireSkipped(std::string_view part, std::string_view replacement, std::string_view path, Reset&& reset)
        {
            Everything read{};
            Problems problems{};
            const auto json = createJsonWith(part, replacement);

            INFO(json);
            REQUIRE(readDescribedJson(read, json, problems));
            REQUIRE(problems.size() == 1u);
            INFO(problems[0]);
            REQUIRE(problems[0].starts_with("'" + std::string{ path } + "'"));

            Everything expected = createEverything();
            reset(expected);
            REQUIRE(read == expected);
        }
    }

    LITL_TEST_CASE("Described JSON has the expected text", "[engine::serialization]")
    {
        // Existing files can no longer be read if this changes.
        Problems problems{};
        const auto json = writeDescribedJson(Everything{
            .enabled = true, .offset = -5, .count = 6u, .intensity = 0.95f, .size = vec2{ 1.0f, 2.5f }, .position = vec3{ 1.0f, 2.0f, 3.0f },
            .plane = vec4{ 1.0f, 2.0f, 3.0f, 4.0f }, .rotation = quat{ 1.0f, 0.0f, 0.0f, 0.0f }, .tint = color{ 0.1f, 0.2f, 0.3f, 1.0f }, .shape = Shape::Square, .title = "Red Cube" }, problems);

        REQUIRE(problems.empty());
        REQUIRE(json == R"({
   "enabled": true,
   "offset": -5,
   "count": 6,
   "intensity": 0.95,
   "size": [1, 2.5],
   "position": [1, 2, 3],
   "plane": [1, 2, 3, 4],
   "rotation": [0, 0, 0, 1],
   "tint": [0.1, 0.2, 0.3, 1],
   "shape": "Square",
   "title": "Red Cube",
   "inner": {
      "start": 1,
      "end": 2
   }
})");
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Described JSON round trip of every kind", "[engine::serialization]")
    {
        Problems problems{};
        const Everything original = createEverything();
        const auto json = writeDescribedJson(original, problems);

        Everything read{};
        REQUIRE(readDescribedJson(read, json, problems));
        REQUIRE(problems.empty());
        REQUIRE(read == original);
        REQUIRE(sameBits(read.rotation, original.rotation));
        REQUIRE(read.position.y() == original.position.y());
        REQUIRE(read.position.z() == original.position.z());

        // Writing it again gives the same text, so saving a scene without changes does not change the file.
        REQUIRE(writeDescribedJson(read, problems) == json);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Described JSON round trip of floats", "[engine::serialization]")
    {
        uint32_t failedCount = 0u;

        for (uint32_t bits = 0u; bits < 0x7F800000u; bits += 3999971u)
        {
            for (const uint32_t sign : { 0u, 0x80000000u })
            {
                Problems problems{};
                const Inner original{ .start = std::bit_cast<float>(bits | sign), .end = std::nextafter(std::bit_cast<float>(bits | sign), 1.0f) };
                Inner read{};
                failedCount += (readDescribedJson(read, writeDescribedJson(original, problems), problems) && problems.empty() && (read == original)) ? 0u : 1u;
            }
        }

        REQUIRE(failedCount == 0u);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Described JSON round trip of the engine types", "[engine::serialization]")
    {
        Problems problems{};

        // The version of the World is 0 until a frame has run, which is also that of a new Transform.
        ServiceCollection collection{};
        collection.addSingleton<JobScheduler>();
        auto serviceProvider = collection.build();
        World world{};
        world.setup((*serviceProvider), std::make_shared<FrameCallbacks>());
        world.finalize();
        world.run(0.1f, 0.1f);

        const auto transform = Transform::create(vec3{ 1.5f, -2.0f, 0.1f }, quat::fromEuler(10.0f, 20.0f, 30.0f), 2.5f);
        Transform readTransform{};
        REQUIRE(readTransform.getVersion() != World::getVersion());
        REQUIRE(readDescribedJson(readTransform, writeDescribedJson(transform, problems), problems));
        REQUIRE(readTransform.getPosition() == transform.getPosition());
        REQUIRE(sameBits(static_cast<Transform const&>(readTransform).getRotation(), transform.getRotation()));
        REQUIRE(readTransform.getUniformScale() == 2.5f);
        REQUIRE(readTransform.getVersion() == World::getVersion());

        const PointLight point{ .color = color{ 1.0f, 0.95f, 0.8f, 1.0f }, .intensity = 65.3f, .range = 12.1f, .castsShadows = true };
        PointLight readPoint{};
        REQUIRE(readDescribedJson(readPoint, writeDescribedJson(point, problems), problems));
        REQUIRE(readPoint.color == point.color);
        REQUIRE(readPoint.intensity == point.intensity);
        REQUIRE(readPoint.range == point.range);
        REQUIRE(readPoint.castsShadows == point.castsShadows);

        const DirectionalLight directional{
            .color = color{ 0.9f, 0.8f, 0.7f, 1.0f }, .intensity = 1234.5f,
            .shadowBias = ShadowBiasSettings{ .depthBiasConstantFactor = -3.0f, .depthBiasSlopeFactor = -4.0f, .depthBiasClamp = 5.0f, .normalOffsetTexels = 6.0f },
            .castsShadows = true, .overridesDepthBias = true };
        DirectionalLight readDirectional{};
        REQUIRE(readDescribedJson(readDirectional, writeDescribedJson(directional, problems), problems));
        REQUIRE(readDirectional.color == directional.color);
        REQUIRE(readDirectional.intensity == directional.intensity);
        REQUIRE(readDirectional.shadowBias.depthBiasConstantFactor == -3.0f);
        REQUIRE(readDirectional.shadowBias.depthBiasSlopeFactor == -4.0f);
        REQUIRE(readDirectional.shadowBias.depthBiasClamp == 5.0f);
        REQUIRE(readDirectional.shadowBias.normalOffsetTexels == 6.0f);
        REQUIRE(readDirectional.castsShadows);
        REQUIRE(readDirectional.overridesDepthBias);

        PostProcessSettings settings = DefaultPostProcessKhronos;
        settings.ssao = SsaoSettings{ .radius = 0.75f, .intensity = 2.0f };
        settings.bloom = BloomSettings{ .intensity = 0.1f, .radius = 0.2f };
        settings.vignette = VignetteSettings{ .intensity = 0.3f, .smoothness = 0.4f, .roundness = 0.6f };
        settings.debugView = DebugView::Normal;
        PostProcessSettings readSettings{};
        const auto settingsJson = writeDescribedJson(settings, problems);
        REQUIRE(readDescribedJson(readSettings, settingsJson, problems));
        REQUIRE(readSettings.toneMapper == ToneMapper::KhronosNeutralPBR);
        REQUIRE(readSettings.ev100 == settings.ev100);
        REQUIRE(readSettings.ssao.radius == 0.75f);
        REQUIRE(readSettings.ssao.intensity == 2.0f);
        REQUIRE(readSettings.bloom.intensity == 0.1f);
        REQUIRE(readSettings.bloom.radius == 0.2f);
        REQUIRE(readSettings.vignette.intensity == 0.3f);
        REQUIRE(readSettings.vignette.smoothness == 0.4f);
        REQUIRE(readSettings.vignette.roundness == 0.6f);
        REQUIRE(readSettings.debugView == DebugView::None);
        REQUIRE(!settingsJson.contains("debugView"));

        REQUIRE(problems.empty());
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Described JSON skips invalid fields", "[engine::serialization]")
    {
        const Everything defaults{};

        // Wrong types
        requireSkipped("\"enabled\": true", "\"enabled\": 1", "enabled", [&](Everything& e) { e.enabled = defaults.enabled; });
        requireSkipped("0.95", "\"0.95\"", "intensity", [&](Everything& e) { e.intensity = defaults.intensity; });
        requireSkipped("0.95", "null", "intensity", [&](Everything& e) { e.intensity = defaults.intensity; });
        requireSkipped("0.95", "[0.95]", "intensity", [&](Everything& e) { e.intensity = defaults.intensity; });
        requireSkipped("0.95", "1e300", "intensity", [&](Everything& e) { e.intensity = defaults.intensity; });
        requireSkipped("[0.1, -0.2]", "[0.1]", "size", [&](Everything& e) { e.size = defaults.size; });
        requireSkipped("[0.1, -0.2]", "[0.1, -0.2, 3]", "size", [&](Everything& e) { e.size = defaults.size; });
        requireSkipped("[0.1, -0.2]", "[0.1, true]", "size", [&](Everything& e) { e.size = defaults.size; });
        requireSkipped("[0.1, -0.2]", "0.1", "size", [&](Everything& e) { e.size = defaults.size; });

        // Integers
        requireSkipped("4294967295", "-1", "count", [&](Everything& e) { e.count = defaults.count; });
        requireSkipped("4294967295", "2.5", "count", [&](Everything& e) { e.count = defaults.count; });
        requireSkipped("4294967295", "4294967296", "count", [&](Everything& e) { e.count = defaults.count; });
        requireSkipped("-2147483648", "-2147483649", "offset", [&](Everything& e) { e.offset = defaults.offset; });
        requireSkipped("-2147483648", "99999999999999999999", "offset", [&](Everything& e) { e.offset = defaults.offset; });

        // Enums
        requireSkipped("\"Square\"", "\"square\"", "shape", [&](Everything& e) { e.shape = defaults.shape; });
        requireSkipped("\"Square\"", "1", "shape", [&](Everything& e) { e.shape = defaults.shape; });

        // Text
        const std::string longest(ShortText::MaxLength, 'x');
        requireSkipped("\"title\": \"A", "\"title\": \"" + longest + "A", "title", [&](Everything& e) { e.title = defaults.title; });
        requireSkipped("\"title\": \"A", "\"title\": \"\\u0000A", "title", [&](Everything& e) { e.title = defaults.title; });

        // Nested, where the other field still has to be read
        requireSkipped("\"end\": 4", "\"end\": \"4\"", "inner.end", [&](Everything& e) { e.inner.end = defaults.inner.end; });

        // Missing and unknown. A renamed field is both.
        requireSkipped("\"offset\": -2147483648,", "", "offset", [&](Everything& e) { e.offset = defaults.offset; });
        requireSkipped("\"enabled\": true", "\"enabled\": true, \"other\": 5", "other", [](Everything&) {});
        requireSkipped("\"end\": 4", "\"end\": 4, \"other\": { \"a\": 1 }", "inner.other", [](Everything&) {});

        // Not saved, so also not loaded
        requireSkipped("\"enabled\": true", "\"enabled\": true, \"hidden\": 5", "hidden", [](Everything&) {});
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Described JSON names what is allowed", "[engine::serialization]")
    {
        Everything read{};
        Problems problems{};
        REQUIRE(readDescribedJson(read, createJsonWith("\"Square\"", "\"Triangle\""), problems));
        REQUIRE(problems == Problems{ "'shape' is invalid and was skipped. It must be one of \"Circle\", \"Square\"." });
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Described JSON accepts whole numbers for floats and the reverse", "[engine::serialization]")
    {
        Everything read{};
        Problems problems{};
        REQUIRE(readDescribedJson(read, createJsonWith("0.95", "8"), problems));
        REQUIRE(read.intensity == 8.0f);        // Also outside of the described range, which is only a hint
        REQUIRE(readDescribedJson(read, createJsonWith("4294967295", "5.0"), problems));
        REQUIRE(read.count == 5u);
        REQUIRE(problems.empty());
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Described JSON normalizes quaternions", "[engine::serialization]")
    {
        const auto readRotation = [](std::string_view rotation, Problems& problems)
            {
                Transform transform{};
                REQUIRE(readDescribedJson(transform, "{ \"position\": [0, 0, 0], \"uniformScale\": 1, \"rotation\": " + std::string{ rotation } + " }", problems));
                return static_cast<Transform const&>(transform).getRotation();
            };

        Problems problems{};

        // x, y, z, w
        REQUIRE(sameBits(readRotation("[1, 0, 0, 0]", problems), quat{ 0.0f, 1.0f, 0.0f, 0.0f }));
        REQUIRE(sameBits(readRotation("[0, 0, 0, 1]", problems), quat{ 1.0f, 0.0f, 0.0f, 0.0f }));

        REQUIRE(sameBits(readRotation("[0, 0, 5, 0]", problems), quat{ 0.0f, 0.0f, 0.0f, 1.0f }));
        REQUIRE(sameBits(readRotation("[0, 3, 0, 4]", problems), quat{ 0.8f, 0.0f, 0.6f, 0.0f }));
        REQUIRE(sameBits(readRotation("[0, 0, 1e38, 0]", problems), quat{ 0.0f, 0.0f, 0.0f, 1.0f }));
        REQUIRE(problems.empty());

        REQUIRE(sameBits(readRotation("[0, 0, 0, 0]", problems), quat::identity()));
        REQUIRE(problems.size() == 1u);
        REQUIRE(problems[0].starts_with("'rotation'"));
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Described JSON reports values that can not be written", "[engine::serialization]")
    {
        constexpr float infinity = std::numeric_limits<float>::infinity();
        Everything object = createEverything();
        object.intensity = std::numeric_limits<float>::quiet_NaN();
        object.position = vec3{ 1.0f, -infinity, 2.0f };
        object.inner.end = infinity;
        object.shape = static_cast<Shape>(99u);
        object.title = "caf\xE9";       // Not UTF-8. The file could not be read again if this was written.

        Problems problems{};
        const auto json = writeDescribedJson(object, problems);

        REQUIRE(problems.size() == 5u);
        REQUIRE(problems[0].starts_with("'intensity'"));
        REQUIRE(problems[1].starts_with("'position'"));
        REQUIRE(problems[2].starts_with("'shape'"));
        REQUIRE(problems[3].starts_with("'title'"));
        REQUIRE(problems[4].starts_with("'inner.end'"));
        REQUIRE(!json.contains("null"));
        REQUIRE(!json.contains("intensity"));

        // The rest is still there, and those five are now missing.
        Everything read{};
        problems.clear();
        REQUIRE(readDescribedJson(read, json, problems));
        REQUIRE(problems.size() == 5u);
        REQUIRE(read.inner.start == 3.0f);
        REQUIRE(read.count == object.count);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Described JSON refuses text that is not a JSON object", "[engine::serialization]")
    {
        for (std::string_view json : { "", " ", "{", "{ \"enabled\": true", "{ \"enabled\": true, }", "{ enabled: true }", "[1, 2]", "5", "null", "{ \"enabled\": true } more" })
        {
            Everything read = createEverything();
            Problems problems{};

            INFO(json);
            REQUIRE(!readDescribedJson(read, json, problems));
            REQUIRE(problems.size() == 1u);
            REQUIRE(read == createEverything());
        }

        // Nested far deeper than any description
        Everything read{};
        Problems problems{};
        REQUIRE(!readDescribedJson(read, std::string(100000u, '['), problems));

        // An empty object is valid, but everything is missing.
        problems.clear();
        REQUIRE(readDescribedJson(read, "{}", problems));
        REQUIRE(problems.size() == 12u);
        REQUIRE(read == Everything{});
    } LITL_END_TEST_CASE
}
