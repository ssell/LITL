#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "tests.hpp"
#include "litl-core/job/jobScheduler.hpp"
#include "litl-core/services/serviceCollection.hpp"
#include "litl-core/services/serviceProvider.hpp"
#include "litl-ecs/component/component.hpp"
#include "litl-ecs/frameCallbacks.hpp"
#include "litl-ecs/world.hpp"
#include "litl-engine/cameras/cameraSettings.hpp"
#include "litl-engine/ecs/components/name.hpp"
#include "litl-engine/ecs/components/transform.hpp"
#include "litl-engine/lights/directional/directionalLight.hpp"
#include "litl-engine/lights/point/pointLight.hpp"
#include "litl-engine/render/postProcessSettings.hpp"

namespace litl::tests
{
    namespace
    {
        /// <summary>
        /// Lists the names of all fields that are not a struct, including those of nested structs. For example "bloom.radius".
        /// </summary>
        void collectNames(StructType const& type, std::string const& prefix, std::vector<std::string>& names)
        {
            for (auto const& field : type.fields)
            {
                const auto name = prefix + std::string{ field.name };

                if (field.type.kind == FieldKind::Struct)
                {
                    collectNames(*field.type.structType, name + ".", names);
                }
                else
                {
                    names.push_back(name);
                }
            }
        }

        [[nodiscard]] std::vector<std::string> collectNames(StructType const& type)
        {
            std::vector<std::string> names{};
            collectNames(type, "", names);
            return names;
        }

        /// <summary>
        /// Changes the value of every field, and returns how many there were. Only uses the description.
        /// </summary>
        uint32_t changeAll(StructType const& type, void* object)
        {
            uint32_t count = 0u;

            for (auto const& field : type.fields)
            {
                INFO(field.name);

                switch (field.type.kind)
                {
                case FieldKind::Bool:
                    REQUIRE(field.set(object, !*field.get<bool>(object)));
                    break;
                case FieldKind::Float:
                    REQUIRE(field.set(object, *field.get<float>(object) + 0.25f));
                    break;
                case FieldKind::UInt32:
                    REQUIRE(field.set(object, *field.get<uint32_t>(object) + 1u));
                    break;
                case FieldKind::Vec2:
                    REQUIRE(field.set(object, *field.get<vec2>(object) + vec2{ 0.25f, 0.5f }));
                    break;
                case FieldKind::Vec3:
                    REQUIRE(field.set(object, *field.get<vec3>(object) + vec3{ 1.0f, 2.0f, 3.0f }));
                    break;
                case FieldKind::Quat:
                    REQUIRE(field.set(object, quat::fromEuler(0.0f, 90.0f, 0.0f)));
                    break;
                case FieldKind::Color:
                    REQUIRE(field.set(object, color{ 0.1f, 0.2f, 0.3f, 0.4f }));
                    break;
                case FieldKind::Enum:
                    field.edit(object, [&](void* value) { return field.type.enumType->fromName(field.type.enumType->nameAt(field.type.enumType->valueCount - 1u), value); });
                    break;
                case FieldKind::Struct:
                    field.edit(object, [&](void* value) { count += changeAll(*field.type.structType, value); return true; });
                    continue;
                default:
                    FAIL("Kind is not covered by this test.");
                }

                ++count;
            }

            return count;
        }

        /// <summary>
        /// Calls the function with the object that the fields of a (nested) type belong to.
        /// </summary>
        using ObjectFunc = std::function<void(void* object)>;
        using WithObjectFunc = std::function<void(PostProcessSettings& settings, ObjectFunc const& func)>;

        /// <summary>
        /// Sets each float to a value outside of its described range, one at a time, and checks that sanitize puts it at the limit.
        /// </summary>
        uint32_t requireRangesMatchSanitize(StructType const& type, WithObjectFunc const& withObject)
        {
            uint32_t count = 0u;

            for (auto const& field : type.fields)
            {
                INFO(field.name);

                if (field.type.kind == FieldKind::Float)
                {
                    REQUIRE(field.hints.min.has_value());
                    REQUIRE(field.hints.max.has_value());

                    for (const auto& [outside, limit] : { std::pair{ *field.hints.min - 1.0f, *field.hints.min }, std::pair{ *field.hints.max + 1.0f, *field.hints.max } })
                    {
                        PostProcessSettings settings{};
                        withObject(settings, [&](void* object) { REQUIRE(field.set(object, outside)); });
                        settings.sanitize();
                        withObject(settings, [&](void* object) { REQUIRE(field.get<float>(object) == limit); });
                    }

                    // The limits themselves are allowed.
                    for (const float limit : { *field.hints.min, *field.hints.max })
                    {
                        PostProcessSettings settings{};
                        withObject(settings, [&](void* object) { REQUIRE(field.set(object, limit)); });
                        settings.sanitize();
                        withObject(settings, [&](void* object) { REQUIRE(field.get<float>(object) == limit); });
                    }

                    ++count;
                }
                else if (field.type.kind == FieldKind::Struct)
                {
                    count += requireRangesMatchSanitize(*field.type.structType, [&](PostProcessSettings& settings, ObjectFunc const& func)
                        {
                            withObject(settings, [&](void* object) { field.edit(object, [&](void* value) { func(value); return true; }); });
                        });
                }
            }

            return count;
        }
    }

