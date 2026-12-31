#ifndef LITL_EDITOR_ENTITY_TREE_PANEL_H__
#define LITL_EDITOR_ENTITY_TREE_PANEL_H__

#include <cstdint>
#include <string>
#include <unordered_set>
#include <vector>

#include "litl-ecs/entity/entity.hpp"

namespace litl
{
    class AssetManager;
    class ObjectPool;
    class SceneView;
    class ServiceProvider;
    class World;
}

namespace litl::editor
{
    /// <summary>
    /// Lists the entities of the scene below their parents, and lets one of them be selected.
    /// Entities without a Transform are not part of the scene, and so are not listed.
    /// </summary>
    class EntityTreePanel final
    {
    public:

        static constexpr char const* Name = "Entities";

        void setup(ServiceProvider& services, ObjectPool& objectPool) noexcept;

        /// <param name="selected">The selected entity, or Entity::null(). Changed if another one is clicked on.</param>
        void draw(bool& isOpen, Entity& selected) noexcept;

        /// <summary>
        /// The name of the entity. If it has none, then what it is and its index.
        /// </summary>
        [[nodiscard]] std::string getLabel(Entity entity) const noexcept;

    private:

        struct Row
        {
            Entity entity{};
            uint32_t depth{ 0u };
        };

        /// <summary>
        /// Adds a row for each of the entities, each followed by those of its children if it is open.
        /// </summary>
        void addRows(std::vector<Entity> const& entities, uint32_t depth) noexcept;
        void drawRow(Row const& row, Entity& selected) noexcept;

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
