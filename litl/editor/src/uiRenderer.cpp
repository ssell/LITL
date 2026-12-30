#include "uiRenderer.hpp"

#include <algorithm>
#include <cstddef>
#include <format>

#include <imgui.h>

#include "litl-core/containers/common.hpp"
#include "litl-core/logging/logging.hpp"
#include "litl-core/services/serviceProvider.hpp"
#include "litl-engine/assets/assetManager.hpp"
#include "litl-engine/objects/objectPool.hpp"
#include "litl-engine/render/renderManager.hpp"
#include "litl-renderer/renderer.hpp"
#include "litl-renderer/utility.hpp"

namespace litl::editor
{
    namespace
    {
        // Must match UiPushConstants in editorUi.slang
        struct UiPushConstants
        {
            float scaleX{ 0.0f };               // Pixels to clip space
            float scaleY{ 0.0f };
            uint32_t textureIndex{ 0u };        // Packed with the sampler
            uint32_t convertToLinear{ 0u };
        };

        static_assert(sizeof(UiPushConstants) == 16u);
        static_assert(sizeof(ImDrawVert) == 20u);
        static_assert(sizeof(ImDrawIdx) == sizeof(uint16_t));

        constexpr uint32_t InitialVertexCount = 4096u;
        constexpr uint32_t InitialIndexCount = 8192u;

        /// <summary>
        /// An ImTextureID is what a shader needs to sample the texture: its slot in the global texture table, and the sampler.
        /// </summary>
        [[nodiscard]] ImTextureID toImTextureID(uint32_t textureTableIndex) noexcept
        {
            return packTextureSlotSamplerIndex(textureTableIndex, static_cast<uint32_t>(SamplerPredefines::LinearClampNoMip));
        }

        /// <summary>
        /// The clip rectangle in whole pixels, limited to the window. Returns false if nothing is left.
        /// </summary>
        [[nodiscard]] bool createScissorCommand(ImVec4 const& clipRect, ImVec2 const& origin, SwapChainDimensions const& swapchain, SetScissorCommand& command) noexcept
        {
            const float width = static_cast<float>(swapchain.width);
            const float height = static_cast<float>(swapchain.height);

            const float left = static_cast<float>(static_cast<int32_t>(std::clamp(clipRect.x - origin.x, 0.0f, width)));
            const float top = static_cast<float>(static_cast<int32_t>(std::clamp(clipRect.y - origin.y, 0.0f, height)));
            const float right = static_cast<float>(static_cast<int32_t>(std::clamp(clipRect.z - origin.x, 0.0f, width)));
            const float bottom = static_cast<float>(static_cast<int32_t>(std::clamp(clipRect.w - origin.y, 0.0f, height)));

            if ((right <= left) || (bottom <= top))
            {
                return false;
            }

            // The renderer multiplies these with the size of the window and rounds down. Without the extra half, 101 pixels could become 100.
            command.region.offset = vec2{ (left + 0.5f) / width, (top + 0.5f) / height };
            command.region.extents = vec2{ ((right - left) + 0.5f) / width, ((bottom - top) + 0.5f) / height };

            return true;
        }
    }

