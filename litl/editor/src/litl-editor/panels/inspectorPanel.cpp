#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <cstring>
#include <format>
#include <limits>
#include <string_view>
#include <imgui.h>

#include "litl-editor/panels/inspectorPanel.hpp"
#include "litl-editor/displayColor.hpp"
#include "litl-core/math/types.hpp"
#include "litl-core/reflection.hpp"
#include "litl-core/services/serviceProvider.hpp"
#include "litl-core/shortText.hpp"
#include "litl-ecs/archetype/archetype.hpp"
#include "litl-ecs/component/component.hpp"
#include "litl-ecs/entity/entityCommands.hpp"
#include "litl-ecs/world.hpp"
#include "litl-engine/assets/assetManager.hpp"
#include "litl-engine/ecs/components/modelPart.hpp"
#include "litl-engine/ecs/components/name.hpp"
#include "litl-engine/ecs/components/transform.hpp"

namespace litl::editor
{
    namespace
    {
        void drawText(std::string_view text) noexcept
        {
            ImGui::TextUnformatted(text.data(), text.data() + text.size());
        }

        /// <summary>
        /// "litl::PointLight" is shown as "PointLight".
        /// </summary>
        [[nodiscard]] std::string_view withoutNamespace(std::string_view name) noexcept
        {
            const size_t separator = name.rfind("::");
            return (separator == std::string_view::npos) ? name : name.substr(separator + 2u);
        }

        /// <summary>
        /// Edits one or more numbers of the same type, by dragging them or by typing after Ctrl+click.
        /// </summary>
        template<typename T, size_t N>
        bool drawNumbers(std::array<T, N>& values, FieldHints const& hints) noexcept
        {
            constexpr bool isFloat = std::is_same_v<T, float>;
            constexpr T lowest = std::numeric_limits<T>::lowest();
            constexpr T highest = (std::numeric_limits<T>::max)();

            // Compared as double, as the limits of the integers can not be stored in a float.
            const auto toLimit = [](std::optional<float> limit, T other)
                {
                    return limit.has_value() ? static_cast<T>(std::clamp(static_cast<double>(*limit), static_cast<double>(lowest), static_cast<double>(highest))) : other;
                };

            const T min = toLimit(hints.min, lowest);
            const T max = toLimit(hints.max, highest);

            // Large values change faster, as an intensity can be 1 for a candle but 100,000 for the sun.
            float largest = 0.0f;

            for (const T value : values)
            {
                largest = (std::max)(largest, std::abs(static_cast<float>(value)));
            }

            const float speed = (hints.min.has_value() && hints.max.has_value()) ?
                ((*hints.max - *hints.min) / 300.0f) :
                (std::max)(largest * 0.01f, isFloat ? 0.01f : 0.1f);

            ImGuiDataType type = ImGuiDataType_Float;
            char const* format = "%.3f";

            if constexpr (std::is_same_v<T, int32_t>)
            {
                type = ImGuiDataType_S32;
                format = "%d";
            }
            else if constexpr (std::is_same_v<T, uint32_t>)
            {
                type = ImGuiDataType_U32;
                format = "%u";
            }
            else if ((N == 1u) && (largest > 0.0f) && (largest < 0.01f))
            {
                format = "%.6f";        // Do not show a small value as 0
            }

            std::array<T, N> edited = values;

            // Typed values are limited as well. ImGui otherwise only does so for dragging.
            if (!ImGui::DragScalarN("##Value", type, edited.data(), static_cast<int>(N), speed, &min, &max, format, ImGuiSliderFlags_ClampOnInput))
            {
                return false;
            }

            if constexpr (isFloat)
            {
                // Typing 1e99 results in either infinity or the highest value, neither of which anything can be calculated with.
                if (!std::ranges::all_of(edited, [](float value) { return std::abs(value) < highest; }))
                {
                    return false;
                }
            }

            values = edited;
            return true;
        }

        bool drawColor(color& value) noexcept
        {
            const DisplayColor before = toDisplayColor(value);
            DisplayColor after = before;

            const bool isChanged = ImGui::ColorEdit4("##Value", after.data(), ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR | ImGuiColorEditFlags_NoTooltip);
            ImGui::SetItemTooltip("As stored (linear): %.3f, %.3f, %.3f, %.3f", 
                static_cast<double>(value.r()), static_cast<double>(value.g()), static_cast<double>(value.b()), static_cast<double>(value.a()));

            if (isChanged)
            {
                applyDisplayColor(before, after, value);
            }

            return isChanged;
        }

