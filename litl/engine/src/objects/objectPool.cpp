#include <memory>

#include "litl-core/assert.hpp"
#include "litl-core/services/serviceProvider.hpp"
#include "litl-ecs/world.hpp"
#include "litl-engine/assets/assetManager.hpp"
#include "litl-engine/objects/objectPool.hpp"
#include "litl-engine/objects/material/material.hpp"
#include "litl-engine/objects/texture.hpp"
#include "litl-engine/render/renderManager.hpp"
#include "litl-engine/scene/sceneView.hpp"
#include "litl-engine/assets/assetManager.hpp"

namespace litl
{
    struct ObjectPool::Impl
    {
        std::shared_ptr<RenderManager> renderManager;
        std::shared_ptr<World> world;
        std::shared_ptr<SceneView> sceneView;
        std::shared_ptr<AssetManager> assetManager;

        HandlePool<Camera, CameraHandleTag> cameraPool;
        HandlePool<GpuBuffer, GpuBufferHandleTag> gpuBufferPool;
        HandlePool<Material, MaterialHandleTag> materialPool;
        HandlePool<MaterialBindings, MaterialBindingsHandleTag> materialBindingsPool;
        HandlePool<Mesh, MeshHandleTag> meshPool;
        HandlePool<RenderTexture, RenderTextureHandleTag> renderTexturePool;
        HandlePool<Shader, ShaderHandleTag> shaderPool;
        HandlePool<Text, TextHandleTag> textPool;
        HandlePool<Texture, TextureHandleTag> texturePool;

        [[nodiscard]] CameraHandle createCamera(ObjectPool& objectPool, CameraDescriptor const& descriptor, Entity entity) noexcept
        {
            Camera camera{};

            const auto handle = cameraPool.create(camera);
            cameraPool.get(handle)->create({}, descriptor, objectPool, *world, *sceneView, handle, entity);

            return handle;
        }
    };

    ObjectPool::ObjectPool()
    {

    }

    ObjectPool::~ObjectPool()
    {
        // ... Required since the ServiceProvider stores this in a std::shared_ptr ...
    }

    void ObjectPool::setup(Authority<Engine> auth, ServiceProvider& services) noexcept
    {
        m_impl->renderManager = services.get<RenderManager>();
        m_impl->world = services.get<World>();
        m_impl->sceneView = services.get<SceneView>();
        m_impl->assetManager = services.get<AssetManager>();

        LITL_FATAL_ASSERT_MSG((m_impl->renderManager != nullptr), "Failed to inject RenderManager to ObjectPool");
        LITL_FATAL_ASSERT_MSG((m_impl->world != nullptr), "Failed to inject World to ObjectPool");
        LITL_FATAL_ASSERT_MSG((m_impl->sceneView != nullptr), "Failed to inject SceneView to ObjectPool");
        LITL_FATAL_ASSERT_MSG((m_impl->assetManager != nullptr), "Failed to inject AssetManager to ObjectPool");
    }

