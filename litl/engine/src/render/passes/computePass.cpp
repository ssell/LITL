#include "litl-engine/render/passes/computePass.hpp"

#include "litl-core/assert.hpp"
#include "litl-core/logging/logging.hpp"
#include "litl-core/services/serviceProvider.hpp"
#include "litl-engine/assets/assetManager.hpp"
#include "litl-engine/objects/objectPool.hpp"
#include "litl-engine/render/renderManager.hpp"
#include "litl-engine/render/resourceStateTracker.hpp"
#include "litl-renderer/reflection.hpp"
#include "litl-renderer/renderer.hpp"

namespace litl
{
    namespace
    {
        [[nodiscard]] constexpr uint32_t divideRoundUp(uint32_t value, uint32_t divisor) noexcept
        {
            return (value + divisor - 1u) / divisor;
        }
    }

    ComputePass::ComputePass(std::string_view shaderPath, std::string_view entryPoint, CameraFeatureFlag requiredFeatures) noexcept
        : m_shaderPath(shaderPath), m_entryPoint(entryPoint), m_requiredFeatures(requiredFeatures)
    {

    }

    void ComputePass::setup(ServiceProvider& services, RenderManager& renderManager, ObjectPool& objectPool) noexcept
    {
        m_pRenderer = renderManager.getRenderer();
        m_pObjectPool = &objectPool;
        m_pAssetManager = services.get<AssetManager>().get();

        LITL_FATAL_ASSERT_MSG(m_pRenderer != nullptr, "Failed to inject Renderer into ComputePass");
        LITL_FATAL_ASSERT_MSG(m_pAssetManager != nullptr, "Failed to inject AssetManager into ComputePass");

        m_shaderAssetHandle = m_pAssetManager->getShaderHandle(m_shaderPath);

        if (!m_shaderAssetHandle.isValid())
        {
            logError("ComputePass provided invalid shader asset path of '", m_shaderPath, "'");
        }
    }

    void ComputePass::destroy() noexcept
    {
        if (m_pipeline.isValid())
        {
            m_pRenderer->destroyComputePipeline(m_pipeline);
            m_pipeline = {};
        }
    }

    void ComputePass::process(RenderPassContext const& context) noexcept
    {
        LITL_ASSERT_MSG(context.resourceStateTracker != nullptr, "ComputePass requires a ResourceStateTracker in the RenderPassContext", );

        if (!ensurePipelineExists())
        {
            return;     // The shader may still be loading or has failed to load. Skip.
        }

        for (const auto& view : context.renderViews)
        {
            if (!wantsView(view))
            {
                continue;
            }

            issueBarriers(context, declareResources(view));

            // Re-bind per view: a derived pas may bind other pipelines inside recordView.
            // This is cheap because cmdBindComputePipeline early-outs when the handle is already bound.
            m_pRenderer->cmdBindComputePipeline(context.commandBufferHandle, m_pipeline);
            
            recordView(context.commandBufferHandle, view, context);
        }
    }

    bool ComputePass::wantsView(RenderView const& view) const noexcept
    {
        // Default implementation that accept all targets that have the required features. Child passes may implement their own filter.
        return (view.type == RenderViewType::Camera) &&
               (view.targets != nullptr) &&
               ((view.targets->features & m_requiredFeatures) == m_requiredFeatures);
    }

    void ComputePass::issueBarriers(RenderPassContext const& context, std::span<PassResourceUse const> uses) noexcept
    {
        // The tracker diffs the declared use against the last known state of each mip.
        m_barrierScratch.clear();
        context.resourceStateTracker->require(PipelineBindType::Compute, uses, m_barrierScratch);

        if (!m_barrierScratch.empty())
        {
            m_pRenderer->cmdPipelineBarriers(context.commandBufferHandle, m_barrierScratch);
        }
    }

    void ComputePass::dispatch2D(CommandBufferHandle commandBuffer, uint32_t width, uint32_t height) const noexcept
    {
        if ((width == 0u) || (height == 0u))
        {
            return;
        }

        m_pRenderer->cmdDispatch(commandBuffer, divideRoundUp(width, m_groupSizeX), divideRoundUp(height, m_groupSizeY), 1u);
    }

    bool ComputePass::bindTexture(CommandBufferHandle commandBuffer, TextureResourceHandle texture, StringId shaderName, TextureBindingView view) const noexcept
    {
        const RendererResult result = m_pRenderer->cmdBindTexture(commandBuffer, texture, shaderName, view, PipelineBindType::Compute);

        if (result != RendererResult::Success)
        {
            logError("ComputePass '", m_shaderPath, "' failed to bind a texture (RendererResult ", static_cast<uint32_t>(result), "). Does the name match the shader declaration?");
            return false;
        }

        return true;
    }

    bool ComputePass::pushConstantBytes(CommandBufferHandle commandBuffer, std::span<std::byte const> data) const noexcept
    {
        const RendererResult result = m_pRenderer->cmdPushConstants(commandBuffer, ShaderStage::All, data, PipelineBindType::Compute);

        if (result != RendererResult::Success)
        {
            logError("ComputePass '", m_shaderPath, "' failed to push constants (RendererResult ", static_cast<uint32_t>(result), ")");
            return false;
        }

        return true;
    }

    TextureResourceHandle ComputePass::resolveTextureResource(TextureHandle handle) const noexcept
    {
        Texture const* texture = m_pObjectPool->getTexture(handle);
        return (texture != nullptr) ? texture->getTextureResourceHandle() : TextureResourceHandle{};
    }

    bool ComputePass::ensurePipelineExists() noexcept
    {
        if (m_pipeline.isValid())
        {
            return true;
        }

        auto* shaderAsset = (m_pAssetManager != nullptr) ? m_pAssetManager->getShader(m_shaderAssetHandle) : nullptr;

        if ((shaderAsset == nullptr) || (shaderAsset->shader == nullptr))
        {
            return false;
        }

        const auto shaderModuleHandle = shaderAsset->shader->getShaderModuleHandle();

        if (!shaderModuleHandle.isValid())
        {
            return false;       // Still loading ...
        }

        // Group size comes from the shader's [numthreads], so C++ can't drift from it.
        ShaderReflection const* reflection = m_pRenderer->getShaderReflection(shaderModuleHandle);

        if (reflection == nullptr)
        {
            return false;
        }

        EntryPointReflection const* entry = nullptr;

        for (auto const& candidate : reflection->entryPoints)
        {
            if ((candidate.stage == ShaderStage::Compute) && (candidate.entryPoint == m_entryPoint))
            {
                entry = &candidate;
                break;
            }
        }

        if ((entry == nullptr) || !entry->computeInfo.has_value())
        {
            logError("ComputePass: no compute entry point '", m_entryPoint, "' in ", m_shaderPath);
            return false;
        }

        LITL_ASSERT_MSG(entry->computeInfo->localSizeZ == 1u, "dispatch2D assumes a 2D [numthreads]", false);

        const ComputePipelineDescriptor descriptor{
            .compute = PipelineShaderDescriptor{
                .handle = shaderModuleHandle,
                .stage = ShaderStage::Compute,
                .entryPoint = std::string{ m_entryPoint }
            }
        };

        m_pipeline = m_pRenderer->createComputePipeline(descriptor);

        if (m_pipeline.isValid())
        {
            m_groupSizeX = entry->computeInfo->localSizeX;
            m_groupSizeY = entry->computeInfo->localSizeY;
        }

        return m_pipeline.isValid();
    }
}