        bool drawTextBox(ShortText& value, char const* hint) noexcept
        {
            // ImGui does not accept more than what fits, and keeps its own copy of the text while it is being edited.
            std::array<char, ShortText::MaxLength + 1u> buffer{};
            const std::string_view text = value.view();
            std::memcpy(buffer.data(), text.data(), text.size());

            if (!ImGui::InputTextWithHint("##Value", hint, buffer.data(), buffer.size()))
            {
                return false;
            }

            value = ShortText{ buffer.data() };
            return true;
        }

        bool drawEnum(EnumType const& enumType, void* value) noexcept
        {
            const std::string current{ enumType.toName(value) };
            bool isChanged = false;

            if (ImGui::BeginCombo("##Value", current.empty() ? "(unknown)" : current.c_str()))
            {
                for (size_t i = 0u; i < enumType.valueCount; ++i)
                {
                    const std::string name{ enumType.nameAt(i) };
                    const bool isSelected = (name == current);

                    if (ImGui::Selectable(name.c_str(), isSelected) && !isSelected)
                    {
                        isChanged = enumType.fromName(name, value);
                    }

                    if (isSelected)
                    {
                        ImGui::SetItemDefaultFocus();
                    }
                }

                ImGui::EndCombo();
            }

            return isChanged;
        }

        /// <summary>
        /// Draws a value that is neither a struct nor a rotation, and returns true if it was changed.
        /// </summary>
        bool drawValue(Field const& field, void* value) noexcept
        {
            const auto drawVector = [&field]<size_t N>(float* data)
                {
                    std::array<float, N> values{};
                    std::copy_n(data, N, values.begin());

                    if (!drawNumbers(values, field.hints))
                    {
                        return false;
                    }

                    std::copy_n(values.begin(), N, data);
                    return true;
                };

            const auto drawNumber = [&field]<typename T>(T& number)
                {
                    std::array<T, 1> values{ number };
                    const bool isChanged = drawNumbers(values, field.hints);
                    number = values[0];
                    return isChanged;
                };

            switch (field.type.kind)
            {
            case FieldKind::Bool:
                return ImGui::Checkbox("##Value", static_cast<bool*>(value));

            case FieldKind::Int32:
                return drawNumber(*static_cast<int32_t*>(value));

            case FieldKind::UInt32:
                return drawNumber(*static_cast<uint32_t*>(value));

            case FieldKind::Float:
                return drawNumber(*static_cast<float*>(value));

            case FieldKind::Vec2:
                return drawVector.template operator()<2>(static_cast<vec2*>(value)->dataPtr());

            case FieldKind::Vec3:
                return drawVector.template operator()<3>(static_cast<vec3*>(value)->dataPtr());

            case FieldKind::Vec4:
                return drawVector.template operator()<4>(static_cast<vec4*>(value)->dataPtr());

            case FieldKind::Color:
                return drawColor(*static_cast<color*>(value));

            case FieldKind::Text:
                return drawTextBox(*static_cast<ShortText*>(value), "");

            case FieldKind::Enum:
                return drawEnum(*field.type.enumType, value);

            case FieldKind::Quat:           // See drawRotation
            case FieldKind::Struct:         // See drawStruct
                return false;
            }

            return false;
        }

        void drawFieldName(Field const& field, std::string_view unit) noexcept
        {
            const std::string name = unit.empty() ? std::string{ field.name } : std::format("{} ({})", field.name, unit);

            const bool isCutOff = ImGui::CalcTextSize(name.c_str()).x > ImGui::GetContentRegionAvail().x;

            ImGui::AlignTextToFramePadding();
            drawText(name);

            if (isCutOff)
            {
                ImGui::SetItemTooltip("%s", name.c_str());
            }
        }
    }

    void InspectorPanel::setup(ServiceProvider& services) noexcept
    {
        m_pWorld = services.get<World>().get();
        m_pAssetManager = services.get<AssetManager>().get();
    }

