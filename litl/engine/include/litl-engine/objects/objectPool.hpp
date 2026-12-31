#ifndef LITL_ENGINE_OBJECT_POOLS_H__
#define LITL_ENGINE_OBJECT_POOLS_H__

#include "litl-core/api.hpp"
#include "litl-core/authority.hpp"
#include "litl-core/impl.hpp"
#include "litl-engine/objects/objectHandles.hpp"
#include "litl-engine/objects/camera.hpp"
#include "litl-engine/objects/gpuBuffer.hpp"
#include "litl-engine/objects/material/material.hpp"
#include "litl-engine/objects/material/materialBindings.hpp"
#include "litl-engine/objects/mesh.hpp"
#include "litl-engine/objects/renderTexture.hpp"
#include "litl-engine/objects/shader.hpp"
#include "litl-engine/objects/text.hpp"
#include "litl-engine/objects/texture.hpp"

namespace litl
{
    class Engine;
    class ServiceProvider;
    class AssetManager;
    class CameraManager;

    class ObjectPool
    {
    public:

        LITL_API ObjectPool();
        LITL_API ~ObjectPool();

        ObjectPool(ObjectPool const&) = delete;
        ObjectPool& operator=(ObjectPool const&) = delete;

        void setup(Authority<Engine> auth, ServiceProvider& services) noexcept;
        void destroy(Authority<Engine> auth) noexcept;

        /// <summary>
        /// Creates a camera with an entity of its own. For one that can be edited and saved, add CameraSettings to an entity instead.
        /// </summary>
        [[nodiscard]] LITL_API CameraHandle createCamera(CameraDescriptor const& descriptor) noexcept;

        /// <summary>
        /// Creates a camera that is attached to an existing entity, which must have a Transform.
        /// </summary>
        [[nodiscard]] CameraHandle createCamera(Authority<CameraManager> auth, CameraDescriptor const& descriptor, Entity entity) noexcept;

        [[nodiscard]] LITL_API Camera* getCamera(CameraHandle handle) noexcept;
        LITL_API void getAllCameraHandles(std::vector<CameraHandle>& handles) const noexcept;

        /// <summary>
        /// Destroys the camera, along with the entity and render texture that it created itself. Only call this on the main thread, while no systems are running.
        /// </summary>
        LITL_API void destroyCamera(CameraHandle handle) noexcept;

        [[nodiscard]] LITL_API GpuBufferHandle createGpuBuffer(GpuBufferDescriptor const& descriptor) noexcept;
        [[nodiscard]] LITL_API GpuBuffer* getGpuBuffer(GpuBufferHandle handle) noexcept;
        LITL_API void getAllGpuBufferHandles(std::vector<GpuBufferHandle>& handles) const noexcept;
        LITL_API void destroyGpuBuffer(GpuBufferHandle handle) noexcept;
        LITL_API void deferDestroyGpuBuffer(GpuBufferHandle handle) noexcept;

        [[nodiscard]] MaterialHandle reserveMaterial(Authority<AssetManager> auth, ObjectDescriptor const& descriptor) noexcept;
        [[nodiscard]] LITL_API MaterialHandle createMaterial(MaterialDescriptor const& descriptor) noexcept;
        [[nodiscard]] LITL_API Material* getMaterial(MaterialHandle handle) noexcept;
        LITL_API void getAllMaterialHandles(std::vector<MaterialHandle>& handles) const noexcept;
        LITL_API void destroyMaterial(MaterialHandle handle) noexcept;
        LITL_API void deferDestroyMaterial(MaterialHandle handle) noexcept;

        [[nodiscard]] LITL_API MaterialBindingsHandle createMaterialBindings(MaterialBindingsDescriptor const& descriptor) noexcept;
        LITL_API MaterialBindings* getMaterialBindings(MaterialBindingsHandle handle) noexcept;
        LITL_API void getAllMaterialBindingsHandles(std::vector<MaterialBindingsHandle>& handles) noexcept;
        LITL_API void destroyMaterialBindings(MaterialBindingsHandle handle) noexcept;

        [[nodiscard]] MeshHandle reserveMesh(Authority<AssetManager> auth, ObjectDescriptor const& descriptor) noexcept;
        [[nodiscard]] LITL_API MeshHandle createMesh(MeshDescriptor const& descriptor) noexcept;
        [[nodiscard]] LITL_API Mesh* getMesh(MeshHandle handle) noexcept;
        LITL_API void getAllMeshHandles(std::vector<MeshHandle>& handles) const noexcept;
        LITL_API void destroyMesh(MeshHandle handle) noexcept;
        LITL_API void deferDestroyMesh(MeshHandle handle) noexcept;

        [[nodiscard]] LITL_API RenderTextureHandle createRenderTexture(RenderTextureDescriptor const& descriptor) noexcept;
        [[nodiscard]] LITL_API RenderTexture* getRenderTexture(RenderTextureHandle handle) noexcept;
        LITL_API void getAllRenderTextureHandles(std::vector<RenderTextureHandle>& handles) const noexcept;
        LITL_API void destroyRenderTexture(RenderTextureHandle handle) noexcept;
        LITL_API void deferDestroyRenderTexture(RenderTextureHandle handle) noexcept;

        [[nodiscard]] ShaderHandle reserveShader(Authority<AssetManager> auth, ObjectDescriptor const& descriptor) noexcept;
        [[nodiscard]] LITL_API ShaderHandle createShader(ShaderDescriptor const& descriptor) noexcept;
        [[nodiscard]] LITL_API Shader* getShader(ShaderHandle handle) noexcept;
        LITL_API void getAllShaderHandles(std::vector<ShaderHandle>& handles) const noexcept;
        LITL_API void destroyShader(ShaderHandle handle) noexcept;
        LITL_API void deferDestroyShader(ShaderHandle handle) noexcept;

        [[nodiscard]] TextHandle reserveText(Authority<AssetManager> auth) noexcept;
        [[nodiscard]] LITL_API TextHandle createText(TextDescriptor const& descriptor) noexcept;
        [[nodiscard]] LITL_API Text* getText(TextHandle handle) noexcept;
        LITL_API void getAllTextHandles(std::vector<TextHandle>& handles) const noexcept;
        LITL_API void destroyText(TextHandle handle) noexcept;
        LITL_API void deferDestroyText(TextHandle handle) noexcept;

        [[nodiscard]] TextureHandle reserveTexture(Authority<AssetManager> auth, ObjectDescriptor const& descriptor) noexcept;
        [[nodiscard]] LITL_API TextureHandle createTexture(TextureDescriptor const& descriptor) noexcept;
        [[nodiscard]] LITL_API Texture* getTexture(TextureHandle handle) noexcept;
        LITL_API void getAllTextureHandles(std::vector<TextureHandle>& handles) const noexcept;
        LITL_API void destroyTexture(TextureHandle handle) noexcept;
        LITL_API void deferDestroyTexture(TextureHandle handle) noexcept;

    private:

        struct Impl;
        ImplPtr<Impl, 768> m_impl;
    };
}

#endif