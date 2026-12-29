#include "tests.hpp"

#include "litl-ecs/tests-common.hpp"
#include "litl-ecs/entity/entityCommandProcessor.hpp"
#include "litl-ecs/entity/entityRegistry.hpp"
#include "litl-ecs/entity/entityCommands.hpp"
#include "litl-core/math.hpp"

namespace litl::tests
{
    LITL_TEST_CASE("Queue Single", "[ecs::entityCommands]")
    {
        EntityCommandQueue queue;

        REQUIRE(queue.count() == 0);
        REQUIRE(queue.empty() == true);

        queue.push(EntityCommand{ .type = EntityCommandType::DestroyEntity });

        REQUIRE(queue.count() == 1);
        REQUIRE(queue.empty() == false);

        auto command = queue.next();

        REQUIRE(command.has_value());
        REQUIRE(command.value().type == EntityCommandType::DestroyEntity);
        REQUIRE(command.value().queue == nullptr); // only for addcomponent
        REQUIRE(queue.count() == 0);
        REQUIRE(queue.empty() == true);

        command = queue.next();

        REQUIRE(!command.has_value());
        REQUIRE(queue.count() == 0);
        REQUIRE(queue.empty() == true);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Queue Component", "[ecs::entityCommands]")
    {
        EntityCommandQueue queue;

        Foo foo{ 50 };
        Bar bar{ 1337.0f, 8 };

        const auto fooDesc = ComponentDescriptor::get<Foo>();
        const auto barDesc = ComponentDescriptor::get<Bar>();

        queue.push(EntityCommand{
            .type = EntityCommandType::AddComponent,
            .componentInfo = ComponentCommandInfo {
                .component = fooDesc->id
            }
        }, &foo);

        queue.push(EntityCommand{
            .type = EntityCommandType::AddComponent,
            .componentInfo = ComponentCommandInfo {
                .component = barDesc->id
            }
        }, &bar);

        REQUIRE(queue.count() == 2);

        auto fooCommand = queue.next();
        auto barCommand = queue.next();

        REQUIRE(fooCommand.has_value());
        REQUIRE(barCommand.has_value());
        REQUIRE(queue.count() == 0);

        REQUIRE((*fooCommand).type == EntityCommandType::AddComponent);
        REQUIRE((*fooCommand).componentInfo.component == fooDesc->id);
        REQUIRE((*fooCommand).queue == &queue);

        REQUIRE((*barCommand).type == EntityCommandType::AddComponent);
        REQUIRE((*barCommand).componentInfo.component == barDesc->id);
        REQUIRE((*barCommand).queue == &queue);

        Foo fooCopy{};
        Bar barCopy{};

        REQUIRE(fooCopy.a == 0);
        REQUIRE(barCopy.a == 0);

        queue.loadComponent((*fooCommand), &fooCopy);
        queue.loadComponent((*barCommand), &barCopy);

        REQUIRE(fooCopy.a == foo.a);
        REQUIRE(fequals(barCopy.a, bar.a));
        REQUIRE(barCopy.b == bar.b);

    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Queue Many Components", "[ecs::entityCommands]")
    {
        // Tests adding a lot of components (enough to make 10 pool) and that they can be loaded.
        constexpr uint32_t commandCount = (ecs::constants::entity_command_pool_size / sizeof(Foo)) * 10;

        EntityCommandQueue queue;
        Foo foo{ 0 };
        const auto fooType = ComponentDescriptor::get<Foo>()->id;

        // Run multiple times to make sure the recovery from all of the pops and resets is fine.
        for (auto i = 0; i < 10; ++i)
        {
            for (auto j = 0; j < commandCount; ++j)
            {
                foo.a = j;
                queue.push(EntityCommand{ 
                    .type = EntityCommandType::AddComponent, 
                    .componentInfo = ComponentCommandInfo {
                        .component = fooType
                    }
                }, &foo);
            }

            bool isWrong = false;

            for (auto j = 0; j < commandCount && !isWrong; ++j)
            {
                auto command = queue.next();
                queue.loadComponent((*command), &foo);
                isWrong = foo.a != j;
            }

            REQUIRE(isWrong == false);
            REQUIRE(queue.empty());
            REQUIRE(queue.poolCount() == 10);

            queue.reset();

            // Pools should remain after reset, just their offsets reset to 0.
            REQUIRE(queue.poolCount() == 10);
        }
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Commands", "[ecs::entityCommands]")
    {
        EntityRegistry::clear();
        EntityCommands commands;
        const auto entityRecord = EntityRegistry::create();

        commands.destroyEntity(entityRecord.entity);
        commands.addComponent<Foo>(entityRecord.entity);
        commands.removeComponent<Foo>(entityRecord.entity);

        REQUIRE(commands.actionableCommandCount() == 3);
        EntityRegistry::clear();
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Commands For Dead Entities", "[ecs::entityCommands]")
    {
        World world;
        EntityCommands commands;

        auto dead = world.createImmediate();
        world.destroyImmediate(dead);
        auto live = world.createImmediate();

        REQUIRE(live.index == dead.index);

        // The old handle should be ignored, and not affect the entity that now uses the same index.
        commands.addComponent<Foo>(dead);
        commands.addComponent<Bar>(live);
        commands.destroyEntity(dead);

        std::vector<EntityCommands*> buffers{ &commands };
        std::vector<EntityChange> changes;
        EntityCommandProcessor processor;
        processor.process(world, buffers, changes);

        REQUIRE(world.isAlive(live) == true);
        REQUIRE(world.getComponent<Foo>(live).has_value() == false);
        REQUIRE(world.getComponent<Bar>(live).has_value() == true);

        REQUIRE(changes.size() == 1);
        REQUIRE(changes[0].type == EntityChangeType::ChangeArchetype);
        REQUIRE(changes[0].entity == live);

        world.destroyImmediate(live);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Materialize and Extract", "[ecs::entityCommands]")
    {
        EntityRegistry::clear();
        World world;
        EntityCommands commands;

        auto deferred0 = commands.createEntity();
        commands.addComponent<Foo>(deferred0);

        auto deferred1 = commands.createEntity();
        commands.addComponent<Bar>(deferred1);
        
        commands.removeComponent<Foo>(deferred0);
        commands.destroyEntity(deferred0);

        // Expected actionable commands:
        //      create entity
        //      add component
        //      create tntity
        //      add component
        //      remove component
        //      destroy

        REQUIRE(commands.actionableCommandCount() == 6);

        std::vector<EntityCommand> materialized;
        materialized.resize(commands.actionableCommandCount());
        commands.extractCommands(world, materialized, 0);

        REQUIRE(materialized[0].entity.isNull() == false);
        REQUIRE(materialized[0].type == EntityCommandType::CreateEntity);

        REQUIRE(materialized[1].entity.isNull() == false);
        REQUIRE(materialized[1].type == EntityCommandType::AddComponent);
        REQUIRE(materialized[1].componentInfo.component == ComponentDescriptor::get<Foo>()->id);

        REQUIRE(materialized[2].entity.isNull() == false);
        REQUIRE(materialized[2].type == EntityCommandType::CreateEntity);

        REQUIRE(materialized[3].entity.isNull() == false);
        REQUIRE(materialized[3].type == EntityCommandType::AddComponent);
        REQUIRE(materialized[3].componentInfo.component == ComponentDescriptor::get<Bar>()->id);

        REQUIRE(materialized[4].entity.isNull() == false);
        REQUIRE(materialized[4].type == EntityCommandType::RemoveComponent);
        REQUIRE(materialized[4].componentInfo.component == ComponentDescriptor::get<Foo>()->id);

        REQUIRE(materialized[5].entity.isNull() == false);
        REQUIRE(materialized[5].type == EntityCommandType::DestroyEntity);

        EntityRegistry::clear();
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Local Component Copy", "[ecs::entityCommands]")
    {
        EntityRegistry::clear();
        World world;
        EntityCommands commands;

        auto entity = commands.createEntity();
        commands.addComponent<Foo>(entity, Foo{ 55 });

        REQUIRE(commands.actionableCommandCount() == 2);        // create entity + add component

        std::vector<EntityCommand> materialized;
        materialized.resize(commands.actionableCommandCount());
        commands.extractCommands(world, materialized, 0);

        REQUIRE(materialized[0].type == EntityCommandType::CreateEntity);
        REQUIRE(materialized[0].entity.isNull() == false);
        REQUIRE(materialized[0].componentInfo.data == nullptr);

        REQUIRE(materialized[1].type == EntityCommandType::AddComponent);
        REQUIRE(materialized[1].entity.isNull() == false);
        REQUIRE(materialized[1].componentInfo.data != nullptr);

        Foo entityFoo{};

        REQUIRE(entityFoo.a == 0);

        memcpy(&entityFoo, materialized[1].componentInfo.data, sizeof(Foo));

        REQUIRE(entityFoo.a == 55);

        EntityRegistry::clear();
    } LITL_END_TEST_CASE;

    LITL_TEST_CASE("Local Component Copy Many", "[ecs::entityCommands]")
    {
        // same as the other test, but enough to generate multiple local data blocks within the command buffer
        constexpr uint32_t ComponentCount = 8192u;
        constexpr uint32_t ExpectedCommandCount = ComponentCount * 2u; // each create component command is preceeded by a create entity command
        EntityRegistry::clear();
        World world;
        EntityCommands commands;

        void* firstFooPtr = nullptr;

        Foo shared{ 13371337 };
        Foo first{};
        Foo last{};
        Foo leet{};

        for (auto i = 0u; i < 10u; ++i)
        {
            for (auto j = 0u; j < ComponentCount; ++j)
            {
                if (j == 1337)
                {
                    // throw a single shared data (instead of local data) test into here
                    commands.addComponent(commands.createEntity(), getComponentTypeId<Foo>(), &shared);
                }
                else
                {
                    commands.addComponent<Foo>(commands.createEntity(), Foo{ j });
                }
            }

            REQUIRE(commands.actionableCommandCount() == ExpectedCommandCount);

            std::vector<EntityCommand> materialized;
            materialized.resize(commands.actionableCommandCount());
            commands.extractCommands(world, materialized, 0);

            REQUIRE(materialized.size() == ExpectedCommandCount);

            REQUIRE(materialized[0].type == EntityCommandType::CreateEntity);
            REQUIRE(materialized[0].entity.isNull() == false);
            REQUIRE(materialized[0].componentInfo.data == nullptr);

            REQUIRE(materialized[1].type == EntityCommandType::AddComponent);
            REQUIRE(materialized[1].entity.isNull() == false);
            REQUIRE(materialized[1].componentInfo.data != nullptr);

            if (firstFooPtr == nullptr)
            {
                firstFooPtr = materialized[1].componentInfo.data;
            }
            else
            {
                // ensure block reuse
                REQUIRE(firstFooPtr == materialized[1].componentInfo.data);
            }

            REQUIRE(first.a == 0);
            memcpy(&first, materialized[1].componentInfo.data, sizeof(Foo));
            REQUIRE(first.a == 0);
            first.a = 0;

            REQUIRE(materialized[ExpectedCommandCount - 1].entity.isNull() == false);
            REQUIRE(materialized[ExpectedCommandCount - 1].componentInfo.data != nullptr);

            REQUIRE(last.a == 0);
            memcpy(&last, materialized[ExpectedCommandCount - 1].componentInfo.data, sizeof(Foo));
            REQUIRE(last.a == ComponentCount - 1);
            last.a = 0;

            REQUIRE(leet.a == 0);
            memcpy(&leet, materialized[(1337 * 2) + 1].componentInfo.data, sizeof(Foo));
            REQUIRE(leet.a == shared.a);
            leet.a = 0;

            commands.reset();
        }

        EntityRegistry::clear();
    } LITL_END_TEST_CASE
}