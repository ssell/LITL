#include <array>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "litl-core/assert.hpp"
#include "litl-core/job/perJobVector.hpp"
#include "litl-core/logging/logging.hpp"
#include "litl-core/services/serviceProvider.hpp"
#include "litl-ecs/world.hpp"
#include "litl-engine/engine.hpp"
#include "litl-engine/engineCallbacks.hpp"
#include "litl-engine/lights/lightManager.hpp"
#include "litl-engine/lights/lightData.hpp"
#include "litl-engine/lights/directional/directionalLight.hpp"
#include "litl-engine/lights/directional/directionalLightSystem.hpp"
#include "litl-engine/lights/point/pointLight.hpp"
#include "litl-engine/lights/point/pointLightSystem.hpp"
#include "litl-engine/lights/shadows/shadowManager.hpp"
#include "litl-engine/objects/objectPool.hpp"
#include "litl-engine/scene/sceneView.hpp"

namespace litl
{
    namespace
    {
        enum class LightCommandType
        {
            Unknown = 0u,
            MarkDirectionalActive = 1u,
            MarkPointActive = 2u
        };

        struct MarkDirectionalActiveCommand
        {
            Entity entity{};
            DirectionalLight light{};
        };

        struct MarkPointActiveCommand
        {
            Entity entity{};
            PointLight light{};
        };

        using LightCommandVar = std::variant<
            std::monostate,                         // LightCommandType::Unknown
            MarkDirectionalActiveCommand,           // LightCommandType::MarkDirectionalActive
            MarkPointActiveCommand                  // LightCommandType::MarkPointActive
        >;

        struct LightCommand
        {
            LightCommandType type{ LightCommandType::Unknown };
            LightCommandVar command{};
        };

        struct LightDataInfo
        {
            LightData data{};
            GpuBufferHandle handle{};
            bool dirty{ true };
            uint32_t dirtyFrames{ 0u };
        };

        struct DirectionalLightDataInfo
        {
            std::vector<DirectionalLightData> data{};
            std::vector<Entity> entities{};
            GpuBufferHandle handle{};

            void reserve(size_t count) noexcept
            {
                data.reserve(count);
                entities.reserve(count);
            }

            void clear() noexcept
            {
                data.clear();
                entities.clear();
            }
        };

        struct PointLightDataInfo
        {
            std::vector<PointLightData> data{};
            std::vector<PointShadowCandidate> shadowCandidates{};
            GpuBufferHandle handle{};
        };
    }

    struct LightManager::Impl
    {
        std::shared_ptr<ObjectPool> objectPool{ nullptr };
        std::shared_ptr<World> world{ nullptr };
        std::shared_ptr<SceneView> sceneView{ nullptr };
        std::shared_ptr<ShadowManager> shadowManager{ nullptr };

        LightDataInfo lightData{};
        DirectionalLightDataInfo directionalLightData{};
        std::vector<DirectionalLightDataEntity> directionalLightDataEntities;
        PointLightDataInfo pointLightData{};

        PerJobVector<LightCommand> commands;
        std::vector<LightCommand> commandsCopy;

        // ---------------------------------------------------------------------------------
        // Lifecycle
        // ---------------------------------------------------------------------------------

        void setup(ServiceProvider& services) noexcept
        {
            objectPool = services.get<ObjectPool>();
            world = services.get<World>();
            sceneView = services.get<SceneView>();
            shadowManager = services.get<ShadowManager>();

            LITL_FATAL_ASSERT_MSG((objectPool != nullptr), "Failed to inject ObjectPool into LightManager");
            LITL_FATAL_ASSERT_MSG((world != nullptr), "Failed to inject World into LightManager");
            LITL_FATAL_ASSERT_MSG((sceneView != nullptr), "Failed to inject SceneView into LightManager");
            LITL_FATAL_ASSERT_MSG((shadowManager != nullptr), "Failed to inject ShadowManager into LightManager");

            commands.reserve_each(32ull);
            directionalLightData.reserve(32ull);
            pointLightData.data.reserve(32ull);
        }

        void destroy() noexcept
        {
            // ... todo if needed ...
        }

        void onPreRender(uint32_t framesInFlight, uint32_t framesInFlightIndex) noexcept
        {
            directionalLightData.clear();
            directionalLightDataEntities.clear();
            pointLightData.data.clear();
            pointLightData.shadowCandidates.clear();

            processDeferredCommands();
            updateLightListBuffers(framesInFlightIndex);
            updateLightDataBuffer(framesInFlight, framesInFlightIndex);
        }

        // ---------------------------------------------------------------------------------
        // Command Processing
        // ---------------------------------------------------------------------------------

        template<typename T>
        void enqueueCommand(LightCommandType type, T command) noexcept
        {
            commands.push_back(LightCommand{
                .type = type,
                .command = command
            });
        }