    void ObjectPool::destroy(Authority<Engine> auth) noexcept
    {
        logInfo("Destroying ObjectPool ...");

        // ---- Text

        std::vector<TextHandle> textHandles;
        getAllTextHandles(textHandles);

        logTrace("... destroying ", textHandles.size(), " Text handles.");

        for (auto textHandle : textHandles)
        {
            destroyText(textHandle);
        }

        // ---- Cameras

        std::vector<CameraHandle> cameraHandles;
        getAllCameraHandles(cameraHandles);

        logTrace("... destroying ", cameraHandles.size(), " Camera handles.");

        for (auto cameraHandle : cameraHandles)
        {
            destroyCamera(cameraHandle);
        }

        // ---- Material Bindings

        std::vector<MaterialBindingsHandle> handles;
        getAllMaterialBindingsHandles(handles);

        logTrace("... destroying ", handles.size(), " Material Bindings handles.");

        for (auto handle : handles)
        {
            destroyMaterialBindings(handle);
        }

        // ---- Materials

        std::vector<MaterialHandle> materialHandles;
        getAllMaterialHandles(materialHandles);

        logTrace("... destroying ", materialHandles.size(), " Material handles.");

        for (auto materialHandle : materialHandles)
        {
            destroyMaterial(materialHandle);
        }

        // ---- Render Textures

        std::vector<RenderTextureHandle> renderTextureHandles;
        getAllRenderTextureHandles(renderTextureHandles);

        logTrace("... destroying ", renderTextureHandles.size(), " Render Texture handles.");

        for (auto renderTextureHandle : renderTextureHandles)
        {
            destroyRenderTexture(renderTextureHandle);
        }

        // ---- Shaders

        std::vector<ShaderHandle> shaderHandles;
        getAllShaderHandles(shaderHandles);

        logTrace("... destroying ", shaderHandles.size(), " Shader handles.");

        for (auto shaderHandle : shaderHandles)
        {
            destroyShader(shaderHandle);
        }

        // ---- Textures

        std::vector<TextureHandle> textureHandles;
        getAllTextureHandles(textureHandles);

        logTrace("... destroying ", textureHandles.size(), " Texture handles.");

        for (auto textureHandle : textureHandles)
        {
            destroyTexture(textureHandle);
        }

        // ---- Meshes

        std::vector<MeshHandle> meshHandles;
        getAllMeshHandles(meshHandles);

        logTrace("... destroying ", meshHandles.size(), " Mesh handles.");

        for (auto meshHandle : meshHandles)
        {
            destroyMesh(meshHandle);
        }

        // ---- GPU Buffers

        std::vector<GpuBufferHandle> gpuBufferHandles;
        getAllGpuBufferHandles(gpuBufferHandles);

        logTrace("... destroying ", gpuBufferHandles.size(), " GPU Buffer handles.");

        for (auto gpuBufferHandle : gpuBufferHandles)
        {
            destroyGpuBuffer(gpuBufferHandle);
        }
    }

    //--------------------------------------------------------------------------------------
    // Camera
    //--------------------------------------------------------------------------------------

    CameraHandle ObjectPool::createCamera(CameraDescriptor const& descriptor) noexcept
    {
        return m_impl->createCamera(*this, descriptor, Entity::null());
    }

    CameraHandle ObjectPool::createCamera(Authority<CameraManager> auth, CameraDescriptor const& descriptor, Entity entity) noexcept
    {
        return m_impl->createCamera(*this, descriptor, entity);
    }

    Camera* ObjectPool::getCamera(CameraHandle handle) noexcept
    {
        return m_impl->cameraPool.get(handle);
    }

    void ObjectPool::getAllCameraHandles(std::vector<CameraHandle>& handles) const noexcept
    {
        m_impl->cameraPool.getAllHandles(handles);
    }

    void ObjectPool::destroyCamera(CameraHandle handle) noexcept
    {
        Camera* camera = getCamera(handle);

        if (camera != nullptr)
        {
            if (m_impl->renderManager != nullptr)
            {
                m_impl->renderManager->releaseCameraTargets({}, handle);
            }

            camera->destroy({});
            m_impl->cameraPool.destroy(handle);
        }
    }

    //--------------------------------------------------------------------------------------
    // GpuBuffer
    //--------------------------------------------------------------------------------------

    GpuBufferHandle ObjectPool::createGpuBuffer(GpuBufferDescriptor const& descriptor) noexcept
    {
        GpuBuffer buffer{};
        
        if (!buffer.create({}, descriptor, *m_impl->renderManager.get()))
        {
            logWarning("Failed to create GPU Buffer '", descriptor.objectInfo.name, "'");
            buffer.destroy({});     // make sure there are no lingering resources depending on when in the creation process the error occurred.
            return {};
        }

        auto handle = m_impl->gpuBufferPool.create(buffer);
        auto* bufferPtr = m_impl->gpuBufferPool.get(handle);

        if (bufferPtr != nullptr)
        {
            bufferPtr->setBufferHandle({}, handle);
        }

        return handle;
    }

    GpuBuffer* ObjectPool::getGpuBuffer(GpuBufferHandle handle) noexcept
    {
        return m_impl->gpuBufferPool.get(handle);
    }

    void ObjectPool::getAllGpuBufferHandles(std::vector<GpuBufferHandle>& handles) const noexcept
    {
        m_impl->gpuBufferPool.getAllHandles(handles);
    }

    void ObjectPool::destroyGpuBuffer(GpuBufferHandle handle) noexcept
    {
        GpuBuffer* buffer = getGpuBuffer(handle);

        if (buffer != nullptr)
        {
            buffer->destroy({});
            m_impl->gpuBufferPool.destroy(handle);
        }
    }

    void ObjectPool::deferDestroyGpuBuffer(GpuBufferHandle handle) noexcept
    {
        // ... todo add to a defer destruction queue that is ticked and destroy on a later frame to ensure the resource is not in use by the GPU ...
    }

