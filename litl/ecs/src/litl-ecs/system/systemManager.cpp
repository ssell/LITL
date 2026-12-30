#include <array>
#include <cassert>
#include <mutex>
#include <numeric>
#include <optional>
#include <vector>

#include "litl-core/logging/logging.hpp"
#include "litl-core/containers/flatHashMap.hpp"
#include "litl-ecs/archetype/archetypeRegistry.hpp"
#include "litl-ecs/system/systemManager.hpp"
#include "litl-ecs/system/systemGraph.hpp"
#include "litl-ecs/system/system.hpp"
#include "litl-ecs/frameCallbacks.hpp"
#include "litl-ecs/world.hpp"

namespace litl
{
    namespace
    {
        
    }

    struct SystemManager::Impl
    {
        ServiceProvider* services = nullptr;
        std::shared_ptr<FrameCallbacks> callbacks = nullptr;
        std::mutex systemsMutex;
        std::array<SystemGraph, SystemGroupCount> schedules;
        std::vector<System*> systems;
        std::vector<System*> runningParallelSystems;
        std::vector<System*> runningExclusiveSystems;
        FlatHashMap<SystemTypeId, uint32_t> systemMap;        // value = index into systems
        std::vector<System*> newSystems;

        [[nodiscard]] System* getSystemById(SystemTypeId id) noexcept
        {
            const auto systemIndex = systemMap.find(id);
            return systems[systemIndex.value()];
        }
    };

    SystemManager::SystemManager()
        : m_pImpl(std::make_unique<SystemManager::Impl>())
    {
        m_pImpl->schedules.fill({});
        m_pImpl->runningParallelSystems.reserve(32u);
        m_pImpl->runningExclusiveSystems.reserve(32u);
    }

    SystemManager::~SystemManager()
    {
        for (auto* system : m_pImpl->systems)
        {
            system->reset();
        }
    }

    void SystemManager::destroySystems() const noexcept
    {
        std::lock_guard<std::mutex> lock(m_pImpl->systemsMutex);

        for (auto iter = m_pImpl->systems.rbegin(); iter != m_pImpl->systems.rend(); ++iter)
        {
            (*iter)->detach();
        }

        m_pImpl->systems.clear();
        m_pImpl->newSystems.clear();
        m_pImpl->systemMap.clear();
        m_pImpl->schedules.fill({});
    }

    void SystemManager::setup(ServiceProvider& services, std::shared_ptr<FrameCallbacks> callbacks) noexcept
    {
        m_pImpl->services = &services;
        m_pImpl->callbacks = callbacks;
    }

    void SystemManager::addSystem(System* system, SystemGroup group, SystemExecutionPolicy executionPolicy, std::vector<SystemComponentInfo> const& componentInfo) const noexcept
    {
        const auto systemId = system->id();
        bool isSystemAlreadyKnown = false;

        {
            std::lock_guard<std::mutex> lock(m_pImpl->systemsMutex);

            for (auto system : m_pImpl->systems)
            {
                // assert if system is already known
                if (system->id() == systemId)
                {
                    isSystemAlreadyKnown = true;
                    break;
                }
            }

            assert(!isSystemAlreadyKnown);

            system->setGroup(group);

            m_pImpl->systemMap.insert(system->id(), static_cast<uint32_t>(m_pImpl->systems.size()));
            m_pImpl->systems.push_back(system);
            m_pImpl->newSystems.push_back(system);
            m_pImpl->schedules[static_cast<uint32_t>(group)].add(systemId, executionPolicy, componentInfo);
        }
    }

    void SystemManager::addSystemDependency(System* system, System* dependsOn) const noexcept
    {
        assert(system != nullptr);
        assert(dependsOn != nullptr);

        if (system->group() == dependsOn->group())
        {
            m_pImpl->schedules[static_cast<uint32_t>(system->group())].addDependency(system->id(), dependsOn->id());
        }
    }

    void SystemManager::addSystemPlacementHint(System* system, SystemPlacementHint hint) const noexcept
    {
        assert(system != nullptr);
        m_pImpl->schedules[static_cast<uint32_t>(system->group())].setPlacementHint(system->id(), hint);
    }

    /// <summary>
    /// At the start of each frame we want to alert all systems of any new Archetypes that have been created since the last frame.
    /// </summary>
    void SystemManager::updateSystemArchetypes() const noexcept
    {
        const auto newArchetypes = ArchetypeRegistry::fetchNewArchetypes();

        if (!m_pImpl->newSystems.empty())
        {
            // Register existing Archetypes with new Systems
            const auto oldArchetypeCount = ArchetypeRegistry::archetypeCount() - newArchetypes.size();
            auto oldArchetypes = std::vector<ArchetypeId>(oldArchetypeCount);

            std::iota(oldArchetypes.begin(), oldArchetypes.end(), 0);

            for (auto system : m_pImpl->newSystems)
            {
                system->updateArchetypes(oldArchetypes);
            }

            m_pImpl->newSystems.clear();
        }

        // Register new Archetypes with all Systems
        if (!newArchetypes.empty())
        {
            for (auto system : m_pImpl->systems)
            {
                system->updateArchetypes(newArchetypes);
            }
        }
    }