    // These names are used in scene files. If this test fails because of a rename, then existing files can no longer be read.
    LITL_TEST_CASE("Names of the described engine types", "[engine::descriptions]")
    {
        using Names = std::vector<std::string>;

        REQUIRE(collectNames(StructTypeOf<Name>) == Names{ "value" });
        REQUIRE(collectNames(StructTypeOf<Transform>) == Names{ "position", "rotation", "uniformScale" });
        REQUIRE(collectNames(StructTypeOf<PointLight>) == Names{ "color", "intensity", "range", "castsShadows" });
        REQUIRE(collectNames(StructTypeOf<DirectionalLight>) == Names{
            "color", "intensity", "castsShadows", "overridesDepthBias",
            "shadowBias.depthBiasConstantFactor", "shadowBias.depthBiasSlopeFactor", "shadowBias.depthBiasClamp", "shadowBias.normalOffsetTexels" });
        REQUIRE(collectNames(StructTypeOf<PostProcessSettings>) == Names{
            "toneMapper", "ev100", "ssao.radius", "ssao.intensity", "bloom.intensity", "bloom.radius",
            "vignette.intensity", "vignette.smoothness", "vignette.roundness", "debugView" });

        REQUIRE(collectNames(StructTypeOf<CameraSettings>) == Names{
            "enabled", "isMainCamera", "projection", "fieldOfView",
            "orthographic.left", "orthographic.right", "orthographic.bottom", "orthographic.top",
            "nearPlane", "farPlane", "viewport.offset", "viewport.extents", "clearColor", "priority",
            "deferred", "ssao", "bloom", "taa", "shadows.enabled", "shadows.cascadeCount", "overridesPostProcess",
            "postProcess.toneMapper", "postProcess.ev100", "postProcess.ssao.radius", "postProcess.ssao.intensity",
            "postProcess.bloom.intensity", "postProcess.bloom.radius", "postProcess.vignette.intensity",
            "postProcess.vignette.smoothness", "postProcess.vignette.roundness", "postProcess.debugView" });

        REQUIRE(enumToName(CameraProjection::Perspective) == "Perspective");
        REQUIRE(enumToName(CameraProjection::Orthographic) == "Orthographic");
        REQUIRE(enumToName(ToneMapper::None) == "None");
        REQUIRE(enumToName(ToneMapper::ACES) == "ACES");
        REQUIRE(enumToName(ToneMapper::KhronosNeutralPBR) == "KhronosNeutralPBR");
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Described engine components", "[engine::descriptions]")
    {
        REQUIRE(ComponentDescriptor::get<Name>()->structType == &StructTypeOf<Name>);
        REQUIRE(ComponentDescriptor::get<Transform>()->structType == &StructTypeOf<Transform>);
        REQUIRE(ComponentDescriptor::get<PointLight>()->structType == &StructTypeOf<PointLight>);
        REQUIRE(ComponentDescriptor::get<DirectionalLight>()->structType == &StructTypeOf<DirectionalLight>);
        REQUIRE(ComponentDescriptor::get<CameraSettings>()->structType == &StructTypeOf<CameraSettings>);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Write Transform through its description", "[engine::descriptions]")
    {
        // The version of the World is 0 until a frame has run, which is also that of a new Transform.
        ServiceCollection collection{};
        collection.addSingleton<JobScheduler>();
        auto serviceProvider = collection.build();
        World world{};
        world.setup((*serviceProvider), std::make_shared<FrameCallbacks>());
        world.finalize();
        world.run(0.1f, 0.1f);

        Transform transform{};
        REQUIRE(transform.getVersion() != World::getVersion());

        // Each one has to update the version, or the entity does not move.
        for (auto const& field : StructTypeOf<Transform>.fields)
        {
            INFO(field.name);
            Transform single{};
            field.edit(&single, [](void*) { return true; });
            REQUIRE(single.getVersion() == World::getVersion());
        }

        REQUIRE(changeAll(StructTypeOf<Transform>, &transform) == 3u);
        REQUIRE(transform.getPosition() == vec3{ 1.0f, 2.0f, 3.0f });
        REQUIRE(static_cast<Transform const&>(transform).getRotation() == quat::fromEuler(0.0f, 90.0f, 0.0f));
        REQUIRE(transform.getUniformScale() == 1.25f);
        REQUIRE(transform.getVersion() == World::getVersion());
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Write lights through their description", "[engine::descriptions]")
    {
        PointLight point{};
        REQUIRE(changeAll(StructTypeOf<PointLight>, &point) == 4u);
        REQUIRE(point.color == color{ 0.1f, 0.2f, 0.3f, 0.4f });
        REQUIRE(point.intensity == 100.25f);
        REQUIRE(point.range == 10.25f);
        REQUIRE(point.castsShadows);

        DirectionalLight directional{};
        REQUIRE(changeAll(StructTypeOf<DirectionalLight>, &directional) == 8u);
        REQUIRE(directional.color == color{ 0.1f, 0.2f, 0.3f, 0.4f });
        REQUIRE(directional.intensity == 100000.25f);
        REQUIRE(directional.castsShadows);
        REQUIRE(directional.overridesDepthBias);
        REQUIRE(directional.shadowBias.depthBiasConstantFactor == -0.75f);
        REQUIRE(directional.shadowBias.depthBiasSlopeFactor == -1.25f);
        REQUIRE(directional.shadowBias.depthBiasClamp == 0.25f);
        REQUIRE(directional.shadowBias.normalOffsetTexels == 1.25f);

        REQUIRE(StructTypeOf<PointLight>.findField("intensity")->hints.unit == "cd");
        REQUIRE(StructTypeOf<DirectionalLight>.findField("intensity")->hints.unit == "lux");
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Write CameraSettings through its description", "[engine::descriptions]")
    {
        CameraSettings settings{};
        REQUIRE(changeAll(StructTypeOf<CameraSettings>, &settings) == 31u);
        REQUIRE_FALSE(settings.enabled);
        REQUIRE(settings.isMainCamera);
        REQUIRE(settings.projection == CameraProjection::Orthographic);
        REQUIRE(settings.fieldOfView == 60.25f);
        REQUIRE(settings.orthographic.top == 10.25f);
        REQUIRE(settings.viewport.offset == vec2{ 0.25f, 0.5f });
        REQUIRE(settings.priority == 501u);
        REQUIRE(settings.taa);
        REQUIRE(settings.shadows.cascadeCount == 2u);
        REQUIRE(settings.postProcess.toneMapper == ToneMapper::KhronosNeutralPBR);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Write PostProcessSettings through its description", "[engine::descriptions]")
    {
        constexpr PostProcessSettings defaults{};
        PostProcessSettings settings{};

        REQUIRE(changeAll(StructTypeOf<PostProcessSettings>, &settings) == 10u);
        REQUIRE(settings.toneMapper == ToneMapper::KhronosNeutralPBR);
        REQUIRE(settings.debugView == DebugView::LightCount);
        REQUIRE(settings.ev100 == defaults.ev100 + 0.25f);
        REQUIRE(settings.ssao.radius == defaults.ssao.radius + 0.25f);
        REQUIRE(settings.ssao.intensity == defaults.ssao.intensity + 0.25f);
        REQUIRE(settings.bloom.intensity == defaults.bloom.intensity + 0.25f);
        REQUIRE(settings.bloom.radius == defaults.bloom.radius + 0.25f);
        REQUIRE(settings.vignette.intensity == defaults.vignette.intensity + 0.25f);
        REQUIRE(settings.vignette.smoothness == defaults.vignette.smoothness + 0.25f);
        REQUIRE(settings.vignette.roundness == defaults.vignette.roundness + 0.25f);

        // Only the debug view is left out of files.
        for (auto const& field : StructTypeOf<PostProcessSettings>.fields)
        {
            INFO(field.name);
            REQUIRE(field.hints.notSaved == (field.name == "debugView"));
        }
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Described ranges match PostProcessSettings::sanitize", "[engine::descriptions]")
    {
        const auto count = requireRangesMatchSanitize(StructTypeOf<PostProcessSettings>, [](PostProcessSettings& settings, ObjectFunc const& func) { func(&settings); });
        REQUIRE(count == 8u);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Debug view names", "[engine::descriptions]")
    {
        REQUIRE(getDebugViewName(DebugView::None) == "None");
        REQUIRE(getDebugViewName(DebugView::LightCount) == "LightCount");
        REQUIRE(getDebugViewName(DebugView::Count) == "Unknown");
    } LITL_END_TEST_CASE
}