    //--------------------------------------------------------------------------------------
    // Material
    //--------------------------------------------------------------------------------------

    MaterialHandle ObjectPool::reserveMaterial(Authority<AssetManager> auth, ObjectDescriptor const& descriptor) noexcept
    {
        Material material{};

        if (!material.create({}, descriptor, *m_impl->renderManager, *this, *m_impl->assetManager))
        {
            logWarning("Failed to reserve Material '", descriptor.name, "'");
            material.destroy({});
            return {};
        }

        MaterialHandle handle = m_impl->materialPool.create(material);
        Material* materialPtr = m_impl->materialPool.get(handle);

        if (materialPtr != nullptr)
        {
            materialPtr->setSelfHandle({}, handle);
        }

        return handle;
    }

    MaterialHandle ObjectPool::createMaterial(MaterialDescriptor const& descriptor) noexcept
    {
        Material material{};

        if (!material.create({}, descriptor, *m_impl->renderManager, *this))
        {
            logWarning("Failed to create Material '", descriptor.objectInfo.name, "'");
            material.destroy({});
            return {};
        }

        MaterialHandle handle = m_impl->materialPool.create(material);
        Material* materialPtr = m_impl->materialPool.get(handle);

        if (materialPtr != nullptr)
        {
            materialPtr->setSelfHandle({}, handle);
        }

        return handle;
    }

    Material* ObjectPool::getMaterial(MaterialHandle handle) noexcept
    {
        return m_impl->materialPool.get(handle);
    }

    void ObjectPool::getAllMaterialHandles(std::vector<MaterialHandle>& handles) const noexcept
    {
        m_impl->materialPool.getAllHandles(handles);
    }

    void ObjectPool::destroyMaterial(MaterialHandle handle) noexcept
    {
        Material* material = getMaterial(handle);

        if (material != nullptr)
        {
            material->destroy({});
            m_impl->materialPool.destroy(handle);
        }
    }

    void ObjectPool::deferDestroyMaterial(MaterialHandle handle) noexcept
    {
        // ... todo add to a defer destruction queue that is ticked and destroy on a later frame to ensure the resource is not in use by the GPU ...
    }

    //--------------------------------------------------------------------------------------
    // Material Bindings
    //--------------------------------------------------------------------------------------

    [[nodiscard]] MaterialBindingsHandle ObjectPool::createMaterialBindings(MaterialBindingsDescriptor const& descriptor) noexcept
    {
        MaterialBindings bindings{};

        if (!bindings.create({}, *this, descriptor))
        {
            logWarning("Failed to reserve Material Bindings '", descriptor.objectInfo.name, "'");
            bindings.destroy({});
            return {};
        }

        const MaterialBindingsHandle handle = m_impl->materialBindingsPool.create(bindings);
        MaterialBindings* bindingsPtr = m_impl->materialBindingsPool.get(handle);

        if (bindingsPtr != nullptr)
        {
            bindingsPtr->setSelfHandle({}, handle);
        }

        return handle;
    }

    MaterialBindings* ObjectPool::getMaterialBindings(MaterialBindingsHandle handle) noexcept
    {
        return m_impl->materialBindingsPool.get(handle);
    }

    void ObjectPool::getAllMaterialBindingsHandles(std::vector<MaterialBindingsHandle>& handles) noexcept
    {
        m_impl->materialBindingsPool.getAllHandles(handles);
    }

    void ObjectPool::destroyMaterialBindings(MaterialBindingsHandle handle) noexcept
    {
        MaterialBindings* binding = getMaterialBindings(handle);

        if (binding != nullptr)
        {
            binding->destroy({});
            m_impl->materialBindingsPool.destroy(handle);
        }
    }

    //--------------------------------------------------------------------------------------
    // Mesh
    //--------------------------------------------------------------------------------------

    MeshHandle ObjectPool::reserveMesh(Authority<AssetManager> auth, ObjectDescriptor const& descriptor) noexcept
    {
        Mesh mesh{};
        Mesh::ErrorCode errorCode{ Mesh::ErrorCode::None };

        if (!mesh.create({}, *this, descriptor, errorCode))
        {
            logWarning("Failed to reserve Mesh '", descriptor.name, "' with error '", Mesh::ErrorStrings[static_cast<uint32_t>(errorCode)], "' (", static_cast<uint32_t>(errorCode), ")");
            mesh.destroy({});
            return {};
        }

        return m_impl->meshPool.create(mesh);
    }

