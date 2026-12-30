#ifndef LITL_ENGINE_ECS_WORLD_H__
#define LITL_ENGINE_ECS_WORLD_H__

#include <cstdint>
#include <memory>
#include <type_traits>

#include "litl-core/api.hpp"
#include "litl-core/services/serviceProvider.hpp"
#include "litl-ecs/entity/entity.hpp"
#include "litl-ecs/entity/entityRecord.hpp"
#include "litl-ecs/entity/entityCommands.hpp"
#include "litl-ecs/component/component.hpp"
#include "litl-ecs/component/componentData.hpp"
#include "litl-ecs/archetype/archetype.hpp"
#include "litl-ecs/system/systemCollection.hpp"
#include "litl-ecs/system/systemManager.hpp"
#include "litl-ecs/system/systemInfoGraph.hpp"

namespace litl
{
    class SystemCollection;
    struct FrameCallbacks;

    /// <summary>
    /// Single point of entry for general ECS operations.
    /// Users should make use of World instead of the individual registries and other constructs if possible.
    /// </summary>
    class World
    {
    public:

        LITL_API World();
        World(World const&) = delete;
        World& operator=(World const&) = delete;
        LITL_API ~World();

        [[nodiscard]] LITL_API SystemCollection& getSystemCollection() const noexcept;

        /// <summary>
        /// Invoked once by the Engine during setup.
        /// </summary>
        /// <param name="services"></param>
        LITL_API void setup(ServiceProvider& services, std::shared_ptr<FrameCallbacks> callbacks) const noexcept;

        /// <summary>
        /// Invoked once by the Engine prior to the first frame.
        /// </summary>
        LITL_API void finalize() const noexcept;

        /// <summary>
        /// Immediately creates a new Entity.
        /// 
        /// It is recommended to use an ECS Command Buffer instead. The use of this, 
        /// or other *Immediate methods, should be limited to internal engine use, 
        /// setting up simple demos, tests, etc.
        /// 
        /// Aside from thread-safety concerns, the command buffer should be used 
        /// when possible as other core systems, such as the Scene, are updated
        /// automatically when a command buffer is processed. If one would create
        /// an entity that should be tracked by the scene directly, they would also
        /// need to remember to manually invoke the scene to do so.
        /// </summary>
        /// <returns></returns>
        [[nodiscard]] LITL_API Entity createImmediate() const noexcept;

        /// <summary>
        /// Returns the record associated with the specified entity.
        /// </summary>
        /// <param name="entity"></param>
        /// <returns></returns>
        [[nodiscard]] LITL_API EntityRecord getEntityRecord(Entity entity) const noexcept;

        /// <summary>
        /// Immediately destroys the Entity.
        /// 
        /// It is recommended to use an ECS Command Buffer instead. The use of this, 
        /// or other *Immediate methods, should be limited to internal engine use, 
        /// setting up simple demos, tests, etc.
        /// </summary>
        /// <param name="entity"></param>
        LITL_API void destroyImmediate(Entity entity) const noexcept;

        /// <summary>
        /// Checks if the entity is alive and can be operated on.
        /// </summary>
        /// <param name="entity"></param>
        /// <returns></returns>
        LITL_API bool isAlive(Entity entity) const noexcept;

        /// <summary>
        /// Returns the id of the archetype the entity is in.
        /// </summary>
        /// <param name="entity"></param>
        /// <returns></returns>
        [[nodiscard]] LITL_API ArchetypeId getArchetypeId(Entity entity) const noexcept;

        /// <summary>
        /// Returns the number of components attached to this entity.
        /// </summary>
        /// <param name="entity"></param>
        /// <returns></returns>
        [[nodiscard]] LITL_API uint32_t componentCount(Entity entity) const noexcept;

        /// <summary>
        /// Immediately adds the specified component to the Entity.
        /// 
        /// It is recommended to use an ECS Command Buffer instead. The use of this, 
        /// or other *Immediate methods, should be limited to internal engine use, 
        /// setting up simple demos, tests, etc.
        /// </summary>
        /// <param name="entity"></param>
        /// <param name="component"></param>
        LITL_API void addComponentImmediate(Entity entity, ComponentTypeId component) const noexcept;