        void processDeferredCommands() noexcept
        {
            commands.drain_into(commandsCopy);

            for (const auto& command : commandsCopy)
            {
                switch (command.type)
                {
                case LightCommandType::MarkDirectionalActive:
                {
                    const MarkDirectionalActiveCommand* ptr = std::get_if<MarkDirectionalActiveCommand>(&command.command);

                    if (ptr != nullptr)
                    {
                        processMarkDirectionalLightActiveCommand(*ptr);
                    }

                    break;
                }

                case LightCommandType::MarkPointActive:
                {
                    const MarkPointActiveCommand* ptr = std::get_if<MarkPointActiveCommand>(&command.command);

                    if (ptr != nullptr)
                    {
                        processMarkPointLightActiveCommand(*ptr);
                    }

                    break;
                }

                case LightCommandType::Unknown:
                default:
                    break;
                }
            }

            commandsCopy.clear();
        }

        void processMarkDirectionalLightActiveCommand(MarkDirectionalActiveCommand const& command) noexcept
        {
            if (sceneView->getGpuBufferIndex(command.entity) == constants::uint32_null_index)
            {
                // The entity was destroyed after it was marked, or is not part of the scene. It has no world matrix.
                return;
            }

            const auto light = createDirectionalLightData(command.entity, command.light, sceneView->getWorldMatrix(command.entity));

            directionalLightData.data.push_back(light.data);
            directionalLightData.entities.push_back(command.entity);
            directionalLightDataEntities.push_back(light);
        }

        void processMarkPointLightActiveCommand(MarkPointActiveCommand const& command) noexcept
        {
            if (sceneView->getGpuBufferIndex(command.entity) == constants::uint32_null_index)
            {
                // See processMarkDirectionalLightActiveCommand
                return;
            }

            if (isPointLightVisible(command.light))
            {
                const auto light = createPointLightData(command.light, sceneView->getWorldMatrix(command.entity));

                if (command.light.castsShadows)
                {
                    pointLightData.shadowCandidates.push_back(PointShadowCandidate{
                        .entity = command.entity,
                        .lightIndex = static_cast<uint32_t>(pointLightData.data.size()),
                        .positionWS = light.positionWS,
                        .range = light.range,
                        .intensity = dot(light.colorIntensity, vec3(0.2126f, 0.7152f, 0.0722f))
                    });
                }

                pointLightData.data.push_back(light);
            }
        }

        // ---------------------------------------------------------------------------------
        // Updates
        // ---------------------------------------------------------------------------------

        /// <summary>
        /// Uploads the lights of one type, and stores where they are for the shaders.
        /// </summary>
        template<typename T>
        void updateLightListBuffer(std::vector<T> const& lights, GpuBufferHandle& handle, std::string_view name, uint32_t framesInFlightIndex, uint64_t& address, uint32_t& count) noexcept
        {
            const uint64_t prevAddr = address;
            const uint32_t prevCount = count;

            address = 0ull;
            count = 0u;

            if (!lights.empty())
            {
                if (!handle.isValid())
                {
                    // Lazily create the buffer as the renderer may not be render when Setup is called.
                    handle = objectPool->createGpuBuffer(GpuBufferDescriptor{
                        .objectInfo = ObjectDescriptor{.name = std::string(name) },
                        .type = BufferTypeFlagBits::BufferDeviceAddress,
                        .memoryUsage = BufferMemoryUsage::PersistentMap,
                        .bufferStrategy = GpuBufferingStrategy::Frame,
                        .bytes = sizeof(T) * lights.size(),
                        .itemBytes = sizeof(T),
                        .canResize = true
                    });
                }

                auto* buffer = objectPool->getGpuBuffer(handle);
                LITL_FATAL_ASSERT_MSG((buffer != nullptr), "Failed to create or retrieve a light list buffer.");

                buffer->swapBuffers(framesInFlightIndex);

                if ((buffer->getItemCapacity() < lights.size()) && !buffer->resizeItems(static_cast<uint32_t>(lights.size()), 2u, false, true))
                {
                    logError("Failed to resize ", name, ". Its lights are skipped this frame.");
                }
                else
                {
                    buffer->recordChunkDataWrite(GpuBufferChunk{
                        .sourcePtr = generic_as_byte_span(lights.data(), sizeof(T) * lights.size()),
                        .offset = 0ull
                    });

                    address = buffer->getBufferDeviceAddress().value();
                    count = static_cast<uint32_t>(lights.size());
                }
            }

            if ((prevAddr != address) || (prevCount != count))
            {
                lightData.dirty = true;
            }
        }