    MeshHandle ObjectPool::createMesh(MeshDescriptor const& descriptor) noexcept
    {
        Mesh mesh{};
        Mesh::ErrorCode errorCode{ Mesh::ErrorCode::None };
        
        if (!mesh.create({}, *this, descriptor, errorCode))
        {
            logWarning("Failed to create Mesh '", descriptor.objectInfo.name, "' with error '", Mesh::ErrorStrings[static_cast<uint32_t>(errorCode)], "' (", static_cast<uint32_t>(errorCode), ")");
            mesh.destroy({});       // make sure there are no lingering resources depending on when in the creation process the error occurred.
            return {};
        }

        return m_impl->meshPool.create(mesh);
    }

    Mesh* ObjectPool::getMesh(MeshHandle handle) noexcept
    {
        return m_impl->meshPool.get(handle);
    }

    void ObjectPool::getAllMeshHandles(std::vector<MeshHandle>& handles) const noexcept
    {
        m_impl->meshPool.getAllHandles(handles);
    }

    void ObjectPool::destroyMesh(MeshHandle handle) noexcept
    {
        Mesh* mesh = getMesh(handle);

        if (mesh != nullptr)
        {
            mesh->destroy({});
            m_impl->meshPool.destroy(handle);
        }
    }

    void ObjectPool::deferDestroyMesh(MeshHandle handle) noexcept
    {
        // ... todo add to a defer destruction queue that is ticked and destroy on a later frame to ensure the resource is not in use by the GPU ...
    }

    //--------------------------------------------------------------------------------------
    // Render Texture
    //--------------------------------------------------------------------------------------

    RenderTextureHandle ObjectPool::createRenderTexture(RenderTextureDescriptor const& descriptor) noexcept
    {
        RenderTexture renderTexture{};

        if (!renderTexture.create({}, descriptor, *this, *m_impl->renderManager))
        {
            logWarning("Failed to create RenderTexture '", descriptor.objectInfo.name, "'");
            renderTexture.destroy({});
            return {};
        }

        auto handle = m_impl->renderTexturePool.create(renderTexture);
        auto* renderTexturePtr = m_impl->renderTexturePool.get(handle);

        if (renderTexturePtr != nullptr)
        {
            renderTexturePtr->setSelfHandle({}, handle);
        }

        return handle;
    }

    RenderTexture* ObjectPool::getRenderTexture(RenderTextureHandle handle) noexcept
    {
        return m_impl->renderTexturePool.get(handle);
    }

    void ObjectPool::getAllRenderTextureHandles(std::vector<RenderTextureHandle>& handles) const noexcept
    {
        return m_impl->renderTexturePool.getAllHandles(handles);
    }

    void ObjectPool::destroyRenderTexture(RenderTextureHandle handle) noexcept
    {
        RenderTexture* renderTexture = getRenderTexture(handle);

        if (renderTexture != nullptr)
        {
            renderTexture->destroy({});
            m_impl->renderTexturePool.destroy(handle);
        }
    }

    void ObjectPool::deferDestroyRenderTexture(RenderTextureHandle handle) noexcept
    {
        // ... todo add to a defer destruction queue that is ticked and destroy on a later frame to ensure the resource is not in use by the GPU ...
        logWarning("ObjectPool::deferDestroyRenderTexture not yet implemented.");
    }

    //--------------------------------------------------------------------------------------
    // Shader
    //--------------------------------------------------------------------------------------


    ShaderHandle ObjectPool::reserveShader(Authority<AssetManager> auth, ObjectDescriptor const& descriptor) noexcept
    {
        Shader shader{};

        if (!shader.create({}, *(m_impl->renderManager->getRenderer()), descriptor))
        {
            logWarning("Failed to reserve Shader '", descriptor.name, "'");
            shader.destroy({});
            return {};
        }

        return m_impl->shaderPool.create(shader);
    }

    ShaderHandle ObjectPool::createShader(ShaderDescriptor const& descriptor) noexcept
    {
        Shader shader{};

        if (!shader.create({}, *(m_impl->renderManager->getRenderer()), descriptor))
        {
            logWarning("Failed to create Shader '", descriptor.objectInfo.name, "'");
            shader.destroy({});
            return {};
        }

        return m_impl->shaderPool.create(shader);
    }