        /// <summary>
        /// Immediately adds the specified component to the Entity.
        /// 
        /// It is recommended to use an ECS Command Buffer instead. The use of this, 
        /// or other *Immediate methods, should be limited to internal engine use, 
        /// setting up simple demos, tests, etc.
        /// </summary>
        /// <returns></returns>
        template<ValidComponentType ComponentType>
        void addComponentImmediate(Entity entity) const noexcept
        {
            addComponentImmediate(entity, ComponentDescriptor::get<ComponentType>()->id);
        }

        /// <summary>
        /// Immediately adds the specified component to the Entity.
        /// 
        /// It is recommended to use an ECS Command Buffer instead. The use of this, 
        /// or other *Immediate methods, should be limited to internal engine use, 
        /// setting up simple demos, tests, etc.
        /// </summary>
        /// <returns></returns>
        template<ValidComponentType ComponentType>
        void addComponentImmediate(Entity entity, ComponentType const& component)
        {
            addComponentImmediate<ComponentType>(entity);
            setComponent(entity, component);
        }

        /// <summary>
        /// Immediately adds the component and sets the value of it.
        /// 
        /// It is recommended to use an ECS Command Buffer instead. The use of this, 
        /// or other *Immediate methods, should be limited to internal engine use, 
        /// setting up simple demos, tests, etc.
        /// </summary>
        /// <param name="entity"></param>
        /// <param name="componentData"></param>
        LITL_API void addComponentDataImmediate(Entity entity, ComponentData componentData) const noexcept;


        /// <summary>
        /// Immediately adds the specified components to the Entity.
        /// 
        /// It is recommended to use an ECS Command Buffer instead. The use of this, 
        /// or other *Immediate methods, should be limited to internal engine use, 
        /// setting up simple demos, tests, etc.
        /// </summary>
        /// <param name="entity"></param>
        /// <param name="components"></param>
        LITL_API void addComponentsImmediate(Entity entity, std::vector<ComponentTypeId>& components) const noexcept;

        /// <summary>
        /// Immediately adds the specified components to the Entity.
        /// 
        /// It is recommended to use an ECS Command Buffer instead. The use of this, 
        /// or other *Immediate methods, should be limited to internal engine use, 
        /// setting up simple demos, tests, etc.
        /// </summary>
        /// <typeparam name="...ComponentTypes"></typeparam>
        /// <param name="entity"></param>
        template<ValidComponentType... ComponentTypes>
        void addComponentsImmediate(Entity entity) const noexcept
        {
            std::vector<ComponentTypeId> componentTypeIds;
            componentTypeIds.reserve(sizeof...(ComponentTypes));
            (foldComponentTypesIntoVector<ComponentTypes>(componentTypeIds), ...);

            addComponentsImmediate(entity, componentTypeIds);
        }

        /// <summary>
        /// Immediately adds the specified components to the Entity with the provided values.
        /// 
        /// It is recommended to use an ECS Command Buffer instead. The use of this, 
        /// or other *Immediate methods, should be limited to internal engine use, 
        /// setting up simple demos, tests, etc.
        /// </summary>
        /// <typeparam name="...ComponentTypes"></typeparam>
        /// <param name="entity"></param>
        /// <param name="...Args"></param>
        template<ValidComponentType... ComponentTypes>
        void addComponentsImmediate(Entity entity, ComponentTypes&& ... Args)
        {
            (addComponentImmediate<ComponentTypes>(entity), ...);
            (setComponent(entity, Args), ...);
        }

        /// <summary>
        /// Immediately removes the specified component from the Entity.
        /// 
        /// It is recommended to use an ECS Command Buffer instead. The use of this, 
        /// or other *Immediate methods, should be limited to internal engine use, 
        /// setting up simple demos, tests, etc.
        /// </summary>
        /// <param name="entity"></param>
        /// <param name="component"></param>
        LITL_API void removeComponentImmediate(Entity entity, ComponentTypeId component) const noexcept;

