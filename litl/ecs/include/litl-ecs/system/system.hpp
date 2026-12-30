#ifndef LITL_ENGINE_ECS_SYSTEM_H__
#define LITL_ENGINE_ECS_SYSTEM_H__

#include <memory>
#include <optional>
#include <tuple>
#include <vector>

#include "litl-core/api.hpp"
#include "litl-core/debug.hpp"
#include "litl-core/job/jobScheduler.hpp"
#include "litl-core/job/jobFence.hpp"
#include "litl-ecs/constants.hpp"
#include "litl-ecs/component/component.hpp"
#include "litl-ecs/system/systemRunner.hpp"
#include "litl-ecs/system/systemTraits.hpp"
#include "litl-ecs/system/systemWrapper.hpp"
#include "litl-ecs/system/systemGroup.hpp"

namespace litl
{
    static constexpr size_t SystemWrapperFuncStorageSize = 64;

    using SystemSetupFunc = void(ServiceProvider&);
    using ErasedSystemSetupFunc = void(*)(void*, ServiceProvider&);
    using ErasedSystemPrepareFunc = void(*)(void*);
    using ErasedSystemWrapperDestroyFunc = void(*)(void*);

    class SystemManager;
    class World;

    /// <summary>
    /// The result of many levels of wrapping and type erasure.
    /// Stores the user system, system runner, archetype references, etc.
    /// </summary>
    class System : public DebugInfo
    {
    public:

        LITL_API System();
        LITL_API ~System();

        LITL_API SystemTypeId id() const noexcept;

        LITL_API SystemGroup group() const noexcept;

        /// <summary>
        /// Does the system also run while a scene is being edited? If not then it is gameplay. See GetSystemRunsInEditMode.
        /// </summary>
        [[nodiscard]] bool runsInEditMode() const noexcept { return m_runsInEditMode; }

        /// <summary>
        /// Post-instantiation user system type attachment to this System instance.
        /// The user system type is used to compose the SystemRunner, but it is not required to create this System object.
        /// </summary>
        /// <typeparam name="System"></typeparam>
        template<ValidSystem S>
        void attach()
        {
            if (m_attached)
            {
                return;
            }

            setDebugName(typeid(S).name());

            using LocalWrapper = SystemWrapper<S>;
            static_assert(sizeof(LocalWrapper) <= SystemWrapperFuncStorageSize, "SystemWrapper too large for inline storage.");

            new (getLocalWrapperStorageAddress()) LocalWrapper{};

            storeLocalWrapperFunctions(
                std::move([](void* storage, ServiceProvider& services)
                    {
                        auto* wrapper = std::launder(reinterpret_cast<LocalWrapper*>(storage));
                        wrapper->setup(services);
                    }),
                std::move([](void* storage)
                    {
                        auto* wrapper = std::launder(reinterpret_cast<LocalWrapper*>(storage));
                        wrapper->prepare();
                    }),
                std::move([](void* storage, SystemData const& data, Chunk& chunk, ChunkLayout const& layout)
                    {
                        auto* wrapper = std::launder(reinterpret_cast<LocalWrapper*>(storage));
                        wrapper->run(data, chunk, layout);
                    }),
                std::move([](void* storage)
                    {
                        auto* wrapper = std::launder(reinterpret_cast<LocalWrapper*>(storage));
                        std::destroy_at(wrapper);
                    })
            );

            // Get the system components in tuple form. For example: std::tuple<Foo&, Bar&>
            using SystemComponentTuple = SystemComponents<S>;
            registerComponentTypes<SystemComponentTuple>();

            m_runsInEditMode = GetSystemRunsInEditMode<S>;
            m_attached = true;
        }

        /// <summary>
        /// Alerts the system of new archetypes so that it can bind to any relevant.
        /// </summary>
        /// <param name="newArchetypes"></param>
        LITL_API void updateArchetypes(std::vector<ArchetypeId> const& newArchetypes) const noexcept;

        /// <summary>
        /// Called once per system lifetime to initialize its internal state.
        /// </summary>
        /// <param name="services"></param>
        LITL_API void setup(ServiceProvider& services);