    Shader* ObjectPool::getShader(ShaderHandle handle) noexcept
    {
        return m_impl->shaderPool.get(handle);
    }

    void ObjectPool::getAllShaderHandles(std::vector<ShaderHandle>& handles) const noexcept
    {
        m_impl->shaderPool.getAllHandles(handles);
    }

    void ObjectPool::destroyShader(ShaderHandle handle) noexcept
    {
        Shader* shader = getShader(handle);

        if (shader != nullptr)
        {
            shader->destroy({});
            m_impl->shaderPool.destroy(handle);
        }
    }

    void ObjectPool::deferDestroyShader(ShaderHandle handle) noexcept
    {
        // ... todo add to a defer destruction queue that is ticked and destroy on a later frame to ensure the resource is not in use by the GPU ...
    }

    //--------------------------------------------------------------------------------------
    // Text
    //--------------------------------------------------------------------------------------

    TextHandle ObjectPool::reserveText(Authority<AssetManager> auth) noexcept
    {
        Text text{};
        return m_impl->textPool.create(text);
    }

    TextHandle ObjectPool::createText(TextDescriptor const& descriptor) noexcept
    {
        Text text{};

        if (!text.create(Authority<ObjectPool>{}, descriptor))
        {
            logWarning("Failed to create Text '", descriptor.objectInfo.name, "'");
            text.destroy({});      // make sure there are no lingering resources depending on when in the creation process the error occurred.
            return {};
        }

        return m_impl->textPool.create(text);
    }

    Text* ObjectPool::getText(TextHandle handle) noexcept
    {
        return m_impl->textPool.get(handle);
    }

    void ObjectPool::getAllTextHandles(std::vector<TextHandle>& handles) const noexcept
    {
        m_impl->textPool.getAllHandles(handles);
    }

    void ObjectPool::destroyText(TextHandle handle) noexcept
    {
        Text* text = getText(handle);

        if (text != nullptr)
        {
            text->destroy({});
            m_impl->textPool.destroy(handle);
        }
    }

    void ObjectPool::deferDestroyText(TextHandle handle) noexcept
    {
        // ... todo add to a defer destruction queue that is ticked and destroy on a later frame to ensure the resource is not in use ...
        // ... is this even needed for text? ...
    }

    //--------------------------------------------------------------------------------------
    // Texture
    //--------------------------------------------------------------------------------------

    TextureHandle ObjectPool::reserveTexture(Authority<AssetManager> auth, ObjectDescriptor const& descriptor) noexcept
    {
        Texture texture{};

        if (!texture.create({}, descriptor, *m_impl->renderManager))
        {
            logWarning("Failed to reserve Texture '", descriptor.name, "'");
            texture.destroy({});
            return {};
        }

        auto handle = m_impl->texturePool.create(texture);
        auto* texturePtr = m_impl->texturePool.get(handle);

        if (texturePtr != nullptr)
        {
            texturePtr->setSelfHandle({}, handle);
        }

        return handle;
    }

    TextureHandle ObjectPool::createTexture(TextureDescriptor const& descriptor) noexcept
    {
        Texture texture{};

        if (!texture.create({}, descriptor, *m_impl->renderManager))
        {
            logWarning("Failed to create Texture '", descriptor.objectInfo.name, "'");
            texture.destroy({});      // make sure there are no lingering resources depending on when in the creation process the error occurred.
            return {};
        }

        auto handle = m_impl->texturePool.create(texture);
        auto* texturePtr = m_impl->texturePool.get(handle);

        if (texturePtr != nullptr)
        {
            texturePtr->setSelfHandle({}, handle);
        }

        return handle;
    }

    Texture* ObjectPool::getTexture(TextureHandle handle) noexcept
    {
        return m_impl->texturePool.get(handle);
    }

    void ObjectPool::getAllTextureHandles(std::vector<TextureHandle>& handles) const noexcept
    {
        m_impl->texturePool.getAllHandles(handles);
    }

    void ObjectPool::destroyTexture(TextureHandle handle) noexcept
    {
        Texture* texture = getTexture(handle);

        if (texture != nullptr)
        {
            texture->destroy({});
            m_impl->texturePool.destroy(handle);
        }
    }

    void ObjectPool::deferDestroyTexture(TextureHandle handle) noexcept
    {
        // ... todo add to a defer destruction queue that is ticked and destroy on a later frame to ensure the resource is not in use by the GPU ...
        logWarning("ObjectPool::deferDestroyTexture not yet implemented.");
    }
}