    void UiRenderer::setup(ServiceProvider& services, RenderManager& renderManager, ObjectPool& objectPool) noexcept
    {
        m_pRenderer = renderManager.getRenderer();
        m_pObjectPool = &objectPool;
        m_pAssetManager = services.get<AssetManager>().get();
        m_shaderAssetHandle = m_pAssetManager->getShaderHandle("litl/shaders/editorUi");

        if (!m_shaderAssetHandle.isValid())
        {
            logError("The editor could not find the shader asset 'litl/shaders/editorUi'. The UI will not be drawn.");
        }

        m_vertexBufferHandle = objectPool.createGpuBuffer(GpuBufferDescriptor{
            .objectInfo = ObjectDescriptor{ .name = "LITL_EDITOR_Buffer_UiVertices" },
            .type = BufferTypeFlagBits::VertexBuffer,
            .memoryUsage = BufferMemoryUsage::PersistentMap,
            .bufferStrategy = GpuBufferingStrategy::Frame,
            .bytes = sizeof(ImDrawVert) * InitialVertexCount,
            .itemBytes = sizeof(ImDrawVert),
            .canResize = true
        });

        m_indexBufferHandle = objectPool.createGpuBuffer(GpuBufferDescriptor{
            .objectInfo = ObjectDescriptor{ .name = "LITL_EDITOR_Buffer_UiIndices" },
            .type = BufferTypeFlagBits::IndexBuffer,
            .memoryUsage = BufferMemoryUsage::PersistentMap,
            .bufferStrategy = GpuBufferingStrategy::Frame,
            .bytes = sizeof(ImDrawIdx) * InitialIndexCount,
            .itemBytes = sizeof(ImDrawIdx),
            .canResize = true
        });

        ImGui::GetIO().BackendRendererName = "litl-renderer";
        ImGui::GetIO().BackendFlags |= (ImGuiBackendFlags_RendererHasVtxOffset | ImGuiBackendFlags_RendererHasTextures);

        // Every draw sets all of its state, so there is nothing to reset.
        ImGui::GetPlatformIO().DrawCallback_ResetRenderState = [](ImDrawList const*, ImDrawCmd const*) {};
    }

    void UiRenderer::destroy() noexcept
    {
        for (ImTextureData* texture : ImGui::GetPlatformIO().Textures)
        {
            texture->SetTexID(ImTextureID_Invalid);
            texture->SetStatus(ImTextureStatus_Destroyed);
        }

        m_textures.clear();
        m_retiredTextures.clear();
    }

    void UiRenderer::updateTextures() noexcept
    {
        for (ImTextureData* texture : ImGui::GetPlatformIO().Textures)
        {
            switch (texture->Status)
            {
            case ImTextureStatus_WantCreate:
                createTexture(*texture);
                break;

            case ImTextureStatus_WantUpdates:
                // Replaced instead of written to, as the GPU may still draw an earlier frame with it. This only happens when a letter is first used.
                retireTexture(*texture);
                createTexture(*texture);
                break;

            case ImTextureStatus_WantDestroy:
                retireTexture(*texture);
                texture->SetTexID(ImTextureID_Invalid);
                texture->SetStatus(ImTextureStatus_Destroyed);
                break;

            default:
                break;
            }
        }
    }

    void UiRenderer::createTexture(ImTextureData& source) noexcept
    {
        IM_ASSERT(source.Format == ImTextureFormat_RGBA32);

        // Not an sRGB format, as the shader converts the color once it is multiplied with that of the vertex.
        const TextureHandle handle = m_pObjectPool->createTexture(TextureDescriptor{
            .objectInfo = ObjectDescriptor{ .name = std::format("LITL_EDITOR_Texture_Ui_{}", m_textureCounter++) },
            .textureInfo = TextureResourceDescriptor{
                .width = static_cast<uint32_t>(source.Width),
                .height = static_cast<uint32_t>(source.Height),
                .format = DataFormat::RGBA8_UNorm,
                .residesInTextureTable = true
            },
            .persistOnCpu = false
        });

        Texture* texture = m_pObjectPool->getTexture(handle);

        if (texture != nullptr)
        {
            m_textures.push_back(UiTexture{ .source = &source, .handle = handle });
        }

        const auto pixels = generic_as_byte_span(source.GetPixels(), static_cast<size_t>(source.GetSizeInBytes()));

        if ((texture != nullptr) && texture->setPixelBytes(pixels) && texture->apply(std::nullopt))
        {
            source.SetTexID(toImTextureID(texture->getTextureTableIndex()));
        }
        else
        {
            logError("Failed to create a ", source.Width, "x", source.Height, " texture for the UI.");
            source.SetTexID(toImTextureID(static_cast<uint32_t>(TextureTableReservedIndices::Pink)));
        }

        source.SetStatus(ImTextureStatus_OK);
    }

    void UiRenderer::retireTexture(ImTextureData const& source) noexcept
    {
        const auto entry = std::ranges::find(m_textures, &source, &UiTexture::source);

        if (entry != m_textures.end())
        {
            m_retiredTextures.push_back(entry->handle);
            m_textures.erase(entry);
        }
    }

