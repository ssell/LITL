#include "tests.hpp"
#include "litl-engine/scene/sceneGraph.hpp"
#include "litl-engine/scene/sceneChangeProcessor.hpp"

namespace litl::tests
{
    LITL_TEST_CASE("add and remove", "[engine::scenegraph]")
    {
        SceneGraph sceneGraph;

        Entity entity{ .index = 0, .version = 0 };
        Transform transform{};

        REQUIRE(sceneGraph.count() == 0);
        REQUIRE(sceneGraph.isPresent(entity) == false);
        
        sceneGraph.add(entity, transform);

        REQUIRE(sceneGraph.count() == 1);
        REQUIRE(sceneGraph.isPresent(entity) == true);

        // adding a second time should throw an assert
        LITL_START_ASSERT_CAPTURE
            sceneGraph.add(entity, transform);
        LITL_END_ASSERT_CAPTURE

        sceneGraph.remove(entity);

        REQUIRE(sceneGraph.count() == 0);
        REQUIRE(sceneGraph.isPresent(entity) == false);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("add with parent", "[engine::scenegraph]")
    {
        SceneGraph sceneGraph;

        Entity child{ .index = 0, .version = 0 };
        Entity parent{ .index = 1, .version = 0 };

        Transform childTransform{};
        Transform parentTransform{};

        childTransform.getParent().set(parent, Authority<SceneChangeProcessor>::mint());

        // fail to add child with removed parent
        LITL_START_ASSERT_CAPTURE
            sceneGraph.add(child, childTransform);
        LITL_END_ASSERT_CAPTURE

        childTransform.getParent().set(child, Authority<SceneChangeProcessor>::mint());

        // fail to add child with self parentage
        LITL_START_ASSERT_CAPTURE
            sceneGraph.add(child, childTransform);
        LITL_END_ASSERT_CAPTURE

        childTransform.getParent().set(parent, Authority<SceneChangeProcessor>::mint());

        sceneGraph.add(parent, parentTransform);
        sceneGraph.add(child, childTransform);

        REQUIRE(sceneGraph.count() == 2);
        REQUIRE(sceneGraph.isPresent(child) == true);
        REQUIRE(sceneGraph.isPresent(parent) == true);
        REQUIRE(sceneGraph.getParent(child) == parent);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("get roots", "[engine::scenegraph]")
    {
        SceneGraph sceneGraph;

        constexpr Entity a{ .index = 0, .version = 0 };
        constexpr Entity b{ .index = 2, .version = 0 };
        constexpr Entity c{ .index = 5, .version = 0 };

        const auto getRoots = [&]()
            {
                std::vector<Entity> roots{};
                const uint32_t count = sceneGraph.getRoots(roots);
                REQUIRE(count == static_cast<uint32_t>(roots.size()));
                return roots;
            };

        REQUIRE(getRoots().empty());

        // By index, and not by when they were added
        sceneGraph.add(c, Transform{});
        sceneGraph.add(a, Transform{});
        sceneGraph.add(b, Transform{});
        REQUIRE(getRoots() == std::vector{ a, b, c });

        sceneGraph.setParent(a, b);
        sceneGraph.setParent(c, a);
        REQUIRE(getRoots() == std::vector{ b });

        sceneGraph.setParent(c, Entity::null());
        REQUIRE(getRoots() == std::vector{ b, c });

        // The children of a removed entity no longer have a parent.
        sceneGraph.remove(b);
        REQUIRE(getRoots() == std::vector{ a, c });

        // Adds to what is already there
        std::vector<Entity> roots{ b };
        REQUIRE(sceneGraph.getRoots(roots) == 2u);
        REQUIRE(roots == std::vector{ b, a, c });
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("set parent", "[engine::scenegraph]")
    {
        SceneGraph sceneGraph;

        Entity child{ .index = 0, .version = 0 };
        Entity parent{ .index = 1, .version = 0 };

        sceneGraph.add(child, Transform{});
        sceneGraph.add(parent, Transform{});

        REQUIRE(sceneGraph.count() == 2);
        REQUIRE(sceneGraph.isPresent(child) == true);
        REQUIRE(sceneGraph.isPresent(parent) == true);
        REQUIRE(sceneGraph.getParent(child).isNull());

        LITL_START_ASSERT_CAPTURE
            sceneGraph.setParent(child, child);
        LITL_END_ASSERT_CAPTURE

        sceneGraph.setParent(child, parent);

        REQUIRE(sceneGraph.count() == 2);
        REQUIRE(sceneGraph.isPresent(child) == true);
        REQUIRE(sceneGraph.isPresent(parent) == true);
        REQUIRE(sceneGraph.getParent(child) == parent);

        std::vector<Entity> children = sceneGraph.getChildren(parent);

        REQUIRE(children.size() == 1);
        REQUIRE(children[0] == child);

        sceneGraph.setParent(child, Entity::null());
        children = sceneGraph.getChildren(parent);

        REQUIRE(sceneGraph.count() == 2);
        REQUIRE(sceneGraph.isPresent(child));
        REQUIRE(sceneGraph.isPresent(parent));
        REQUIRE(sceneGraph.getParent(child).isNull());
        REQUIRE(children.size() == 0);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("get children", "[engine::scenegraph]")
    {
        // There are two variants of getChildren. Test them both.

        SceneGraph sceneGraph;

        Entity child0{ .index = 0, .version = 0 };
        Entity child1{ .index = 1, .version = 0 };
        Entity child2{ .index = 2, .version = 0 };
        Entity child3{ .index = 3, .version = 0 };
        Entity child4{ .index = 4, .version = 0 };
        Entity parent{ .index = 5, .version = 0 };

        sceneGraph.add(child0, Transform{});
        sceneGraph.add(child1, Transform{});
        sceneGraph.add(child2, Transform{});
        sceneGraph.add(child3, Transform{});
        sceneGraph.add(child4, Transform{});
        sceneGraph.add(parent, Transform{});

        std::vector<Entity> children;

        children = sceneGraph.getChildren(parent);
        REQUIRE(children.size() == 0ull);

        sceneGraph.getChildren(parent, children);
        REQUIRE(children.size() == 0ull);

        sceneGraph.setParent(child0, parent);
        sceneGraph.setParent(child1, parent);
        sceneGraph.setParent(child2, parent);

        children.clear(); children = sceneGraph.getChildren(parent);
        REQUIRE(children.size() == 3ull);

        children.clear(); sceneGraph.getChildren(parent, children);
        REQUIRE(children.size() == 3ull);

        sceneGraph.setParent(child3, parent);
        sceneGraph.setParent(child4, parent);

        children.clear(); sceneGraph.getChildren(parent, children);
        REQUIRE(children.size() == 5ull);

        children.clear(); children = sceneGraph.getChildren(parent);
        REQUIRE(children.size() == 5ull);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("remove", "[engine::scenegraph]")
    {
        SceneGraph sceneGraph;

        Entity child{ .index = 0, .version = 0 };
        Entity parent{ .index = 1, .version = 0 };

        sceneGraph.add(child, Transform{});
        sceneGraph.add(parent, Transform{});
        sceneGraph.setParent(child, parent);

        REQUIRE(sceneGraph.count() == 2);
        REQUIRE(sceneGraph.isPresent(child) == true);
        REQUIRE(sceneGraph.isPresent(parent) == true);
        REQUIRE(sceneGraph.getParent(child) == parent);

        sceneGraph.remove(child);

        REQUIRE(sceneGraph.count() == 1);
        REQUIRE(sceneGraph.isPresent(parent) == true);
        REQUIRE(sceneGraph.isPresent(child) == false);

        LITL_START_ASSERT_CAPTURE
            REQUIRE(sceneGraph.getParent(child) == Entity::null());
        LITL_END_ASSERT_CAPTURE

        sceneGraph.add(child, Transform{});
        sceneGraph.setParent(child, parent);

        REQUIRE(sceneGraph.count() == 2);
        REQUIRE(sceneGraph.isPresent(child) == true);
        REQUIRE(sceneGraph.isPresent(parent) == true);
        REQUIRE(sceneGraph.getParent(child) == parent);

        sceneGraph.remove(parent);

        // The conditionals below may not be immediately intuitive.
        // Removal from SceneGraph directly DOES NOT CASCADE. The cascade of a destroyed entity
        // is actually handled by the SceneChangeProcessor. This is a deliberate separation of concerns.
        // When you tell the SceneGraph to remove an entity, it removes only the specific entity that
        // it was instructed to. This simplifies the handling of potentially conflicting/clashing commands
        // being processed at the same time.
        
        REQUIRE(sceneGraph.count() == 1);
        REQUIRE(sceneGraph.isPresent(child) == true);
        REQUIRE(sceneGraph.isPresent(parent) == false);

    } LITL_END_TEST_CASE

    LITL_TEST_CASE("rebuild produces valid topological order", "[engine::scenegraph]")
    {
        SceneGraph sceneGraph;

        Entity a{ .index = 0, .version = 0 };  // root
        Entity b{ .index = 1, .version = 0 };  // child of a
        Entity c{ .index = 2, .version = 0 };  // child of b (grandchild of a)

        sceneGraph.add(a, Transform{});
        sceneGraph.add(b, Transform{});
        sceneGraph.add(c, Transform{});

        sceneGraph.setParent(b, a);
        sceneGraph.setParent(c, b);

        sceneGraph.update();

        // Tree should have all 3 nodes
        REQUIRE(sceneGraph.count() == 3);

        // Verify parent-before-child invariant through getParent
        // After update, depths and sorted order should be consistent
        REQUIRE(sceneGraph.getParent(a).isNull());
        REQUIRE(sceneGraph.getParent(b) == a);
        REQUIRE(sceneGraph.getParent(c) == b);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("rebuild after reparenting", "[engine::scenegraph]")
    {
        SceneGraph sceneGraph;

        Entity root1{ .index = 0, .version = 0 };
        Entity root2{ .index = 1, .version = 0 };
        Entity child{ .index = 2, .version = 0 };

        sceneGraph.add(root1, Transform{});
        sceneGraph.add(root2, Transform{});
        sceneGraph.add(child, Transform{});

        sceneGraph.setParent(child, root1);
        sceneGraph.update();

        REQUIRE(sceneGraph.getParent(child) == root1);
        REQUIRE(sceneGraph.getChildren(root1).size() == 1);

        // Reparent to root2
        sceneGraph.setParent(child, root2);
        sceneGraph.update();

        REQUIRE(sceneGraph.count() == 3);
        REQUIRE(sceneGraph.getParent(child) == root2);
        REQUIRE(sceneGraph.getChildren(root1).size() == 0);
        REQUIRE(sceneGraph.getChildren(root2).size() == 1);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("multiple independent roots", "[engine::scenegraph]")
    {
        SceneGraph sceneGraph;

        Entity r1{ .index = 0, .version = 0 };
        Entity r2{ .index = 1, .version = 0 };
        Entity r3{ .index = 2, .version = 0 };

        sceneGraph.add(r1, Transform{});
        sceneGraph.add(r2, Transform{});
        sceneGraph.add(r3, Transform{});

        sceneGraph.update();

        REQUIRE(sceneGraph.count() == 3);
        REQUIRE(sceneGraph.getParent(r1).isNull());
        REQUIRE(sceneGraph.getParent(r2).isNull());
        REQUIRE(sceneGraph.getParent(r3).isNull());
        REQUIRE(sceneGraph.getChildren(r1).size() == 0);
        REQUIRE(sceneGraph.getChildren(r2).size() == 0);
        REQUIRE(sceneGraph.getChildren(r3).size() == 0);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("wide hierarchy", "[engine::scenegraph]")
    {
        SceneGraph sceneGraph;

        Entity parent{ .index = 0, .version = 0 };
        sceneGraph.add(parent, Transform{});

        constexpr uint32_t childCount = 50;
        std::vector<Entity> children;

        for (uint32_t i = 1; i <= childCount; ++i)
        {
            Entity child{ .index = i, .version = 0 };
            children.push_back(child);
            sceneGraph.add(child, Transform{});
            sceneGraph.setParent(child, parent);
        }

        sceneGraph.update();

        REQUIRE(sceneGraph.count() == childCount + 1);
        REQUIRE(sceneGraph.getChildren(parent).size() == childCount);

        for (auto const& child : children)
        {
            REQUIRE(sceneGraph.getParent(child) == parent);
        }
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("deep hierarchy", "[engine::scenegraph]")
    {
        SceneGraph sceneGraph;

        constexpr uint32_t depth = 20;
        std::vector<Entity> chain;

        for (uint32_t i = 0; i < depth; ++i)
        {
            Entity entity{ .index = i, .version = 0 };
            chain.push_back(entity);
            sceneGraph.add(entity, Transform{});

            if (i > 0)
            {
                sceneGraph.setParent(entity, chain[i - 1]);
            }
        }

        sceneGraph.update();

        REQUIRE(sceneGraph.count() == depth);
        REQUIRE(sceneGraph.getParent(chain[0]).isNull());

        for (uint32_t i = 1; i < depth; ++i)
        {
            REQUIRE(sceneGraph.getParent(chain[i]) == chain[i - 1]);
            REQUIRE(sceneGraph.getChildren(chain[i - 1]).size() == 1);
            REQUIRE(sceneGraph.getChildren(chain[i - 1])[0] == chain[i]);
        }

        REQUIRE(sceneGraph.getChildren(chain[depth - 1]).size() == 0);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("entity version mismatch is not present", "[engine::scenegraph]")
    {
        SceneGraph sceneGraph;

        Entity v0{ .index = 0, .version = 0 };
        Entity v1{ .index = 0, .version = 1 };

        sceneGraph.add(v0, Transform{});

        REQUIRE(sceneGraph.isPresent(v0) == true);
        REQUIRE(sceneGraph.isPresent(v1) == false);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("entity slot reuse after remove", "[engine::scenegraph]")
    {
        SceneGraph sceneGraph;

        Entity v0{ .index = 0, .version = 0 };
        sceneGraph.add(v0, Transform{});
        sceneGraph.remove(v0);

        REQUIRE(sceneGraph.isPresent(v0) == false);

        // Same index, new generation
        Entity v1{ .index = 0, .version = 1 };
        sceneGraph.add(v1, Transform{});

        REQUIRE(sceneGraph.count() == 1);
        REQUIRE(sceneGraph.isPresent(v1) == true);
        REQUIRE(sceneGraph.isPresent(v0) == false);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("update with no changes is no-op", "[engine::scenegraph]")
    {
        SceneGraph sceneGraph;

        Entity entity{ .index = 0, .version = 0 };
        sceneGraph.add(entity, Transform{});
        sceneGraph.update();

        REQUIRE(sceneGraph.count() == 1);

        // Second update with no changes
        sceneGraph.update();

        REQUIRE(sceneGraph.count() == 1);
        REQUIRE(sceneGraph.isPresent(entity) == true);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("getChildren returns empty for leaf node", "[engine::scenegraph]")
    {
        SceneGraph sceneGraph;

        Entity leaf{ .index = 0, .version = 0 };
        sceneGraph.add(leaf, Transform{});

        std::vector<Entity> children = sceneGraph.getChildren(leaf);
        REQUIRE(children.empty());
    } LITL_END_TEST_CASE
}