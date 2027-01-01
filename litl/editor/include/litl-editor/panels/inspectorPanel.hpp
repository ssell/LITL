#ifndef LITL_EDITOR_INSPECTOR_PANEL_H__
#define LITL_EDITOR_INSPECTOR_PANEL_H__

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "litl-editor/panels/editorPanel.hpp"
#include "litl-editor/rotationAngles.hpp"

namespace litl
{
    class AssetManager;
    class ServiceProvider;
    class World;
    struct ComponentDescriptor;
    struct Field;
    class MaterialOverrides;
    struct MaterialAsset;
    struct StructType;
}

namespace litl::editor
{
    /// <summary>
    /// Shows the components of the selected entity, and lets their values be changed.
    ///
    /// This only uses the descriptions of the components (LITL_DESCRIBE_COMPONENT), and so works for those of the game as well.
    /// Values are changed right away. This is safe as the UI is built before any system runs, see EditorUi.
    /// </summary>
    class InspectorPanel final : public EditorPanel
    {
    public:

        InspectorPanel() noexcept : EditorPanel({ .name = "Inspector", .position = vec2{ 280.0f, 30.0f } }) {}

        void setup(ServiceProvider& services) noexcept override;

    private:

        void drawContent(EditorContext& context) noexcept override;
        void drawEntity(Entity entity, std::string const& label) noexcept;
        void drawName(Entity entity, std::string const& label) noexcept;
        void drawComponent(Entity entity, ComponentDescriptor const& component) noexcept;

        /// <summary>
        /// The values of each material that the model of the entity uses. Changed ones are stored in its MaterialOverrides, which is added and removed as needed.
        /// </summary>
        void drawMaterials(Entity entity) noexcept;

        /// <summary>
        /// Returns true if the overrides were changed.
        /// </summary>
        bool drawMaterial(MaterialAsset const& asset, uint32_t materialIndex, MaterialOverrides& overrides) noexcept;

        /// <summary>
        /// Draws a table row for each field, and returns true if any of them was changed. Must be called between BeginTable and EndTable.
        /// </summary>
        bool drawFields(StructType const& structType, void* object) noexcept;

        /// <summary>
        /// Fields that have fields of their own.
        /// </summary>
        bool drawStruct(Field const& field, void* object) noexcept;
        bool drawRotation(Field const& field, void* object) noexcept;

        /// <summary>
        /// A list of all assets to choose from, for text that is the name of one.
        /// </summary>
        bool drawAsset(Field const& field, void* object) noexcept;

        World* m_pWorld{ nullptr };
        AssetManager* m_pAssetManager{ nullptr };
        Entity m_entity{ Entity::null() };                          // Of the last frame

        std::vector<ComponentDescriptor const*> m_described{};      // Only used by drawEntity
        std::vector<ComponentDescriptor const*> m_others{};         // Only used by drawEntity

        /// <summary>
        /// For each rotation of the entity that was shown since it was selected, by ImGui id.
        /// </summary>
        std::unordered_map<uint32_t, RotationAngles> m_angles{};
    };
}

#endif