        /// <summary>
        /// Immediately removes the specified component from the Entity.
        /// 
        /// It is recommended to use an ECS Command Buffer instead. The use of this, 
        /// or other *Immediate methods, should be limited to internal engine use, 
        /// setting up simple demos, tests, etc.
        /// </summary>
        /// <typeparam name="T"></typeparam>
        /// <param name="entity"></param>
        template<ValidComponentType ComponentType>
        void removeComponentImmediate(Entity entity) const noexcept
        {
            removeComponentImmediate(entity, ComponentDescriptor::get<ComponentType>()->id);
        }

        /// <summary>
        /// Immediately removed the specified components from the Entity.
        /// 
        /// It is recommended to use an ECS Command Buffer instead. The use of this, 
        /// or other *Immediate methods, should be limited to internal engine use, 
        /// setting up simple demos, tests, etc.
        /// </summary>
        /// <param name="entity"></param>
        /// <param name="components"></param>
        LITL_API void removeComponentsImmediate(Entity entity, std::vector<ComponentTypeId>& components) const noexcept;

        /// <summary>
        /// Immediately removed the specified components from the Entity.
        /// 
        /// It is recommended to use an ECS Command Buffer instead. The use of this, 
        /// or other *Immediate methods, should be limited to internal engine use, 
        /// setting up simple demos, tests, etc.
        /// </summary>
        /// <typeparam name="...ComponentTypes"></typeparam>
        /// <param name="entity"></param>
        template<ValidComponentType... ComponentTypes>
        void removeComponentsImmediate(Entity entity) const noexcept
        {
            std::vector<ComponentTypeId> componentTypeIds;
            componentTypeIds.reserve(sizeof...(ComponentTypes));
            (foldComponentTypesIntoVector<ComponentTypes>(componentTypeIds), ...);

            removeComponentsImmediate(entity, componentTypeIds);
        }

        /// <summary>
        /// Returns the specified component on the Entity if it exists.
        /// 
        /// Note: that it is generally unusual to retrieve a component in this manner as 
        /// components should typically be processed iteratively in a system.
        /// 
        /// Note Note: Modifying the returned component does NOT modify the component
        /// stored within the archetype chunk (aka it does nothing). To update the 
        /// component use the setComponent method. This is intentional as a retrieval
        /// via this method may be done at an unsafe time and so any modifications
        /// should also be intentionally (and thoughtfully) done.
        /// </summary>
        /// <typeparam name="ComponentType"></typeparam>
        /// <param name="entity"></param>
        /// <returns></returns>
        template<ValidComponentType ComponentType>
        [[nodiscard]] std::optional<ComponentType> getComponent(Entity entity) const noexcept
        {
            if (!isAlive(entity))
            {
                return std::nullopt;
            }

            const auto record = getEntityRecord(entity);
            
            if (!record.archetype->hasComponent<ComponentType>())
            {
                return std::nullopt;
            }

            return record.archetype->getComponent<ComponentType>(record);
        }

        /// <summary>
        /// Does the entity have the specified component type?
        /// </summary>
        /// <typeparam name="ComponentType"></typeparam>
        /// <param name="entity"></param>
        /// <returns></returns>
        template<ValidComponentType ComponentType>
        bool hasComponent(Entity entity) const noexcept
        {
            if (!isAlive(entity))
            {
                return false;
            }

            const auto record = getEntityRecord(entity);

            return record.archetype->hasComponent<ComponentType>();
        }

        /// <summary>
        /// Does the entity have the specified component type?
        /// </summary>
        /// <param name="entity"></param>
        /// <param name="component"></param>
        /// <returns></returns>
        LITL_API bool hasComponent(Entity entity, ComponentTypeId component) const noexcept;

        /// <summary>
        /// Returns a pointer to the component of the entity, for code that does not know its type. Together with ComponentDescriptor::structType
        /// this can be used to read and write the fields of any component. Returns null if the entity is not alive or does not have the component.
        /// 
        /// Unlike getComponent this is not a copy, so changes are made to the component itself.
        /// 
        /// Use the pointer immediately and do not store it. It is no longer valid once any entity is destroyed, or has components added or removed,
        /// as this can also move the components of other entities. It must also not be used while systems are running.
        /// </summary>
        [[nodiscard]] LITL_API void* getRawComponent(Entity entity, ComponentTypeId component) const noexcept;