    void InspectorPanel::drawContent(EditorContext& context) noexcept
    {
        if (context.selectedEntity != m_entity)
        {
            m_entity = context.selectedEntity;
            m_angles.clear();
        }

        if (context.selectedEntity.isNull())
        {
            ImGui::TextDisabled("Nothing is selected.");
        }
        else
        {
            // Part of the id of each widget, so that text that is being typed can not end up in another entity.
            ImGui::PushID(static_cast<int>(context.selectedEntity.index));
            ImGui::PushID(static_cast<int>(context.selectedEntity.version));

            drawEntity(context.selectedEntity, context.selectedEntityLabel);

            ImGui::PopID();
            ImGui::PopID();
        }
    }

    void InspectorPanel::drawEntity(Entity entity, std::string const& label) noexcept
    {
        const bool isModelPart = m_pWorld->hasComponent<ModelPart>(entity);

        if (isModelPart)
        {
            ImGui::TextWrapped("This is part of a model and can not be changed, as it is created again each time the model is.");
        }

        ImGui::BeginDisabled(isModelPart);

        // The name has a box of its own instead of a section.
        drawName(entity, label);

        m_described.clear();
        m_others.clear();

        const auto& components = m_pWorld->getEntityRecord(entity).archetype->componentTypes();

        for (size_t i = 0u; i < components.size(); ++i)
        {
            ComponentDescriptor const* component = ComponentDescriptor::get(components[i]);

            if ((component != nullptr) && (component != ComponentDescriptor::get<litl::Name>()))
            {
                (component->structType != nullptr ? m_described : m_others).push_back(component);
            }
        }

        // The transform is first, and the others are in the order that they were registered in.
        ComponentDescriptor const* transform = ComponentDescriptor::get<Transform>();
        std::ranges::sort(m_described, [transform](auto const* a, auto const* b)
            {
                return ((a == transform) != (b == transform)) ? (a == transform) : (a->id < b->id);
            });
        std::ranges::sort(m_others, {}, [](auto const* component) { return component->name; });

        for (auto const* component : m_described)
        {
            drawComponent(entity, *component);
        }

        ImGui::EndDisabled();

        if (!m_others.empty() && ImGui::CollapsingHeader("Other Components"))
        {
            ImGui::TextDisabled("These have no description, and so no values to show.");

            for (auto const* component : m_others)
            {
                drawText(component->name);
            }
        }
    }

    void InspectorPanel::drawName(Entity entity, std::string const& label) noexcept
    {
        litl::Name name = m_pWorld->getComponent<litl::Name>(entity).value_or(litl::Name{});

        ImGui::PushID("Name");
        ImGui::SetNextItemWidth(-FLT_MIN);

        if (drawTextBox(name.value, label.c_str()))
        {
            if (m_pWorld->hasComponent<litl::Name>(entity))
            {
                m_pWorld->setComponent(entity, name);
            }
            else
            {
                m_pWorld->getCommandBuffer().addComponent(entity, name);        // Applied later this frame
            }
        }

        ImGui::PopID();
    }

