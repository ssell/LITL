#include <vector>

#include "tests.hpp"
#include <catch2/generators/catch_generators.hpp>

#include "litl-core/services/serviceCollection.hpp"
#include "litl-core/services/serviceProvider.hpp"
#include "litl-ecs/tests-common.hpp"
#include "litl-ecs/frameCallbacks.hpp"
#include "litl-ecs/world.hpp"
#include "litl-ecs/archetype/archetype.hpp"
#include "litl-ecs/archetype/archetypeRegistry.hpp"
#include "litl-ecs/system/systemCollection.hpp"


namespace litl::tests
{
    LITL_TEST_CASE("Empty Entity Creation and Destructon", "[ecs::world]")
    {
        World world;
        Entity entity = world.createImmediate();

        REQUIRE(world.isAlive(entity) == true);

        world.destroyImmediate(entity);

        REQUIRE(world.isAlive(entity) == false);
    } LITL_END_TEST_CASE
        
    LITL_TEST_CASE("Add Many Entities", "[ecs::world]")
    {
        constexpr auto entityCount = 2048; // fill up multiple chunks worth

        World world;
        Archetype* fooBarArchetype = ArchetypeRegistry::get<Foo, Bar>();

        std::vector<Entity> entities;
        entities.reserve(entityCount);

        const auto initialFooBarCount = fooBarArchetype->entityCount();
        const auto initialEmptyCount = ArchetypeRegistry::Empty()->entityCount();

        for (auto i = 0; i < entityCount; ++i)
        {
            entities.push_back(world.createImmediate());
            world.addComponentsImmediate<Foo, Bar>(entities[i]);
        }

        REQUIRE(fooBarArchetype->entityCount() == (initialFooBarCount + entityCount));
        REQUIRE(ArchetypeRegistry::Empty()->entityCount() == initialEmptyCount);

        for (auto i = 0; i < entityCount; ++i)
        {
            world.destroyImmediate(entities[i]);
        }

        REQUIRE(fooBarArchetype->entityCount() == initialFooBarCount);
        REQUIRE(ArchetypeRegistry::Empty()->entityCount() == initialEmptyCount);      // dead entities are not kept in any archetype
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Add Many Valid Entities", "[ecs::world]")
    {
        // This stems from a bug where the archetype was not correctly inserting entities into the correct chunk
        // when it had more than one chunk. The entity indices and versions were coming back over corrupted.

        constexpr auto entityCount = 2048; // fill up multiple chunks worth

        World world;
        Archetype* fooBarArchetype = ArchetypeRegistry::get<Foo, Bar>();
        const auto initialCount = fooBarArchetype->entityCount();

        std::vector<Entity> entities;
        entities.reserve(entityCount);

        for (auto i = 0; i < entityCount; ++i)
        {
            entities.push_back(world.createImmediate());
            world.addComponentsImmediate<Foo, Bar>(entities[i]);
        }

        REQUIRE(fooBarArchetype->chunkCount() > 1u);

        // Every entity should be in the slot matching the order it was added in. Note this does not expect the entity indices
        // themselves to be sequential, as the registry reuses the indices of entities destroyed by previously run tests.

        auto const& layout = fooBarArchetype->chunkLayout();

        for (auto i = 0u; i < entityCount; ++i)
        {
            const auto archetypeIndex = initialCount + i;
            const auto chunkEntities = fooBarArchetype->getChunk(archetypeIndex / layout.entityCapacity).getEntities(layout);

            REQUIRE((archetypeIndex % layout.entityCapacity) < chunkEntities.size());
            REQUIRE(chunkEntities[archetypeIndex % layout.entityCapacity] == entities[i]);
            REQUIRE(world.getEntityRecord(entities[i]).archetypeIndex == archetypeIndex);
        }

        for (auto i = 0; i < entityCount; ++i)
        {
            world.destroyImmediate(entities[i]);
        }
    } LITL_END_TEST_CASE

    namespace ChunkBoundaryTest
    {
        // Only used here, so that its archetype starts out without any chunks.
        struct BoundaryComponent
        {
            uint32_t value{ 0u };
        };
    }

    LITL_TEST_CASE("Archetype Chunk Boundary", "[ecs::world]")
    {
        World world;
        Archetype* archetype = ArchetypeRegistry::get<ChunkBoundaryTest::BoundaryComponent>();
        const auto capacity = archetype->chunkLayout().entityCapacity;

        REQUIRE(archetype->chunkCount() == 0u);

        std::vector<Entity> entities;

        for (auto i = 0u; i < capacity; ++i)
        {
            entities.push_back(world.createImmediate());
            world.addComponentImmediate<ChunkBoundaryTest::BoundaryComponent>(entities.back());
        }

        // Exactly full. There is no second chunk yet, so it must not be reported to the systems.
        REQUIRE(archetype->chunkCount() == 1u);
        REQUIRE(archetype->allocatedChunkCount() == 1u);
        REQUIRE(archetype->getChunk(0u).size() == capacity);

        // Repeatedly crossing the boundary should keep using the same second chunk.
        auto extra = world.createImmediate();

        for (auto i = 0u; i < 10u; ++i)
        {
            world.addComponentImmediate<ChunkBoundaryTest::BoundaryComponent>(extra);

            REQUIRE(archetype->chunkCount() == 2u);
            REQUIRE(archetype->allocatedChunkCount() == 2u);
            REQUIRE(archetype->getChunk(1u).size() == 1u);

            world.removeComponentImmediate<ChunkBoundaryTest::BoundaryComponent>(extra);

            REQUIRE(archetype->chunkCount() == 1u);
        }

        world.destroyImmediate(extra);

        for (auto entity : entities)
        {
            world.destroyImmediate(entity);
        }

        REQUIRE(archetype->chunkCount() == 0u);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Reused Entity Index Keeps Its Components", "[ecs::world]")
    {
        // A destroyed entity used to stay behind in the Empty archetype. When its old slot was later swapped, the record of
        // the entity that had since reused the index was overwritten and it ended up with the components of another entity.

        // The order in which the entities gain their component decides what went wrong: with the first order the reused entity
        // ended up with the components of another entity, with the second its chunk had the version of the dead entity.
        const bool reusedFirst = GENERATE(true, false);

        World world;

        auto other = world.createImmediate();
        world.addComponentImmediate(other, Foo{ 999u });

        auto idle0 = world.createImmediate();       // these have no components while the index is being reused
        auto idle1 = world.createImmediate();

        auto dead = world.createImmediate();
        world.destroyImmediate(dead);

        auto reused = world.createImmediate();
        REQUIRE(reused.index == dead.index);

        if (reusedFirst)
        {
            world.addComponentImmediate(reused, Foo{ 111u });
        }

        world.addComponentImmediate(idle0, Foo{ 1u });
        world.addComponentImmediate(idle1, Foo{ 2u });

        if (!reusedFirst)
        {
            world.addComponentImmediate(reused, Foo{ 111u });
        }

        // The chunk is what systems see, so it has to agree with the record.
        Archetype* fooArchetype = ArchetypeRegistry::get<Foo>();
        auto const& layout = fooArchetype->chunkLayout();

        for (auto entity : { other, idle0, idle1, reused })
        {
            const auto record = world.getEntityRecord(entity);
            REQUIRE(fooArchetype->getChunk(record).getEntities(layout)[record.archetypeIndex % layout.entityCapacity] == entity);
        }

        REQUIRE(world.getComponent<Foo>(other)->a == 999u);
        REQUIRE(world.getComponent<Foo>(idle0)->a == 1u);
        REQUIRE(world.getComponent<Foo>(idle1)->a == 2u);
        REQUIRE(world.getComponent<Foo>(reused)->a == 111u);

        world.destroyImmediate(reused);

        REQUIRE(world.getComponent<Foo>(other)->a == 999u);
        REQUIRE(world.getComponent<Foo>(idle0)->a == 1u);
        REQUIRE(world.getComponent<Foo>(idle1)->a == 2u);

        world.destroyImmediate(other);
        world.destroyImmediate(idle0);
        world.destroyImmediate(idle1);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Entity Add/Remove Component", "[ecs::world]")
    {
        World world;
        Archetype* fooArchetype = ArchetypeRegistry::get<Foo>();
        Archetype* fooBarArchetype = ArchetypeRegistry::get<Foo, Bar>();
        Entity entity = world.createImmediate();

        const auto initialFooCount = fooArchetype->entityCount();
        const auto initialFooBarCount = fooBarArchetype->entityCount();

        // entity = [Foo]
        world.addComponentImmediate<Foo>(entity);

        REQUIRE(fooArchetype->entityCount() == (initialFooCount + 1));
        REQUIRE(fooBarArchetype->entityCount() == initialFooBarCount);
        REQUIRE(world.componentCount(entity) == 1);

        // entity = [Foo,Bar]
        world.addComponentImmediate<Bar>(entity);

        REQUIRE(fooArchetype->entityCount() == initialFooCount);
        REQUIRE(fooBarArchetype->entityCount() == (initialFooBarCount + 1));
        REQUIRE(world.componentCount(entity) == 2);

        // entity = [Foo,Bar]
        world.addComponentImmediate<Foo>(entity);

        REQUIRE(fooArchetype->entityCount() == initialFooCount);
        REQUIRE(fooBarArchetype->entityCount() == (initialFooBarCount + 1));
        REQUIRE(world.componentCount(entity) == 2);

        // entity = [Foo]
        world.removeComponentImmediate<Bar>(entity);

        REQUIRE(fooArchetype->entityCount() == (initialFooCount + 1));
        REQUIRE(fooBarArchetype->entityCount() == initialFooBarCount);
        REQUIRE(world.componentCount(entity) == 1);

        // entity = []
        world.removeComponentImmediate<Foo>(entity);

        REQUIRE(fooArchetype->entityCount() == initialFooCount);
        REQUIRE(fooBarArchetype->entityCount() == initialFooBarCount);
        REQUIRE(world.componentCount(entity) == 0);

        // entity = dead (but still in [])
        world.destroyImmediate(entity);

        REQUIRE(fooArchetype->entityCount() == initialFooCount);
        REQUIRE(fooBarArchetype->entityCount() == initialFooBarCount);
        REQUIRE(world.isAlive(entity) == false);
    } LITL_END_TEST_CASE
        
    LITL_TEST_CASE("Entity Add / Remove Components", "[ecs::world]")
    {
        Archetype* fooBarArchetype = ArchetypeRegistry::get<Foo, Bar>();

        World world;
        Entity entity = world.createImmediate();

        const auto initialFooBarCount = fooBarArchetype->entityCount();

        world.addComponentsImmediate<Foo, Bar>(entity);

        REQUIRE(fooBarArchetype->entityCount() == (initialFooBarCount + 1));
        REQUIRE(world.componentCount(entity) == 2);

        world.addComponentsImmediate<Bar, Bar, Foo, Foo>(entity);

        REQUIRE(fooBarArchetype->entityCount() == (initialFooBarCount + 1));
        REQUIRE(world.componentCount(entity) == 2);

        world.removeComponentsImmediate<Foo, Bar>(entity);

        REQUIRE(fooBarArchetype->entityCount() == initialFooBarCount);
        REQUIRE(world.componentCount(entity) == 0);

        world.destroyImmediate(entity);

        REQUIRE(fooBarArchetype->entityCount() == initialFooBarCount);
        REQUIRE(world.isAlive(entity) == false);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Entity Add Components With Value", "[ecs::world]")
    {
        World world;
        Entity entity0 = world.createImmediate();
        Entity entity1 = world.createImmediate();
        Entity entity2 = world.createImmediate();

        Foo localFoo{ 2000 };

        world.addComponentImmediate(entity0, Foo{ 1337 });
        world.addComponentsImmediate(entity1, Foo{ 1338 }, Bar{ 10.0f, 100 });
        world.addComponentDataImmediate(entity2, ComponentData{ ComponentDescriptor::get<Foo>()->id, &localFoo });

        auto entity0Foo = world.getComponent<Foo>(entity0);
        auto entity1Foo = world.getComponent<Foo>(entity1);
        auto entity1Bar = world.getComponent<Bar>(entity1);
        auto entity2Foo = world.getComponent<Foo>(entity2);

        REQUIRE(entity0Foo != std::nullopt);
        REQUIRE(entity1Foo != std::nullopt);
        REQUIRE(entity1Foo != std::nullopt);
        REQUIRE(entity2Foo != std::nullopt);

        REQUIRE(entity0Foo->a == 1337);
        REQUIRE(entity1Foo->a == 1338);
        REQUIRE(entity1Bar->b == 100);
        REQUIRE(fequals(entity1Bar->a, 10.0f));
        REQUIRE(entity2Foo->a == 2000);

        world.destroyImmediate(entity2);
        world.destroyImmediate(entity1);
        world.destroyImmediate(entity0);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Destroy Entity with Components", "[ecs::world]")
    {
        Archetype* fooBarArchetype = ArchetypeRegistry::get<Foo, Bar>();

        World world;
        Entity entity = world.createImmediate();
        const auto initialFooBarCount = fooBarArchetype->entityCount();

        world.addComponentsImmediate<Foo, Bar>(entity);

        REQUIRE(fooBarArchetype->entityCount() == (initialFooBarCount + 1));
        REQUIRE(world.componentCount(entity) == 2);

        world.destroyImmediate(entity);

        REQUIRE(fooBarArchetype->entityCount() == initialFooBarCount);
        REQUIRE(world.isAlive(entity) == false);
    } LITL_END_TEST_CASE

    namespace ComponentCtorDtorCallTest
    {
        static uint32_t CtorDtorTestCount = 0;

        struct CtorDtorTestComponent
        {
            CtorDtorTestComponent()
            {
                CtorDtorTestCount++;
            }

            ~CtorDtorTestComponent()
            {
                CtorDtorTestCount--;
            }

            uint32_t value;
        };
    }

    LITL_TEST_CASE("Component Ctor Dtor Call", "[ecs::world]")
    {
        World world;
        Entity entity0 = world.createImmediate();
        Entity entity1 = world.createImmediate();

        REQUIRE(ComponentCtorDtorCallTest::CtorDtorTestCount == 0);

        world.addComponentImmediate<ComponentCtorDtorCallTest::CtorDtorTestComponent>(entity0);

        REQUIRE(ComponentCtorDtorCallTest::CtorDtorTestCount == 1);

        world.addComponentImmediate<ComponentCtorDtorCallTest::CtorDtorTestComponent>(entity1);

        REQUIRE(ComponentCtorDtorCallTest::CtorDtorTestCount == 2);

        world.destroyImmediate(entity1);

        REQUIRE(ComponentCtorDtorCallTest::CtorDtorTestCount == 1);

        world.removeComponentImmediate<ComponentCtorDtorCallTest::CtorDtorTestComponent>(entity0);

        REQUIRE(ComponentCtorDtorCallTest::CtorDtorTestCount == 0);

        world.destroyImmediate(entity1);

        REQUIRE(ComponentCtorDtorCallTest::CtorDtorTestCount == 0);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Modify Component", "[ecs::world]")
    {
        World world;
        Entity entity = world.createImmediate();

        const uint32_t updatedValue = 55;

        world.addComponentImmediate<Foo>(entity);

        // Get
        auto fooOpt = world.getComponent<Foo>(entity);
        REQUIRE(fooOpt != std::nullopt);
        REQUIRE(fooOpt->a != updatedValue);

        // Set
        fooOpt->a = updatedValue;
        world.setComponent<Foo>(entity, *fooOpt);

        // Get again
        fooOpt = world.getComponent<Foo>(entity);
        REQUIRE(fooOpt != std::nullopt);
        REQUIRE(fooOpt->a == updatedValue);

        world.destroyImmediate(entity);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Modify Multiple Components", "[ecs::world]")
    {
        World world;
        Entity entity = world.createImmediate();

        world.addComponentsImmediate<Foo, Bar>(entity);

        Foo foo{ 50 };
        Bar bar{ 100.0f, 150 };

        world.setComponent<Foo>(entity, foo);
        world.setComponent<Bar>(entity, bar);

        std::optional<Foo> fooVal = world.getComponent<Foo>(entity);
        std::optional<Bar> barVal = world.getComponent<Bar>(entity);

        REQUIRE(fooVal != std::nullopt);
        REQUIRE(barVal != std::nullopt);

        REQUIRE(fooVal->a == foo.a);
        REQUIRE(fequals(barVal->a, bar.a) == true);
        REQUIRE(barVal->b == bar.b);

        world.destroyImmediate(entity);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Modify Multiple Entity Components", "[ecs::world]")
    {
        World world;

        constexpr auto entityCount = 10;

        std::vector<Entity> entities;
        entities.reserve(entityCount);

        // Create entities
        for (auto i = 0; i < entityCount; ++i)
        {
            entities.push_back(world.createImmediate());
            world.addComponentsImmediate<Foo, Bar>(entities[i]);
        }

        Foo foo{};
        Bar bar{};

        // Update entities
        for (auto entity : entities)
        {
            world.setComponent<Foo>(entity, foo);
            world.setComponent<Bar>(entity, bar);

            foo.a++;
            bar.b++;
        }

        // Check updates went through
        for (auto i = 0; i < entityCount; ++i)
        {
            auto entity = entities[i];
            auto entityFoo = world.getComponent<Foo>(entity);
            auto entityBar = world.getComponent<Bar>(entity);

            REQUIRE(entityFoo->a == i);
            REQUIRE(entityBar->b == i);
        }

        for (auto entity : entities)
        {
            world.destroyImmediate(entity);
        }
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Entity Mutate", "[ecs::world]")
    {
        World world;

        auto entity = world.createImmediate();

        Foo foo{ .a = 50 };
        Bar bar0{ .a = 100.0f, .b = 333 };
        Bar bar1{ .a = 10.0f, .b = 33 };
        Baz baz{ .ok = true };

        std::vector<ComponentData> add{
            { getComponentTypeId<Foo>(), &foo },
            { getComponentTypeId<Bar>(), &bar0 },
            { getComponentTypeId<Bar>(), &bar1 }
        };

        std::vector<ComponentTypeId> remove{ getComponentTypeId<Baz>() };

        // Setup Entity with a single Baz component
        REQUIRE(world.componentCount(entity) == 0);

        world.addComponentDataImmediate(entity, ComponentData{ getComponentTypeId<Baz>(), &baz});

        REQUIRE(world.componentCount(entity) == 1);
        REQUIRE(world.hasComponent<Foo>(entity) == false);
        REQUIRE(world.hasComponent<Bar>(entity) == false);
        REQUIRE(world.hasComponent<Baz>(entity) == true);

        auto getBaz = world.getComponent<Baz>(entity);

        REQUIRE(getBaz.has_value() == true);
        REQUIRE(getBaz.value().ok == baz.ok);

        // Add Foo and Bar (including a bar duplicate that will get deduped) and remove Baz

        world.mutateImmediate(entity, add, remove);

        REQUIRE(world.componentCount(entity) == 2);                     // Foo and Bar (no Baz)
        REQUIRE(world.hasComponent<Foo>(entity) == true);
        REQUIRE(world.hasComponent<Bar>(entity) == true);
        REQUIRE(world.hasComponent<Baz>(entity) == false);

        getBaz = world.getComponent<Baz>(entity);
        auto getFoo = world.getComponent<Foo>(entity);
        auto getBar = world.getComponent<Bar>(entity);

        REQUIRE(getBaz.has_value() == false);

        REQUIRE(getFoo.has_value() == true);
        REQUIRE(getFoo.value().a == foo.a);

        REQUIRE(getBar.has_value() == true);
        REQUIRE(fequals(getBar.value().a, bar0.a) == false);
        REQUIRE(getBar.value().b != bar0.b);
        REQUIRE(fequals(getBar.value().a, bar1.a) == true);       // bar1 was set second, so should be the one whose value is set last and is kept
        REQUIRE(getBar.value().b == bar1.b);

        // Make sure mutation on a dead entity does nothing
        world.destroyImmediate(entity);

        REQUIRE(world.hasComponent<Foo>(entity) == false);
        REQUIRE(world.hasComponent<Bar>(entity) == false);
        REQUIRE(world.hasComponent<Baz>(entity) == false);

        world.mutateImmediate(entity, add, remove);

        REQUIRE(world.hasComponent<Foo>(entity) == false);
        REQUIRE(world.hasComponent<Bar>(entity) == false);
        REQUIRE(world.hasComponent<Baz>(entity) == false);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Entity Mutate None", "[ecs::world]")
    {
        World world;
        auto entity = world.createImmediate();

        Foo foo{ .a = 50 }; 
        std::vector<ComponentData> add{ { getComponentTypeId<Foo>(), &foo } };
        std::vector<ComponentTypeId> remove{ getComponentTypeId<Foo>() };

        world.mutateImmediate(entity, add, remove);

        REQUIRE(world.hasComponent<Foo>(entity) == false);

        world.destroyImmediate(entity);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("World Run", "[ecs::world]")
    {
        ServiceCollection collection;
        collection.addSingleton<JobScheduler>();
        auto serviceProvider = collection.build();

        World world;
        world.setup((*serviceProvider), std::make_shared<FrameCallbacks>());

        auto entity0 = world.createImmediate();
        auto entity1 = world.createImmediate();

        world.addComponentsImmediate(entity0, Foo{ 0 }, Bar{ 0.0f, 0 });
        world.addComponentsImmediate(entity1, Foo{ 100 }, Bar{ 1.0f, 500 });
        world.getSystemCollection().addSystem<TestSystem>(SystemGroup::Update);

        REQUIRE(world.getSystemCollection().contains<TestSystem>() == true);

        world.finalize();

        REQUIRE(getTestSystemPrepared() == false);

        auto initialVersion = World::getVersion();

        for (auto i = 0; i < 10; ++i)
        {
            world.run(0.1f, 0.1f);
        }

        REQUIRE(getTestSystemPrepared() == true);                   // system->prepare() should be called before system->run(...)
        REQUIRE(World::getVersion() == (initialVersion + 10));

        REQUIRE(world.getComponent<Foo>(entity0)->a == 10);
        REQUIRE(isZero(world.getComponent<Bar>(entity0)->a) == true);
        REQUIRE(world.getComponent<Bar>(entity0)->b == 10);

        REQUIRE(world.getComponent<Foo>(entity1)->a == 110);
        REQUIRE(isOne(world.getComponent<Bar>(entity1)->a) == true);
        REQUIRE(world.getComponent<Bar>(entity1)->b == 510);

        world.destroyImmediate(entity0);
        world.destroyImmediate(entity1);
    } LITL_END_TEST_CASE;

    LITL_TEST_CASE("World Run Optional Components", "[ecs::world]")
    {
        ServiceCollection collection;
        collection.addSingleton<JobScheduler>();
        auto serviceProvider = collection.build();

        World world;
        world.setup((*serviceProvider), std::make_shared<FrameCallbacks>());

        world.getSystemCollection().addSystem<TestSystemOptionals>(SystemGroup::Update);

        auto entityFoo = world.createImmediate();
        auto entityFooBar = world.createImmediate();
        auto entityFooQux = world.createImmediate();        // Qux will (should) be skipped

        world.addComponentsImmediate(entityFoo, Foo{ 0u });
        world.addComponentsImmediate(entityFooBar, Foo{ 0u }, Bar{ 0.0f, 0u });
        world.addComponentsImmediate(entityFooQux, Foo{ 0u }, Qux{ 0u });

        auto entityFooRecord = world.getEntityRecord(entityFoo);
        auto entityFooBarRecord = world.getEntityRecord(entityFooBar);
        auto entityFooQuxRecord = world.getEntityRecord(entityFooQux);

        world.finalize();

        for (auto i = 0u; i < 10u; ++i)
        {
            world.run(0.1f, 0.1f);
        }

        REQUIRE(world.getComponent<Foo>(entityFoo)->a == 10u);
        REQUIRE(world.getComponent<Foo>(entityFooBar)->a == 10u);
        REQUIRE(world.getComponent<Bar>(entityFooBar)->b == 10u);
        REQUIRE(world.getComponent<Foo>(entityFooQux)->a == 0u);

        world.destroyImmediate(entityFoo);
        world.destroyImmediate(entityFooBar);
        world.destroyImmediate(entityFooQux);
    } LITL_END_TEST_CASE;

    LITL_TEST_CASE("System Setup", "[ecs::system]")
    {
        World world;
        ServiceCollection collection{};
        collection.addSingleton<SystemSetupService>();
        collection.addSingleton<JobScheduler>();

        auto services = collection.build();
        auto setupService = services->get<SystemSetupService>();

        REQUIRE(setupService != nullptr);
        REQUIRE(setupService->wasSetup == false);

        world.setup((*services), {});
        world.getSystemCollection().addSystem<TestSystem>(SystemGroup::Update);
        world.finalize();

        REQUIRE(setupService->wasSetup == true);
    } LITL_END_TEST_CASE

    namespace DestroySystemsTest
    {
        struct HeldService
        {
            uint32_t setupCount{ 0u };
        };

        struct HoldingSystem
        {
            std::shared_ptr<HeldService> service{ nullptr };
            static inline uint32_t aliveCount{ 0u };

            HoldingSystem() { aliveCount++; }
            ~HoldingSystem() { aliveCount--; }

            void setup(ServiceProvider& services)
            {
                service = services.get<HeldService>();
                service->setupCount++;
            }

            void prepare() {}
            void update(SystemData const& data, Entity entity, Foo& foo) { foo.a++; }
        };
    }

    namespace EditModeTest
    {
        struct GameplaySystem
        {
            void setup(ServiceProvider& services) {}
            void prepare() {}
            void update(SystemData const& data, Entity entity, Foo& foo) {}
        };

        struct EditorSystem : public GameplaySystem
        {
            static constexpr bool RunsInEditMode = true;
            void update(SystemData const& data, Entity entity, Foo& foo) {}
        };

        struct CountingGameplaySystem
        {
            void setup(ServiceProvider& services) {}
            void prepare() {}
            void update(SystemData const& data, Entity entity, Foo& foo) { foo.a += 1u; }
        };

        struct ExclusiveGameplaySystem
        {
            static constexpr SystemExecutionPolicy ExecutionPolicy = SystemExecutionPolicy::Exclusive;

            void setup(ServiceProvider& services) {}
            void prepare() {}
            void update(SystemData const& data, Entity entity, Foo& foo) { foo.a += 100u; }
        };

        struct CountingEditorSystem
        {
            static constexpr bool RunsInEditMode = true;

            void setup(ServiceProvider& services) {}
            void prepare() {}
            void update(SystemData const& data, Entity entity, Bar& bar) { bar.a += 1u; }
        };
    }

    LITL_TEST_CASE("System Edit Mode", "[ecs::system]")
    {
        World world;
        world.getSystemCollection().addSystem<EditModeTest::GameplaySystem>(SystemGroup::Update);
        world.getSystemCollection().addSystem<EditModeTest::EditorSystem>(SystemGroup::Update);

        REQUIRE(!SystemRegistry::getSystem<EditModeTest::GameplaySystem>()->runsInEditMode());
        REQUIRE(SystemRegistry::getSystem<EditModeTest::EditorSystem>()->runsInEditMode());

        world.destroySystems();
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("World Edit Mode", "[ecs::world]")
    {
        using namespace EditModeTest;

        ServiceCollection collection{};
        collection.addSingleton<JobScheduler>();
        auto services = collection.build();

        World world;
        world.setup((*services), std::make_shared<FrameCallbacks>());
        world.getSystemCollection().addSystem<CountingGameplaySystem>(SystemGroup::Update);
        world.getSystemCollection().addSystem<CountingEditorSystem>(SystemGroup::Update);
        world.getSystemCollection().addSystem<ExclusiveGameplaySystem>(SystemGroup::LateUpdate);

        const auto entity = world.createImmediate();
        world.addComponentsImmediate(entity, Foo{ 0u }, Bar{ 0u });
        world.finalize();

        const auto gameplayCount = [&]() { return world.getComponent<Foo>(entity)->a; };
        const auto editorCount = [&]() { return world.getComponent<Bar>(entity)->a; };

        // A world is not in edit mode unless told so.
        REQUIRE_FALSE(world.isEditMode());
        world.run(0.1f, 1.0f);
        REQUIRE(gameplayCount() == 101u);
        REQUIRE(editorCount() == 1u);

        // Applies from the next frame on.
        world.setEditMode(true);
        REQUIRE_FALSE(world.isEditMode());
        world.run(0.1f, 1.0f);
        REQUIRE(world.isEditMode());
        REQUIRE(gameplayCount() == 101u);
        REQUIRE(editorCount() == 2u);

        // An entity that is created meanwhile is known to the paused systems once they continue.
        const auto other = world.createImmediate();
        world.addComponentsImmediate(other, Foo{ 0u });
        world.run(0.1f, 1.0f);
        REQUIRE(world.getComponent<Foo>(other)->a == 0u);

        world.setEditMode(false);
        world.run(0.1f, 1.0f);
        REQUIRE_FALSE(world.isEditMode());
        REQUIRE(gameplayCount() == 202u);
        REQUIRE(editorCount() == 4u);
        REQUIRE(world.getComponent<Foo>(other)->a == 101u);

        world.destroySystems();
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Edit Mode is changed during a Frame", "[ecs::world]")
    {
        using namespace EditModeTest;

        ServiceCollection collection{};
        collection.addSingleton<JobScheduler>();
        auto services = collection.build();
        auto callbacks = std::make_shared<FrameCallbacks>();

        World world;
        world.setup((*services), callbacks);
        world.getSystemCollection().addSystem<CountingGameplaySystem>(SystemGroup::Update);

        const auto entity = world.createImmediate();
        world.addComponentsImmediate(entity, Foo{ 0u });
        world.finalize();

        // As the editor does. The frame still completes in the mode that it started in.
        callbacks->onFrameStart = [&world](ServiceProvider&, float) { world.setEditMode(true); };

        world.run(0.1f, 1.0f);
        REQUIRE_FALSE(world.isEditMode());
        REQUIRE(world.getComponent<Foo>(entity)->a == 1u);

        world.run(0.1f, 1.0f);
        REQUIRE(world.isEditMode());
        REQUIRE(world.getComponent<Foo>(entity)->a == 1u);

        world.destroySystems();
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Paused Frame Callbacks", "[ecs::world]")
    {
        ServiceCollection collection{};
        auto services = collection.build();
        uint32_t calls = 0u;

        FrameCallbacks callbacks{};
        callbacks.onFrameStart = [&calls](ServiceProvider&, float) { calls++; };
        callbacks.onFrameEnd = [&calls](ServiceProvider&, float) { calls++; };
        callbacks.onRender = [&calls](ServiceProvider&, float) { calls++; };
        callbacks.onSyncPoint = [&calls](ServiceProvider&, SystemGroup, std::span<EntityChange const>) { calls++; };
        callbacks.onPreGroup[static_cast<uint32_t>(SystemGroup::Update)] = [&calls](ServiceProvider&, float, SystemGroup) { calls++; };

        const auto invokeAll = [&]()
            {
                callbacks.invokeFrameStart(*services, 0.1f);
                callbacks.invokePreGroup(*services, 0.1f, SystemGroup::Update);
                callbacks.invokeSyncPoint(*services, SystemGroup::Update, {});
                callbacks.invokeRender(*services, 0.1f);
                callbacks.invokeFrameEnd(*services, 0.1f);
            };

        invokeAll();
        REQUIRE(calls == 5u);

        callbacks.isPaused = true;
        invokeAll();
        REQUIRE(calls == 5u);

        callbacks.isPaused = false;
        invokeAll();
        REQUIRE(calls == 10u);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Destroy Systems", "[ecs::system]")
    {
        using namespace DestroySystemsTest;

        ServiceCollection collection{};
        collection.addSingleton<HeldService>();
        collection.addSingleton<JobScheduler>();

        auto services = collection.build();
        auto held = services->get<HeldService>();
        const auto initialUseCount = held.use_count();

        // Twice, as the same system has to be usable again by a later world.
        for (auto i = 1u; i <= 2u; ++i)
        {
            World world;
            world.setup((*services), std::make_shared<FrameCallbacks>());
            world.getSystemCollection().addSystem<HoldingSystem>(SystemGroup::Update);

            auto entity = world.createImmediate();
            world.addComponentsImmediate(entity, Foo{ 0u });

            world.finalize();
            world.run(0.1f, 0.1f);

            REQUIRE(HoldingSystem::aliveCount == 1u);
            REQUIRE(held->setupCount == i);
            REQUIRE(held.use_count() == (initialUseCount + 1));
            REQUIRE(world.getComponent<Foo>(entity)->a == 1u);

            world.destroySystems();

            REQUIRE(HoldingSystem::aliveCount == 0u);
            REQUIRE(held.use_count() == initialUseCount);

            // Neither destroying again nor running without systems should do anything.
            world.destroySystems();
            world.run(0.1f, 0.1f);

            REQUIRE(world.getComponent<Foo>(entity)->a == 1u);

            world.destroyImmediate(entity);
        }
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Destroy Systems Before Finalize", "[ecs::system]")
    {
        using namespace DestroySystemsTest;

        World world;
        world.getSystemCollection().addSystem<HoldingSystem>(SystemGroup::Update);
        REQUIRE(HoldingSystem::aliveCount == 1u);

        world.destroySystems();
        REQUIRE(HoldingSystem::aliveCount == 0u);
        REQUIRE(world.getSystemCollection().contains<HoldingSystem>() == false);
    } LITL_END_TEST_CASE
}

LITL_REGISTER_COMPONENT(litl::tests::ComponentCtorDtorCallTest::CtorDtorTestComponent)
LITL_REGISTER_COMPONENT(litl::tests::ChunkBoundaryTest::BoundaryComponent)