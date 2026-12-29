#include <vector>

#include "litl-core/thread.hpp"
#include "litl-ecs/system/system.hpp"
#include "litl-ecs/archetype/archetype.hpp"
#include "litl-ecs/archetype/archetypeRegistry.hpp"
#include "litl-ecs/world.hpp"

namespace litl
{
    /// <summary>
    /// This part is fun.
    /// 
    /// Originally there was a System::m_setupFunc and System::m_runFunc which were std::function<SystemSetupFunc> and std::function<SystemRunFunc>, respectively.
    /// However there were concerns about having std::function (particularly the run func) on such a hotpath that is running ECS systems.
    /// 
    /// Within storedSystemWrapper is a locally stored typed SystemWrapper, which is created in attach.
    /// The individual funcs call into that local SystemWrapper.
    /// 
    /// By doing this, we avoid the costs associated with std::function. Of primary concern in here is the indirect call introduced by 
    /// the used std::function (potentially removing compiler optimizations) and avoiding the heap allocation (and freeing) done to capture non-trivial state.
    /// </summary>
    struct StoredWrappedFunctions
    {
        alignas(16) std::byte storedSystemWrapper[SystemWrapperFuncStorageSize];
        ErasedSystemSetupFunc setupFunc{ nullptr };
        ErasedSystemPrepareFunc prepareFunc{ nullptr };
        ErasedSystemRunFunc runFunc{ nullptr };
        ErasedSystemWrapperDestroyFunc destroyFunc{ nullptr };

        ~StoredWrappedFunctions()
        {
            destroyWrapper();
        }

        void destroyWrapper() noexcept
        {
            if (destroyFunc != nullptr)
            {
                (*destroyFunc)(storedSystemWrapper);
            }

            setupFunc = nullptr;
            prepareFunc = nullptr;
            runFunc = nullptr;
            destroyFunc = nullptr;
        }
    };

    struct System::Impl
    {
        const SystemTypeId id;
        SystemGroup group{ SystemGroup::Update };
        StoredWrappedFunctions functions;
        std::vector<ComponentTypeId> requiredComponentTypes;
        std::vector<ComponentTypeId> excludedComponentTypes;
        std::vector<Archetype*> archetypes;
    };

    namespace
    {
        static SystemTypeId nextSystemId()
        {
            static SystemTypeId id = 0;
            return id++;
        }
    }

    System::System()
        : m_pImpl(std::make_unique<System::Impl>(nextSystemId()))
    {

    }
    
    System::~System()
    {

    }

    SystemTypeId System::id() const noexcept
    {
        return m_pImpl->id;
    }

    void System::detach() noexcept
    {
        m_pImpl->functions.destroyWrapper();
        m_pImpl->requiredComponentTypes.clear();
        m_pImpl->excludedComponentTypes.clear();
        m_pImpl->archetypes.clear();
        m_attached = false;
    }

    void System::reset() noexcept
    {
        m_pImpl->archetypes.clear();
    }

    void System::setGroup(SystemGroup group) noexcept
    {
        m_pImpl->group = group;
    }

    SystemGroup System::group() const noexcept
    {
        return m_pImpl->group;
    }

    void* System::getLocalWrapperStorageAddress()
    {
        return &m_pImpl->functions.storedSystemWrapper;
    }

    void System::storeLocalWrapperFunctions(ErasedSystemSetupFunc setup, ErasedSystemPrepareFunc prepare, ErasedSystemRunFunc run, ErasedSystemWrapperDestroyFunc destroy)
    {
        m_pImpl->functions.setupFunc = setup;
        m_pImpl->functions.prepareFunc = prepare;
        m_pImpl->functions.runFunc = run;
        m_pImpl->functions.destroyFunc = destroy;
    }

    void System::registerComponentType(ComponentTypeId const componentType) const noexcept
    {
        m_pImpl->requiredComponentTypes.push_back(componentType);
    }

    void System::registerExcludedComponentType(ComponentTypeId componentType) const noexcept
    {
        m_pImpl->excludedComponentTypes.push_back(componentType);
    }

    void System::updateArchetypes(std::vector<ArchetypeId> const& newArchetypes) const noexcept
    {
        for (auto archetypeId : newArchetypes)
        {
            bool validArchetype = true;
            auto* archetype = ArchetypeRegistry::getById(archetypeId);
            
            // Make sure all required all present
            for (size_t i = 0; i < m_pImpl->requiredComponentTypes.size() && validArchetype; ++i)
            {
                validArchetype = validArchetype && archetype->hasComponent(m_pImpl->requiredComponentTypes[i]);
            }

            // Make sure no excluded component types are present
            for (size_t i = 0; i < m_pImpl->excludedComponentTypes.size() && validArchetype; ++i)
            {
                validArchetype = validArchetype && !archetype->hasComponent(m_pImpl->excludedComponentTypes[i]);
            }

            if (validArchetype)
            {
                m_pImpl->archetypes.push_back(archetype);
            }
        }
    }

    void System::setup(ServiceProvider& services)
    {
        assert(m_pImpl->functions.setupFunc != nullptr);
        m_pImpl->functions.setupFunc(m_pImpl->functions.storedSystemWrapper, services);
    }

    void System::prepare()
    {
        assert(m_pImpl->functions.prepareFunc != nullptr);
        m_pImpl->functions.prepareFunc(m_pImpl->functions.storedSystemWrapper);
    }

    void System::run(World& world, uint32_t frameIndex, float elapsedTime, float deltaTime)
    {
        assert(m_pImpl->functions.runFunc != nullptr);

        auto& commandBuffer = world.getCommandBuffer();

        const SystemData data{
            .world = world,
            .commands = commandBuffer,
            .threadIndex = ThreadInfo::get().index,
            .frameIndex = frameIndex,
            .elapsedTime = elapsedTime,
            .deltaTime = deltaTime
        };

        for (auto archetype : m_pImpl->archetypes)
        {
            const auto chunkCount = archetype->chunkCount();
            const auto& layout = archetype->chunkLayout();

            for (auto ci = 0; ci < chunkCount; ++ci)
            {
                m_pImpl->functions.runFunc(m_pImpl->functions.storedSystemWrapper, data, archetype->getChunk(ci), layout);
            }
        }
    }

    void System::runAsync(World& world, uint32_t frameIndex, float elapsedTime, float deltaTime, JobScheduler& scheduler, JobFence& fence)
    {
        assert(m_pImpl->functions.runFunc != nullptr);

        for (auto* archetype : m_pImpl->archetypes)
        {
            const auto chunkCount = archetype->chunkCount();

            for (auto ci = 0; ci < chunkCount; ++ci)
            {
                scheduler.createAndSubmit([this, &world, frameIndex, elapsedTime, deltaTime, archetype, ci](Job* job)
                {
                    auto& commandBuffer = world.getCommandBuffer();

                    const SystemData data{
                        .world = world,
                        .commands = commandBuffer,
                        .threadIndex = ThreadInfo::get().index,
                        .frameIndex = frameIndex,
                        .elapsedTime = elapsedTime,
                        .deltaTime = deltaTime
                    };

                    (*m_pImpl->functions.runFunc)(m_pImpl->functions.storedSystemWrapper, data, archetype->getChunk(ci), archetype->chunkLayout());
                }, fence, nullptr);
            }
        }
    }
}