        /// <summary>
        /// Called once per frame, immediately prior to the parallel execution of the run method.
        /// </summary>
        LITL_API void prepare();

        /// <summary>
        /// Runs the underyling user system over the provided chunk. The actual execution is performed by a SystemRunner.
        /// This variation of run does not internally use any form of async and runs all chunks of the calling thread.
        /// </summary>
        LITL_API void run(World& world, uint32_t frameIndex, float elapsedTime, float deltaTime);

        /// <summary>
        /// Runs the underyling user system over the provided chunk. The actual execution is performed by a SystemRunner.
        /// Execution of the "run" method is done in a parallel manner using jobs and there may be any number of invocations of it operating at the same time on other chunks.
        /// </summary>
        LITL_API void runAsync(World& world, uint32_t frameIndex, float elapsedTime, float deltaTime, JobScheduler& scheduler, JobFence& fence);

    protected:

    private:

        friend class SystemCollection;
        friend class SystemManager;

        /// <summary>
        /// The opposite of attach: destroys the user system, along with everything it holds on to such as services.
        /// This System itself stays, and can be attached to again.
        /// </summary>
        void detach() noexcept;

        /// <summary>
        /// Resets this system instance. Invoked when a SystemManager is shutting down.
        /// Typically not needed in a normal application as there should only be a single World, and thus a single SystemManager.
        /// However in test suites or other special circumstances there may be multiple worlds/managers and so the mapped archetypes
        /// need to be cleared. The "root issue" is that, by design, there is only a single instance of each System.
        /// This is accomplished via a static getter (see SystemManager::getSystem). If there is a legitimate, non-test reason to
        /// have multiple worlds (and thus multiple manager and multiple system instances) then that logic would need to be changed.
        /// </summary>
        void reset() noexcept;

        /// <summary>
        /// Set the group this system is in.
        /// </summary>
        /// <param name="group"></param>
        void setGroup(SystemGroup group) noexcept;

        /// <summary>
        /// Returns the internal local buffer used to store the typed SystemWrapper.
        /// </summary>
        /// <returns></returns>
        LITL_API void* getLocalWrapperStorageAddress();

        /// <summary>
        /// Store the wrapped typed SystemWrapper setup, run, and destroy functions.
        /// </summary>
        /// <param name="setup"></param>
        /// <param name="prepare"></param>
        /// <param name="run"></param>
        /// <param name="destroy"></param>
        LITL_API void storeLocalWrapperFunctions(ErasedSystemSetupFunc setup, ErasedSystemPrepareFunc prepare, ErasedSystemRunFunc run, ErasedSystemWrapperDestroyFunc destroy);

        /// <summary>
        /// Registers that the system runs on any archetype with the specified component type.
        /// </summary>
        LITL_API void registerComponentType(ComponentTypeId componentType) const noexcept;

        /// <summary>
        /// Registers that the system can not run on any archetype with the specified component type present.
        /// </summary>
        LITL_API void registerExcludedComponentType(ComponentTypeId componentType) const noexcept;

        /// <summary>
        /// Given a tuple of System::update argument types (ie <Foo&, Bar const&>), extracts out the individual component types (Foo, Bar) 
        /// and retrieves the associated component type ids (1, 2) and registers those within the wrapper. Additionally it also extracts
        /// any component types wrapped within a Without<> and registers them as excluded component types.
        /// </summary>
        /// <typeparam name="SystemComponentTuple"></typeparam>
        template<typename SystemComponentTuple>
        void registerComponentTypes()
        {
            auto requiredComponentTypes = SystemComponentOperations<SystemComponentTuple>::extractRequiredComponentIds();

            for (auto componentType : requiredComponentTypes)
            {
                registerComponentType(componentType);
            }

            auto excludedComponentTypes = SystemComponentOperations<SystemComponentTuple>::extractExcludedComponentIds();

            for (auto componentType : excludedComponentTypes)
            {
                registerExcludedComponentType(componentType);
            }
        }

        struct Impl;
        std::unique_ptr<Impl> m_pImpl;

        bool m_attached{ false };
        bool m_runsInEditMode{ false };
    };
}

#endif