    void UiRenderer::destroyRetiredTextures() noexcept
    {
        for (const TextureHandle handle : m_retiredTextures)
        {
            m_pObjectPool->destroyTexture(handle);
        }

        m_retiredTextures.clear();
    }

    void UiRenderer::draw(RenderPassContext const& context) noexcept
    {
        // Only while a frame is being rendered. The renderer then keeps them until the earlier frames that use them are done.
        destroyRetiredTextures();

        const ImDrawData* drawData = ImGui::GetDrawData();

        if ((drawData == nullptr) || (drawData->TotalIdxCount == 0) || !ensurePipelineExists())
        {
            return;
        }

        const CommandBufferHandle commandBuffer = context.commandBufferHandle;
        const SwapChainDimensions swapchain = m_pRenderer->getSwapchainDimensions();

        uploadGeometry(*drawData, commandBuffer);

        if (!m_vertexBuffer.isValid() || !m_indexBuffer.isValid())
        {
            return;
        }

        if (!m_pRenderer->cmdBeginRender(commandBuffer, BeginRenderCommand{ .colorAttachments = { ColorAttachmentDescriptor{ .loadOp = LoadOperationType::Load } } }))
        {
            return;
        }

        m_pRenderer->cmdBindGraphicsPipeline(commandBuffer, m_graphicsPipelineHandle);
        m_pRenderer->cmdBindVertexBuffer(commandBuffer, m_vertexBuffer);
        m_pRenderer->cmdBindIndexBuffer(commandBuffer, m_indexBuffer, IndexType::Uint16);

        // From the size of the swapchain and not that of the UI. They differ for a frame when the window is resized, which should not stretch the UI.
        UiPushConstants pushConstants{
            .scaleX = 2.0f / static_cast<float>(swapchain.width),
            .scaleY = 2.0f / static_cast<float>(swapchain.height),
            .convertToLinear = dataFormatIsSRGB(m_pRenderer->getSwapchainImageFormat())
        };

        const SetViewportCommand viewport{ .region = rect2D{ .offset = { 0.0f, 0.0f }, .extents = { 1.0f, 1.0f } } };

        // All lists share the two buffers.
        uint32_t firstIndex = 0u;
        int32_t firstVertex = 0;

        for (const ImDrawList* drawList : drawData->CmdLists)
        {
            for (const ImDrawCmd& drawCommand : drawList->CmdBuffer)
            {
                if (drawCommand.UserCallback != nullptr)
                {
                    drawCommand.UserCallback(drawList, &drawCommand);
                    continue;
                }

                SetScissorCommand scissor{};

                if ((drawCommand.ElemCount == 0u) || !createScissorCommand(drawCommand.ClipRect, drawData->DisplayPos, swapchain, scissor))
                {
                    continue;
                }

                pushConstants.textureIndex = static_cast<uint32_t>(drawCommand.GetTexID());

                m_pRenderer->cmdSetViewportAndScissor(commandBuffer, SetViewportAndScissorCommand{ .setViewport = viewport, .setScissor = scissor });
                m_pRenderer->cmdPushConstants(commandBuffer, ShaderStage::All, generic_as_byte_span(&pushConstants, sizeof(UiPushConstants)), PipelineBindType::Graphics);
                m_pRenderer->cmdDrawIndexed(
                    commandBuffer,
                    drawCommand.ElemCount,
                    1u,
                    firstIndex + drawCommand.IdxOffset,
                    firstVertex + static_cast<int32_t>(drawCommand.VtxOffset),
                    0u);
            }

            firstIndex += static_cast<uint32_t>(drawList->IdxBuffer.Size);
            firstVertex += drawList->VtxBuffer.Size;
        }

        m_pRenderer->cmdEndRender(commandBuffer);
    }