    void InspectorPanel::drawComponent(Entity entity, ComponentDescriptor const& component) noexcept
    {
        const std::string name{ withoutNamespace(component.name) };

        ImGui::PushID(component.name.data(), component.name.data() + component.name.size());

        const bool isOpen = ImGui::CollapsingHeader(name.c_str(), ImGuiTreeNodeFlags_DefaultOpen);

        // Only requested now, as it is not valid for long.
        void* data = isOpen ? m_pWorld->getRawComponent(entity, component.id) : nullptr;

        if ((data != nullptr) && ImGui::BeginTable("Fields", 2, ImGuiTableFlags_Resizable))
        {
            ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 0.45f);
            ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.55f);
            drawFields(*component.structType, data);
            ImGui::EndTable();
        }

        ImGui::PopID();
    }

    bool InspectorPanel::drawFields(StructType const& structType, void* object) noexcept
    {
        bool isAnyChanged = false;

        for (Field const& field : structType.fields)
        {
            ImGui::PushID(field.name.data(), field.name.data() + field.name.size());
            ImGui::BeginDisabled(field.hints.readOnly);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();

            if (field.type.kind == FieldKind::Struct)
            {
                isAnyChanged |= drawStruct(field, object);
            }
            else if (field.type.kind == FieldKind::Quat)
            {
                isAnyChanged |= drawRotation(field, object);
            }
            else if ((field.type.kind == FieldKind::Text) && (field.hints.text != TextContent::Any))
            {
                isAnyChanged |= drawAsset(field, object);
            }
            else
            {
                drawFieldName(field, field.hints.unit);
                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(-FLT_MIN);          // All of the column

                // Only written if it was changed, as a setter can do more than set the value.
                field.edit(object, [&](void* value)
                    {
                        const bool isChanged = drawValue(field, value);
                        isAnyChanged |= isChanged;
                        return isChanged;
                    });
            }

            ImGui::EndDisabled();
            ImGui::PopID();
        }

        return isAnyChanged;
    }

    bool InspectorPanel::drawStruct(Field const& field, void* object) noexcept
    {
        const std::string name{ field.name };
        bool isAnyChanged = false;

        if (ImGui::TreeNodeEx(name.c_str(), ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAllColumns))
        {
            field.edit(object, [&](void* value)
                {
                    isAnyChanged = drawFields(*field.type.structType, value);
                    return isAnyChanged;
                });

            ImGui::TreePop();
        }

        return isAnyChanged;
    }

    bool InspectorPanel::drawAsset(Field const& field, void* object) noexcept
    {
        const AssetType assetType = (field.hints.text == TextContent::ModelAsset) ? AssetType::Model : AssetType::Material;

        drawFieldName(field, {});
        ImGui::TableNextColumn();
        ImGui::SetNextItemWidth(-FLT_MIN);

        bool isChanged = false;

        field.edit(object, [&](void* value)
            {
                ShortText& text = *static_cast<ShortText*>(value);
                const std::string current{ text.view() };
                const bool isMissing = !current.empty() && (m_pAssetManager->getAsset(current).type != assetType);
                const std::string preview = current.empty() ? "(none)" : (isMissing ? std::format("{} (missing)", current) : current);

                const bool isOpen = ImGui::BeginCombo("##Value", preview.c_str(), ImGuiComboFlags_HeightLarge);

                if (!isOpen)
                {
                    ImGui::SetItemTooltip("%s", preview.c_str());           // The column is often too narrow for a whole name
                    return false;
                }

                if (ImGui::Selectable("(none)", current.empty()) && !current.empty())
                {
                    text = ShortText{};
                    isChanged = true;
                }

                for (std::string const& name : m_pAssetManager->getAssetNames(assetType))
                {
                    const bool isSelected = (name == current);

                    // A name that is too long can not be stored, but is still listed so that it is clear why it can not be used.
                    const bool fits = ShortText::fits(name);

                    if (ImGui::Selectable(name.c_str(), isSelected, fits ? ImGuiSelectableFlags_None : ImGuiSelectableFlags_Disabled) && !isSelected)
                    {
                        text = ShortText{ std::string_view{ name } };
                        isChanged = true;
                    }

                    if (!fits)
                    {
                        ImGui::SetItemTooltip("The name is longer than %d characters.", static_cast<int>(ShortText::MaxLength));
                    }

                    if (isSelected)
                    {
                        ImGui::SetItemDefaultFocus();
                    }
                }

                ImGui::EndCombo();
                return isChanged;
            });

        return isChanged;
    }

    bool InspectorPanel::drawRotation(Field const& field, void* object) noexcept
    {
        drawFieldName(field, "deg");
        ImGui::TableNextColumn();
        ImGui::SetNextItemWidth(-FLT_MIN);

        const auto rotation = field.get<quat>(object);

        if (!rotation.has_value())
        {
            return false;
        }

        RotationAngles& remembered = m_angles[ImGui::GetID("##Value")];
        vec3 angles = remembered.get(*rotation);

        const bool isChanged = ImGui::DragFloat3("##Value", angles.dataPtr(), 0.5f, 0.0f, 0.0f, "%.2f");
        ImGui::SetItemTooltip("Pitch (X), yaw (Y), and roll (Z), applied in that order. The same as quat::fromEuler.");

        if (!isChanged || !std::isfinite(angles.x()) || !std::isfinite(angles.y()) || !std::isfinite(angles.z()))
        {
            return false;
        }

        field.set(object, quat::fromEuler(angles));
        remembered.set(angles, *field.get<quat>(object));
        return true;
    }
}
