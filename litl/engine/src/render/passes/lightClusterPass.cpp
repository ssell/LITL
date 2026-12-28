#include "litl-engine/render/passes/lightClusterPass.hpp"

#include <algorithm>
#include <cstddef>

#include "litl-core/logging/logging.hpp"
#include "litl-engine/lights/lightClusters.hpp"
#include "litl-engine/objects/objectPool.hpp"
#include "litl-renderer/renderer.hpp"

namespace litl
{
    namespace
    {
        // Must match LightClusterArgs in lightClusters.slang
        struct LightClusterArgs
        {
            uint64_t lightDataAddr{ 0ull };
        };

        static_assert(offsetof(ComputePushConstants<LightClusterArgs>, perPassArgs) == 16u);
    }

    LightClusterPass::LightClusterPass() noexcept
        : ComputePass("litl/shaders/lightClusters", "computeMain", CameraFeatureFlagBits::None)
    {

    }

    void LightClusterPass::assignClusters(std::span<RenderView> views, uint32_t pointLightCount) noexcept
    {
        const auto isCamera = [](RenderView const& view) noexcept { return view.type == RenderViewType::Camera; };
        const auto viewCount = static_cast<uint32_t>(std::ranges::count_if(views, isCamera));

        if ((pointLightCount == 0u) || (viewCount == 0u) || !ensurePipelineExists())
        {
            return;
        }

        uint64_t address = acquireBuffer(viewCount);

        if (address == 0ull)
        {
            return;
        }

        for (auto& view : views)
        {
            if (isCamera(view))
            {
                view.lightClustersAddr = address;
                address += LightClusters::Bytes;
            }
        }
    }

    uint64_t LightClusterPass::acquireBuffer(uint32_t viewCount) noexcept
    {
        if (!m_clusterBuffer.isValid())
        {
            m_clusterBuffer = m_pObjectPool->createGpuBuffer(GpuBufferDescriptor{
                .objectInfo = ObjectDescriptor{ .name = "LITL_INTERNAL_Buffer_LightClusters" },
                .type = BufferTypeFlagBits::BufferDeviceAddress,
                .memoryUsage = BufferMemoryUsage::GpuOnly,
                .bufferStrategy = GpuBufferingStrategy::Single,
                .bytes = LightClusters::Bytes * viewCount,
                .itemBytes = static_cast<uint32_t>(LightClusters::Bytes),
                .canResize = true
            });
        }

        GpuBuffer* buffer = m_pObjectPool->getGpuBuffer(m_clusterBuffer);

        if (buffer == nullptr)
        {
            return 0ull;
        }

        if ((buffer->getItemCapacity() < viewCount) && !buffer->resizeItems(viewCount, 1u, false, true))
        {
            logError("Failed to resize the light cluster buffer for ", viewCount, " views.");
            return 0ull;
        }

        return buffer->getBufferDeviceAddress().value_or(0ull);
    }

    void LightClusterPass::process(RenderPassContext const& context) noexcept
    {
        const GpuBuffer* buffer = m_pObjectPool->getGpuBuffer(m_clusterBuffer);

        if ((buffer == nullptr) || std::ranges::none_of(context.renderViews, [this](RenderView const& view) noexcept { return wantsView(view); }))
        {
            return;
        }

        constexpr PipelineStageFlag shadingStages = PipelineStageFlagBits::ComputeShader | PipelineStageFlagBits::FragmentShader;

        // The previous frame may still be shading with the clusters that are about to be overwritten.
        m_pRenderer->cmdBufferBarrier(context.commandBufferHandle, BufferBarrierCommand{
            .buffer = buffer->getBufferHandle(),
            .sourceAccess = ImageAccessFlagBits::ShaderStorageWrite,
            .destAccess = ImageAccessFlagBits::ShaderStorageWrite,
            .sourceStage = shadingStages,
            .destStage = PipelineStageFlagBits::ComputeShader
        });

        ComputePass::process(context);

        m_pRenderer->cmdBufferBarrier(context.commandBufferHandle, BufferBarrierCommand{
            .buffer = buffer->getBufferHandle(),
            .sourceAccess = ImageAccessFlagBits::ShaderStorageWrite,
            .destAccess = ImageAccessFlagBits::ShaderStorageRead,
            .sourceStage = PipelineStageFlagBits::ComputeShader,
            .destStage = shadingStages
        });
    }

    bool LightClusterPass::wantsView(RenderView const& view) const noexcept
    {
        return view.lightClustersAddr != 0ull;
    }

    std::span<PassResourceUse const> LightClusterPass::declareResources([[maybe_unused]] RenderView const& view) noexcept
    {
        return {};          // No textures. The barriers of the buffer are in process.
    }

    void LightClusterPass::recordView(CommandBufferHandle commandBuffer, RenderView const& view, RenderPassContext const& context) noexcept
    {
        const bool ready = pushConstants(commandBuffer, ComputePushConstants<LightClusterArgs>{
            .perFrameDataAddr = context.pushConstants.perFrameDataAddr,
            .perPassDataAddr = view.perPassDataAddr,
            .perPassArgs = LightClusterArgs{ .lightDataAddr = context.pushConstants.lightDataAddr }
        });

        if (ready)
        {
            dispatch2D(commandBuffer, LightClusters::Count, 1u);
        }
    }
}