        void updateLightListBuffers(uint32_t framesInFlightIndex) noexcept
        {
            auto& data = lightData.data;

            updateLightListBuffer(directionalLightData.data, directionalLightData.handle, "LITL_INTERNAL_Buffer_DirectionalLightData", framesInFlightIndex, data.directionalLightsAddr, data.directionalLightsCount);
            updateLightListBuffer(pointLightData.data, pointLightData.handle, "LITL_INTERNAL_Buffer_PointLightData", framesInFlightIndex, data.pointLightsAddr, data.pointLightsCount);
        }

        GpuBuffer* getLightDataBuffer() noexcept
        {
            if (!lightData.handle.isValid())
            {
                // Lazily create the buffer as the renderer may not be render when Setup is called.
                lightData.handle = objectPool->createGpuBuffer(GpuBufferDescriptor{
                    .objectInfo = ObjectDescriptor{ .name = "LITL_INTERNAL_Buffer_LightData" },
                    .type = BufferTypeFlagBits::BufferDeviceAddress,
                    .memoryUsage = BufferMemoryUsage::PersistentMap,
                    .bufferStrategy = GpuBufferingStrategy::Frame,
                    .bytes = sizeof(LightData),
                    .itemBytes = sizeof(LightData)
                });

                LITL_FATAL_ASSERT_MSG(lightData.handle.isValid(), "Failed to create Light Data buffer.");
            }

            return objectPool->getGpuBuffer(lightData.handle);
        }

        void updateLightDataBuffer(uint32_t framesInFlight, uint32_t framesInFlightIndex) noexcept
        {
            auto* lightDataBuffer = getLightDataBuffer();
            LITL_ASSERT_MSG((lightDataBuffer != nullptr), "Failed to retrieve Light Data buffer.", );

            if (lightData.dirty)
            {
                lightData.dirtyFrames = framesInFlight;
                lightData.dirty = false;
            }

            lightDataBuffer->swapBuffers(framesInFlightIndex);

            if (lightData.dirtyFrames > 0u)
            {
                lightData.dirtyFrames--;

                lightDataBuffer->recordChunkDataWrite(GpuBufferChunk{
                    .sourcePtr = generic_as_byte_span(&lightData.data, sizeof(LightData)),
                    .offset = 0ull
                });
            }
        }
    };

    LightManager::LightManager()
        : m_pImpl(std::make_unique<LightManager::Impl>())
    {

    }

    LightManager::~LightManager()
    {

    }

    void LightManager::setup(Authority<Engine> auth, ServiceProvider& services) noexcept
    {
        m_pImpl->setup(services);
    }

    void LightManager::destroy(Authority<Engine> auth) noexcept
    {
        m_pImpl->destroy();
    }

    void LightManager::onPreRender(Authority<EngineCallbacks> auth, uint32_t framesInFlight, uint32_t framesInFlightIndex) noexcept
    {
        m_pImpl->onPreRender(framesInFlight, framesInFlightIndex);
    }

    void LightManager::setAmbientColor(color rgb) noexcept
    {
        m_pImpl->lightData.data.ambientColor = rgb;
        m_pImpl->lightData.dirty = true;
    }

    void LightManager::markActive(Authority<DirectionalLightSystem> auth, Entity entity, DirectionalLight const& light) noexcept
    {
        m_pImpl->enqueueCommand(LightCommandType::MarkDirectionalActive, MarkDirectionalActiveCommand{
            .entity = entity,
            .light = light
        });
    }

    void LightManager::markActive(Authority<PointLightSystem> auth, Entity entity, PointLight const& light) noexcept
    {
        m_pImpl->enqueueCommand(LightCommandType::MarkPointActive, MarkPointActiveCommand{
            .entity = entity,
            .light = light
        });
    }

    GpuBuffer const* LightManager::getLightDataBuffer() const noexcept
    {
        return m_pImpl->getLightDataBuffer();
    }

    uint32_t LightManager::getDirectionalLightCount() const noexcept
    {
        return static_cast<uint32_t>(m_pImpl->directionalLightData.data.size());
    }

    uint32_t LightManager::getPointLightCount() const noexcept
    {
        return static_cast<uint32_t>(m_pImpl->pointLightData.data.size());
    }

    std::span<DirectionalLightDataEntity const> LightManager::getDirectionalLightData() const noexcept
    {
        return m_pImpl->directionalLightDataEntities;
    }

    std::span<PointShadowCandidate const> LightManager::getPointShadowCandidates() const noexcept
    {
        return m_pImpl->pointLightData.shadowCandidates;
    }

    void LightManager::setPointLightShadowIndex(Authority<ShadowManager> auth, uint32_t lightIndex, uint32_t shadowIndex) noexcept
    {
        auto& lights = m_pImpl->pointLightData.data;
        LITL_ASSERT_MSG((lightIndex < lights.size()), "Point light index is out of range.", );

        lights[lightIndex].shadowIndex = shadowIndex;
    }
}