    void UiRenderer::uploadGeometry(ImDrawData const& drawData, CommandBufferHandle commandBuffer) noexcept
    {
        m_uploadScratch.clear();

        for (const ImDrawList* drawList : drawData.CmdLists)
        {
            const auto bytes = generic_as_byte_span(drawList->VtxBuffer.Data, static_cast<size_t>(drawList->VtxBuffer.size_in_bytes()));
            m_uploadScratch.insert(m_uploadScratch.end(), bytes.begin(), bytes.end());
        }

        m_vertexBuffer = uploadBuffer(m_vertexBufferHandle, m_uploadScratch, static_cast<uint32_t>(drawData.TotalVtxCount), commandBuffer);
        m_uploadScratch.clear();

        for (const ImDrawList* drawList : drawData.CmdLists)
        {
            const auto bytes = generic_as_byte_span(drawList->IdxBuffer.Data, static_cast<size_t>(drawList->IdxBuffer.size_in_bytes()));
            m_uploadScratch.insert(m_uploadScratch.end(), bytes.begin(), bytes.end());
        }

        m_indexBuffer = uploadBuffer(m_indexBufferHandle, m_uploadScratch, static_cast<uint32_t>(drawData.TotalIdxCount), commandBuffer);
    }

    BufferHandle UiRenderer::uploadBuffer(GpuBufferHandle handle, std::span<std::byte const> bytes, uint32_t itemCount, CommandBufferHandle commandBuffer) noexcept
    {
        GpuBuffer* buffer = m_pObjectPool->getGpuBuffer(handle);

        if (buffer == nullptr)
        {
            return {};
        }

        buffer->swapBuffers(m_pRenderer->getFrameData().frameInFlightIndex);

        if ((buffer->getItemCapacity() < itemCount) && !buffer->resizeItems(itemCount, 2u, false, true))
        {
            logError("Failed to resize the buffer '", buffer->getDescriptor().objectInfo.name, "' to ", itemCount, " items.");
            return {};
        }

        buffer->setDataImmediate(bytes, commandBuffer);

        return buffer->getBufferHandle();
    }

    bool UiRenderer::ensurePipelineExists() noexcept
    {
        if (m_graphicsPipelineHandle.isValid())
        {
            return true;
        }

        const ShaderAsset* shaderAsset = m_pAssetManager->getShader(m_shaderAssetHandle);

        if ((shaderAsset == nullptr) || (shaderAsset->shader == nullptr))
        {
            return false;
        }

        const ShaderModuleHandle shaderModuleHandle = shaderAsset->shader->getShaderModuleHandle();

        if (!shaderModuleHandle.isValid())
        {
            return false;           // Still loading ...
        }

        VertexInputState vertexInput{};
        vertexInput.addBinding(VertexBinding{ .binding = 0u, .stride = sizeof(ImDrawVert), .rate = VertexInputRate::PerVertex });
        vertexInput.addAttribute(VertexAttribute{ .location = 0u, .binding = 0u, .format = DataFormat::RG32_SFloat, .offset = offsetof(ImDrawVert, pos) });
        vertexInput.addAttribute(VertexAttribute{ .location = 1u, .binding = 0u, .format = DataFormat::RG32_SFloat, .offset = offsetof(ImDrawVert, uv) });
        vertexInput.addAttribute(VertexAttribute{ .location = 2u, .binding = 0u, .format = DataFormat::RGBA8_UNorm, .offset = offsetof(ImDrawVert, col) });

        m_graphicsPipelineHandle = m_pRenderer->createGraphicsPipeline(GraphicsPipelineDescriptor{
            .vertex = PipelineShaderDescriptor{
                .handle = shaderModuleHandle,
                .stage = ShaderStage::Vertex,
                .entryPoint = "vertexMain"
            },
            .fragment = PipelineShaderDescriptor{
                .handle = shaderModuleHandle,
                .stage = ShaderStage::Fragment,
                .entryPoint = "fragmentMain"
            },
            .renderTargets = RenderTargetFormats{
                .colorAttachments = { m_pRenderer->getSwapchainImageFormat() },
                .colorAttachmentCount = 1u
            },
            .vertexInput = vertexInput,
            .rasterization = RasterizationState{
                .cullMode = CullMode::None
            },
            .depthStencil = DepthStencilState{
                .depthState = DepthState{
                    .depthTestEnabled = false,
                    .depthWriteEnabled = false
                }
            },
            .colorBlend = ColorBlendState::alphaBlend()
        });

        return m_graphicsPipelineHandle.isValid();
    }
}
