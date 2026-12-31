#ifndef LITL_EDITOR_ENTITY_TREE_PANEL_H__
#define LITL_EDITOR_ENTITY_TREE_PANEL_H__

#include <cstdint>
#include <string>
#include <unordered_set>
#include <vector>

#include "litl-editor/panels/editorPanel.hpp"
#include "litl-ecs/entity/entity.hpp"

namespace litl
{
    class AssetManager;
    class ObjectPool;
    class SceneView;
    class World;
}

namespace litl::editor
{
    /// <summary>
    /// Lists the entities of the scene below their parents, and lets one of them be selected.
    /// Entities without a Transform are not part of the scene, and so are not listed.
    /// </summary>
    class EntityTreePanel final : public EditorPanel
    {
    public:

        static constexpr char const* Name = "Entities";

        void setup(ServiceProvider& services) noexcept override;
        void draw(EditorContext& context) noexcept override;

    private:

        struct Row
        {
            Entity entity{};
            uint32_t depth{ 0u };
        };

        void addRows(std::vector<Entity> const& entities, uint32_t depth) noexcept;
        void drawRow(Row const& row, EditorContext& context) noexcept;
        [[nodiscard]] std::string getLabel(Entity entity) const noexcept;
        [[nodiscard]] bool isListed(Entity entity) const noexcept;
        [[nodiscard]] bool hasListedChildren(Entity entity) noexcept;

        World* m_pWorld{ nullptr };
        SceneView* m_pSceneView{ nullptr };
        AssetManager* m_pAssetManager{ nullptr };
        ObjectPool* m_pObjectPool{ nullptr };

        std::vector<Entity> m_roots{};
        std::vector<Entity> m_children{};               // Only used by hasListedChildren
        std::vector<Row> m_rows{};
        std::unordered_set<Entity> m_openEntities{};
        bool m_showModelParts{ false };
    };
}

#endif