        /// <summary>
        /// Sets the value of the specified component for the Entity if it exists.
        /// 
        /// Note: that it is generally unusual to set a component value in this manner as
        /// components should typically be processed iteratively in a system.
        /// </summary>
        /// <typeparam name="ComponentType"></typeparam>
        /// <param name="entity"></param>
        /// <param name="component"></param>
        template<ValidComponentType ComponentType>
        void setComponent(Entity entity, ComponentType const& component) noexcept
        {
            if (!isAlive(entity))
            {
                return;
            }

            const auto record = getEntityRecord(entity);

            if (!record.archetype->hasComponent<ComponentType>())
            {
                return;
            }

            record.archetype->setComponent<ComponentType>(record, component);
        }

        /// <summary>
        /// Adds and removes multiple components from an entity at the same time.
        /// 
        /// It is recommended to use an ECS Command Buffer instead. The use of this, 
        /// or other *Immediate methods, should be limited to internal engine use, 
        /// setting up simple demos, tests, etc.
        /// 
        /// Returns the archetype that the entity was moved into.
        /// </summary>
        /// <param name="entity"></param>
        /// <param name="add"></param>
        /// <param name="remove"></param>
        LITL_API ArchetypeId mutateImmediate(Entity entity, std::span<ComponentData> add, std::span<ComponentTypeId> remove) const noexcept;

        /// <summary>
        /// Runs all systems.
        /// </summary>
        /// <param name="dt">Time between start of last frame and start of this frame.</param>
        /// <param name="fixedStep">The fixed frame time for the FixedUpdate group.</para>
        LITL_API void run(float dt, float fixedStep);

        /// <summary>
        /// Destroys all systems, and releases the services that they hold on to. No system runs after this.
        /// 
        /// Must be called before the program exits, on the main thread, and while no systems are running. Systems otherwise live until the static data
        /// of the engine is destroyed. When the engine is a DLL, that is after the game module, which has the code of its systems, has already shut down.
        /// </summary>
        LITL_API void destroySystems() const noexcept;

        /// <summary>
        /// Retrieves the entity command buffer for the current thread.
        /// </summary>
        /// <returns></returns>
        [[nodiscard]] LITL_API EntityCommands& getCommandBuffer() const noexcept;

        /// <summary>
        /// Builds and returns a SystemInfoGraph which details all systems in the world and where they are "located" (group and layer).
        /// </summary>
        /// <returns></returns>
        [[nodiscard]] LITL_API SystemInfoGraph buildInfoGraph() const noexcept;

        /// <summary>
        /// Returns the current version of the World which is incremented each frame.
        /// </summary>
        /// <returns></returns>
        [[nodiscard]] LITL_API static uint32_t getVersion() noexcept;

        /// <summary>
        /// Returns the current ECS world frame. 
        /// Note that this may not always line up exactly with a renderer frame count as they may be using multiple frames-in-flight.
        /// </summary>
        [[nodiscard]] LITL_API uint32_t getFrame() noexcept;

        /// <summary>
        /// In edit mode the game is paused: only systems with 'static constexpr bool RunsInEditMode = true;' run,
        /// and the engine does not call the callbacks of the game. Time continues.
        ///
        /// Applies from the start of the next frame on, so that a frame is never half of each. Only call this from the main thread.
        /// </summary>
        LITL_API void setEditMode(bool editMode) noexcept;

        /// <summary>
        /// Is the current frame one of edit mode? See setEditMode.
        /// </summary>
        [[nodiscard]] LITL_API bool isEditMode() const noexcept;

    protected:

    private:

        friend class SystemCollection;
        friend class SystemManager;

        [[nodiscard]] SystemManager& getSystemManager() const noexcept;
        void processCommandBuffers(SystemGroup group) const noexcept;
        
        struct Impl;
        std::unique_ptr<Impl> m_pImpl;

        static thread_local uint32_t t_threadIndex;
    };
}

#endif