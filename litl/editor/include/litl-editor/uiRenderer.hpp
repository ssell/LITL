#ifndef LITL_EDITOR_UI_RENDERER_H__
#define LITL_EDITOR_UI_RENDERER_H__

#include <cstdint>
#include <span>
#include <vector>

#include "litl-engine/assets/assetHandle.hpp"
#include "litl-engine/objects/objectHandles.hpp"
#include "litl-engine/render/renderPassContext.hpp"
#include "litl-renderer/resources/handles.hpp"

struct ImDrawData;
struct ImTextureData;

namespace litl
{
    class AssetManager;
    class ObjectPool;
    class Renderer;
    class RenderManager;
    class ServiceProvider;
}

namespace litl::editor
{
    /// <summary>
    /// The ImTextureID of a texture in the global texture table. Its values are expected to be sRGB. See Texture::getTextureTableIndex.
    /// </summary>
    [[nodiscard]] uint64_t toImGuiTextureId(uint32_t textureTableIndex) noexcept;

    /// <summary>
    /// Draws the output of ImGui onto the swapchain with the renderer of the engine.
    /// </summary>
    class UiRenderer final
    {
    public:

        /// <summary>
        /// Requires a current ImGui context.
        /// </summary>
        void setup(ServiceProvider& services, RenderManager& renderManager, ObjectPool& objectPool) noexcept;

        /// <summary>
        /// Tells ImGui that its textures are gone. The ObjectPool has already destroyed everything that was created with it.
        /// </summary>
        void destroy() noexcept;

        /// <summary>
        /// Creates and replaces the textures that ImGui asks for, which are those with the letters of its fonts.
        ///
        /// Call after ImGui::Render, and before the engine begins to render the frame. Shaders can only use textures that exist by then.
        /// </summary>
        void updateTextures() noexcept;

        void draw(RenderPassContext const& context) noexcept;

    private:

        struct UiTexture
        {
            ImTextureData* source{ nullptr };
            TextureHandle handle{};
        };

        void createTexture(ImTextureData& source) noexcept;
        void retireTexture(ImTextureData const& source) noexcept;
        void destroyRetiredTextures() noexcept;
        void uploadGeometry(ImDrawData const& drawData, CommandBufferHandle commandBuffer) noexcept;
        [[nodiscard]] BufferHandle uploadBuffer(GpuBufferHandle handle, std::span<std::byte const> bytes, uint32_t itemCount, CommandBufferHandle commandBuffer) noexcept;
        [[nodiscard]] bool ensurePipelineExists() noexcept;

        Renderer const* m_pRenderer{ nullptr };
        ObjectPool* m_pObjectPool{ nullptr };
        AssetManager* m_pAssetManager{ nullptr };
        ShaderAssetHandle m_shaderAssetHandle{};
        GraphicsPipelineHandle m_graphicsPipelineHandle{};
        GpuBufferHandle m_vertexBufferHandle{};
        GpuBufferHandle m_indexBufferHandle{};
        BufferHandle m_vertexBuffer{};              // Of the current frame
        BufferHandle m_indexBuffer{};
        std::vector<std::byte> m_uploadScratch;
        std::vector<UiTexture> m_textures;
        std::vector<TextureHandle> m_retiredTextures;
        uint32_t m_textureCounter{ 0u };
    };
}

#endif