    void SystemManager::finalize(ServiceProvider& services) const noexcept
    {
        for (auto i = 0; i < m_pImpl->schedules.size(); ++i)
        {
            if (!m_pImpl->schedules[i].build())
            {
                // ... todo handle schedule build failure ...
                logError("Cycle detected in System Schedule ", i);
            }
        }

        for (auto* system : m_pImpl->systems)
        {
            system->setup(services);
        }
    }

    void SystemManager::prepareFrame() const noexcept
    {
        updateSystemArchetypes();
    }

    void SystemManager::run(World& world, uint32_t frameIndex, float elapsedTime, float deltaTime, SystemGroup group)
    {
        m_pImpl->schedules[static_cast<uint32_t>(group)].run(world, frameIndex, elapsedTime, deltaTime, m_pImpl->systems);
    }

    void SystemManager::run(World& world, uint32_t frameIndex, float elapsedTime, float deltaTime, SystemGroup group, JobScheduler& scheduler)
    {
        m_pImpl->callbacks->invokePreGroup(*m_pImpl->services, deltaTime, group);

        auto& schedule = m_pImpl->schedules[static_cast<uint32_t>(group)];
        auto systemLayers = schedule.getLayers();
        const bool isEditMode = world.isEditMode();

        const auto addRunningSystem = [this, isEditMode](std::vector<System*>& runningSystems, SystemTypeId systemId)
            {
                auto* system = m_pImpl->getSystemById(systemId);

                if (!isEditMode || system->runsInEditMode())
                {
                    runningSystems.push_back(system);
                }
            };

        for (auto& layer : systemLayers)
        {
            // -----------------------------------------------------------------------------
            // Build System Lists
            // -----------------------------------------------------------------------------

            m_pImpl->runningParallelSystems.clear();
            m_pImpl->runningExclusiveSystems.clear();

            for (auto psystemId : layer.parallelNodes)
            {
                addRunningSystem(m_pImpl->runningParallelSystems, psystemId);
            }

            for (auto esystemId : layer.exclusiveNodes)
            {
                addRunningSystem(m_pImpl->runningExclusiveSystems, esystemId);
            }

            // -----------------------------------------------------------------------------
            // Prepare (sequential)
            // -----------------------------------------------------------------------------

            for (auto* runningSystem : m_pImpl->runningExclusiveSystems)
            {
                runningSystem->prepare();
            }

            for (auto* runningSystem : m_pImpl->runningParallelSystems)
            {
                runningSystem->prepare();
            }

            // -----------------------------------------------------------------------------
            // Run SystemExecutionPolicy::Exclusive
            // -----------------------------------------------------------------------------

            if (!m_pImpl->runningExclusiveSystems.empty())
            {
                JobFence exclusiveLayerFence{ &scheduler, JobPriority::High };

                scheduler.createAndSubmit([this, &world, frameIndex, elapsedTime, deltaTime](Job* job)
                {
                    for (auto* runningSystem : m_pImpl->runningExclusiveSystems)
                    {
                        runningSystem->run(world, frameIndex, elapsedTime, deltaTime);
                    }
                }, exclusiveLayerFence, nullptr);

                exclusiveLayerFence.wait();
            }

            // -----------------------------------------------------------------------------
            // Run SystemExecutionPolicy::Parallel
            // -----------------------------------------------------------------------------

            if (!m_pImpl->runningParallelSystems.empty())
            {
                JobFence parallelLayerFence{ &scheduler, JobPriority::High };

                for (auto* runningSystem : m_pImpl->runningParallelSystems)
                {
                    runningSystem->runAsync(world, frameIndex, elapsedTime, deltaTime, scheduler, parallelLayerFence);
                }

                parallelLayerFence.wait();
            }

            // -----------------------------------------------------------------------------
            // Sync
            // -----------------------------------------------------------------------------

            world.processCommandBuffers(group);
        }
    }

    SystemInfoGraph SystemManager::buildInfoGraph() const noexcept
    {
        SystemInfoGraph info;

        for (auto i = 0; i < m_pImpl->schedules.size(); ++i)
        {
            auto group = static_cast<SystemGroup>(i);
            auto& schedule = m_pImpl->schedules[i];
            auto& dag = schedule.getNodeGraph();
            auto& layers = dag.getLayers();

            for (auto j = 0; j < layers.size(); ++j)
            {
                for (auto& index : layers[j])
                {
                    auto node = schedule.getNode(index);
                    info.add(node.systemId, group, j);
                }
            }
        }

        return info;
    }
}