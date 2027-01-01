#ifndef LITL_ENGINE_MATERIAL_H__
#define LITL_ENGINE_MATERIAL_H__

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "litl-core/api.hpp"
#include "litl-core/authority.hpp"
#include "litl-core/stringId.hpp"
#include "litl-core/math/geometry/vertex.hpp"
#include "litl-engine/objects/objectDescriptor.hpp"
#include "litl-engine/objects/objectHandles.hpp"
#include "litl-engine/objects/material/materialPropertySlotId.hpp"
#include "litl-engine/objects/material/materialValue.hpp"
#include "litl-engine/objects/material/materialBindings.hpp"
#include "litl-renderer/resources/graphicsPipeline.hpp"
#include "litl-renderer/resources/computePipeline.hpp"

namespace litl::import
{
    class MaterialIntermediateData;
}

namespace litl
{
    class MaterialManager;
    class DeferredMaterialCommands;
    class ObjectPool;
    class RenderManager;
    class AssetManager;
    struct MaterialAsset;
    struct MaterialAssetShaderDependency;
    struct RenderAttachmentFormats;

    enum class MaterialVariantType : uint8_t
    {
        Color = 0u,
        DepthOnly = 1u,
        Shadow = 2u,
        GBuffer = 3u,
        Count
    };

    enum class MaterialBlendMode : uint8_t
    {
        Opaque = 0u,
        Masked = 1u,
        Transparent = 2u
    };

    enum class MaterialBlendPreset : uint32_t
    {
        None = 0u,
        Alpha = 1u,
        Premultiplied = 2u,
        Additive = 3u,
        AdditiveAlpha = 4u,
        Multiply = 5u,
        Multiply2x = 6u,
        Screen = 7u,
        Min = 8u,
        Max = 9u
    };

    struct MaterialBlendState
    {
        MaterialBlendMode mode{ MaterialBlendMode::Opaque };
        MaterialBlendPreset preset{ MaterialBlendPreset::None };
        ColorBlendState colorBlend{ ColorBlendState::noBlend() };
    };

    struct VertexInputDescriptor
    {
        static constexpr uint32_t MaxVertexAttributes = 8u;

        /// <summary>
        /// Size of the vertex structure.
        /// </summary>
        uint32_t vertexSize = sizeof(Vertex);

        /// <summary>
        /// The data format of each field of the vertex structure.
        /// </summary>
        std::array<DataFormat, MaxVertexAttributes> attributes = {
            DataFormat::RGB32_SFloat,                   // position
            DataFormat::RG32_SFloat,                    // texcoord
            DataFormat::RGB32_SFloat,                   // normal
            DataFormat::RGBA32_SFloat                   // tangent
        };
    };

    struct ShaderResourceDescriptor
    {
        std::string resource{};
        std::string entryPoint{};
        std::span<std::byte const> bytes{};
    };

    struct MaterialDescriptor
    {
        ObjectDescriptor objectInfo{};
        RasterizationState rasterizerState{};
        MaterialBlendState blendState{};
        VertexInputDescriptor inputDescriptor{};
        SpecializationConstants specializationConstants{};
        ShaderResourceDescriptor vertexShader{};
        ShaderResourceDescriptor fragmentShader{};
        ShaderResourceDescriptor geometryShader{};
        ShaderResourceDescriptor tessellationControlShader{};
        ShaderResourceDescriptor tessellationEvaluationShader{};
        ShaderResourceDescriptor computeShader{};
        ShaderResourceDescriptor meshShader{};
        ShaderResourceDescriptor taskShader{};

        /// <summary>
        /// Should this surface cast shadows?
        /// Note this is overriden and set to false if the blendState.mode is MaterialBlendMode::Transparent.
        /// </summary>
        bool castsShadows{ true };
    };

    class Material
    {
    public:

        /// <summary>
        /// The required name of the material properties variable in the PushConstant struct.
        /// </summary>
        static constexpr std::string_view MaterialPropertiesStructName = "materialProperties";
        static constexpr StringId MaterialPropertiesStructHashedName = StringId(MaterialPropertiesStructName);

        /// <summary>
        /// The name of the optional fragment entry point that writes the surface to the G-buffer instead of shading it.
        /// It must be in the same shader as the fragment entry point named by the material. Without it, the material is always rendered forward.
        /// </summary>
        static constexpr std::string_view GBufferEntryPointName = "fragmentGBuffer";

        LITL_API Material();
        LITL_API Material(Material&& other) noexcept;
        LITL_API Material& operator=(Material&& other) noexcept;
        LITL_API ~Material();

        /// <summary>
        /// Path when being created all at once.
        /// </summary>
        [[nodiscard]] bool create(Authority<ObjectPool> auth, MaterialDescriptor const& descriptor, RenderManager const& renderManager, ObjectPool& objectPool) noexcept;

        /// <summary>
        /// Path when being created incrementally by the asset system.
        /// </summary>
        [[nodiscard]] bool create(Authority<ObjectPool> auth, ObjectDescriptor const& descriptor, RenderManager const& renderManager, ObjectPool& objectPool, AssetManager& assetManager) noexcept;

        /// <summary>
        /// 
        /// </summary>
        void setSelfHandle(Authority<ObjectPool> auth, MaterialHandle handle) noexcept;

        /// <summary>
        /// Returns the handle that points to this material instance.
        /// </summary>
        [[nodiscard]] LITL_API MaterialHandle getHandle() const noexcept;

        /// <summary>
        /// 
        /// </summary>
        void destroy(Authority<ObjectPool> auth) noexcept;

        /// <summary>
        /// 
        /// </summary>
        [[nodiscard]] bool setData(Authority<MaterialAsset> auth, import::MaterialIntermediateData const& data, std::span<MaterialAssetShaderDependency const> shaderDependencies) noexcept;

        /// <summary>
        /// Enables/disables the split of Tier 3 data into its own separate GPU buffer space.
        /// This should be enabled (and is by default) for materials that as a whole are infrequently updated
        /// but may sporadically have instances that need to update frequently on a near per-frame basis.
        /// 
        /// For example, a bomb material that is normally static but can be triggered to start flashing.
        /// 
        /// This is enabled by default.
        /// </summary>
        LITL_API void toggleFrequentDataUpdateSeparation(bool enabled) noexcept;

        /// <summary>
        /// Returns true if the material can be rendered with the variant.
        ///
        /// GBuffer requires an opaque or masked material whose shader has a GBufferEntryPointName entry point, and Shadow requires a material that casts shadows.
        /// </summary>
        [[nodiscard]] LITL_API bool supportsVariant(MaterialVariantType type) const noexcept;

        /// <summary>
        /// Retrieves the Graphics Pipeline associated with this material.
        /// Returns an invalid handle if the material does not support the variant (see supportsVariant).
        /// </summary>
        [[nodiscard]] LITL_API GraphicsPipelineHandle getGraphicsPipelineHandle(MaterialVariantType type, RenderAttachmentFormats const& attachmentFormats, bool createIfMissing) const noexcept;

        /// <summary>
        /// Retrieves the Compute Pipeline associated with this material.
        /// </summary>
        [[nodiscard]] LITL_API ComputePipelineHandle getComputePipelineHandle() const noexcept;

        /// <summary>
        /// Retrieves the handle of the underlying GPU Buffer which stores graphics property data.
        /// </summary>
        [[nodiscard]] LITL_API GpuBufferHandle getGraphicsGpuBufferHandle() const noexcept;

        /// <summary>
        /// Retrieves the BDA of the underlying GPU Buffer for the current frame.
        /// </summary>
        [[nodiscard]] LITL_API std::optional<uint64_t> getGraphicsBufferDeviceAddress() const noexcept;

        /// <summary>
        /// False while the material is loading, as its shaders are not known until then. Main thread only, as are the four functions below.
        /// </summary>
        [[nodiscard]] LITL_API bool hasProperties() const noexcept;

        /// <summary>
        /// All properties that can be set with a MaterialValue, which are those that are not a texture or matrix. Empty until hasProperties.
        /// </summary>
        [[nodiscard]] LITL_API std::span<MaterialPropertyInfo const> getProperties() const noexcept;

        /// <summary>
        /// The value that a new slot starts with. Returns std::nullopt if it is not one of the properties returned by getProperties.
        /// </summary>
        [[nodiscard]] LITL_API std::optional<MaterialValue> getDefaultValue(StringId property) const noexcept;

        /// <summary>
        /// Same as the function for its type, such as setColor, but does not log anything if it fails.
        /// </summary>
        LITL_API bool setValue(StringId property, MaterialValue const& value, MaterialPropertySlotId slot) noexcept;

        /// <summary>
        /// Sets all properties in the slot back to their default, including textures. Returns false if this is not possible yet, or if the slot is not valid.
        /// </summary>
        LITL_API bool resetSlot(MaterialPropertySlotId slot) noexcept;

        /// <summary>
        /// Allocates a slot in the material buffer. This slot may be a reclaimed or new slot.
        /// </summary>
        [[nodiscard]] LITL_API MaterialPropertySlotId allocateSlot() noexcept;

        /// <summary>
        /// Utility which creates a MaterialBinding for use with a MaterialBindings object which in turn is used 
        /// by a VariableMaterialsRef component for rendering multiple materials on a single mesh via its submeshes.
        /// </summary>
        /// <returns></returns>
        [[nodiscard]] LITL_API MaterialBinding allocateBinding() noexcept;

        /// <summary>
        /// Returns the index into the GPU buffer that the provided slot resides in.
        /// This value can not be considered stable as it may reside in the frequent write block which gets recreated each frame.
        /// </summary>
        [[nodiscard]] LITL_API uint32_t getSlotIndex(MaterialPropertySlotId slotId) const noexcept;

        /// <summary>
        /// Invoked once-per-frame to provide the material with the current frame count and index.
        /// These are used in part to help track inactive slots, dirty blocks, etc.
        /// </summary>
        void onFrameStart(Authority<MaterialManager> auth, uint32_t frame, uint32_t frameInFlightIndex) noexcept;

        /// <summary>
        /// Invoked once-per-frame to ensure the frame-current underlying GPU buffer is up-to-date.
        /// </summary>
        void onPreRender(Authority<MaterialManager> auth) noexcept;

        /// <summary>
        /// Invoked once-per-frame for all entities who have a MaterialRef component.
        /// This is used to determine which material slots are no longer in use. Any slot that is deemed
        /// inactive over a given number of frames will be automatically freed.
        /// </summary>
        LITL_API void markActive(MaterialPropertySlotId slot) noexcept;

        /// <summary>
        /// 
        /// </summary>
        void upgradeSlotToFrequentBlock(Authority<DeferredMaterialCommands> auth, MaterialPropertySlotId slotId) noexcept;

        /// <summary>
        /// Returns true if the material is ready to be bound for rendering.
        /// </summary>
        [[nodiscard]] LITL_API bool ready() const noexcept;

        /// <summary>
        /// Sets the boolean value at with the specified property name at the provided slot index.
        /// May return false if there was an error setting the value (type mismatch, invalid slot, etc.).
        /// </summary>
        LITL_API bool setBool(StringId property, bool value, MaterialPropertySlotId slot) noexcept;

        /// <summary>
        /// Sets the 32-bit signed integer value at with the specified property name at the provided slot index.
        /// May return false if there was an error setting the value (type mismatch, invalid slot, etc.).
        /// </summary>
        LITL_API bool setInt32(StringId property, int32_t value, MaterialPropertySlotId slot) noexcept;

        /// <summary>
        /// Sets the 32-bit unsigned integer value at with the specified property name at the provided slot index.
        /// May return false if there was an error setting the value (type mismatch, invalid slot, etc.).
        /// </summary>
        LITL_API bool setUint32(StringId property, uint32_t value, MaterialPropertySlotId slot) noexcept;

        /// <summary>
        /// Sets the 32-bit float value at with the specified property name at the provided slot index.
        /// May return false if there was an error setting the value (type mismatch, invalid slot, etc.).
        /// </summary>
        LITL_API bool setFloat(StringId property, float value, MaterialPropertySlotId slot) noexcept;

        /// <summary>
        /// Sets the 64-bit float value at with the specified property name at the provided slot index.
        /// May return false if there was an error setting the value (type mismatch, invalid slot, etc.).
        /// </summary>
        LITL_API bool setDouble(StringId property, double value, MaterialPropertySlotId slot) noexcept;

        /// <summary>
        /// Sets the two-component 32-bit float vector value at with the specified property name at the provided slot index.
        /// May return false if there was an error setting the value (type mismatch, invalid slot, etc.).
        /// </summary>
        LITL_API bool setVec2(StringId property, vec2 value, MaterialPropertySlotId slot) noexcept;

        /// <summary>
        /// Sets the three-component 32-bit float vector value at with the specified property name at the provided slot index.
        /// May return false if there was an error setting the value (type mismatch, invalid slot, etc.).
        /// </summary>
        LITL_API bool setVec3(StringId property, vec3 value, MaterialPropertySlotId slot) noexcept;

        /// <summary>
        /// Sets the four-component 32-bit float vector value at with the specified property name at the provided slot index.
        /// May return false if there was an error setting the value (type mismatch, invalid slot, etc.).
        /// </summary>
        LITL_API bool setVec4(StringId property, vec4 const& value, MaterialPropertySlotId slot) noexcept;

        /// <summary>
        /// Sets the three- or four-component 32-bit float vector value with the specified property name at the provided slot index.
        /// May return false if there was an error setting the value (type mismatch, invalid slot, etc.).
        /// </summary>
        LITL_API bool setColor(StringId property, color const& value, MaterialPropertySlotId slot) noexcept;

        /// <summary>
        /// Sets the 3x3 32-bit float matrix value at with the specified property name at the provided slot index.
        /// May return false if there was an error setting the value (type mismatch, invalid slot, etc.).
        /// </summary>
        LITL_API bool setMat3(StringId property, mat3 const& value, MaterialPropertySlotId slot) noexcept;

        /// <summary>
        /// Sets the 4x4 32-bit float matrix value at with the specified property name at the provided slot index.
        /// May return false if there was an error setting the value (type mismatch, invalid slot, etc.).
        /// </summary>
        LITL_API bool setMat4(StringId property, mat4 const& value, MaterialPropertySlotId slot) noexcept;

        /// <summary>
        /// Sets the texture with the specified property name at the provided slot index.
        /// </summary>
        LITL_API bool setTexture(StringId property, TextureHandle handle, MaterialPropertySlotId slot) noexcept;

        /// <summary>
        /// Sets the default bool value for the specified property.
        /// This value will be applied to all slots that have do have a custom value set.
        /// </summary>
        LITL_API bool setDefaultBool(StringId property, bool value) noexcept;

        /// <summary>
        /// Sets the default 32-bit signed integer value for the specified property.
        /// This value will be applied to all slots that have do have a custom value set.
        /// </summary>
        LITL_API bool setDefaultInt32(StringId property, int32_t value) noexcept;

        /// <summary>
        /// Sets the default 32-bit unsigned integer value for the specified property.
        /// This value will be applied to all slots that have do have a custom value set.
        /// </summary>
        LITL_API bool setDefaultUint32(StringId property, uint32_t value) noexcept;

        /// <summary>
        /// Sets the default 32-bit float value for the specified property.
        /// This value will be applied to all slots that have do have a custom value set.
        /// </summary>
        LITL_API bool setDefaultFloat(StringId property, float value) noexcept;

        /// <summary>
        /// Sets the default 64-bit float value for the specified property.
        /// This value will be applied to all slots that have do have a custom value set.
        /// </summary>
        LITL_API bool setDefaultDouble(StringId property, double value) noexcept;

        /// <summary>
        /// Sets the default vec2 value for the specified property.
        /// This value will be applied to all slots that have do have a custom value set.
        /// </summary>
        LITL_API bool setDefaultVec2(StringId property, vec2 value) noexcept;

        /// <summary>
        /// Sets the default vec3 value for the specified property.
        /// This value will be applied to all slots that have do have a custom value set.
        /// </summary>
        LITL_API bool setDefaultVec3(StringId property, vec3 value) noexcept;

        /// <summary>
        /// Sets the default vec4 value for the specified property.
        /// This value will be applied to all slots that have do have a custom value set.
        /// </summary>
        LITL_API bool setDefaultVec4(StringId property, vec4 const& value) noexcept;

        /// <summary>
        /// Sets the default color value for the specified property.
        /// This value will be applied to all slots that have do have a custom value set.
        /// </summary>
        LITL_API bool setDefaultColor(StringId property, color const& value) noexcept;

        /// <summary>
        /// Sets the default mat3 value for the specified property.
        /// This value will be applied to all slots that have do have a custom value set.
        /// </summary>
        LITL_API bool setDefaultMat3(StringId property, mat3 const& value) noexcept;

        /// <summary>
        /// Sets the default mat4 value for the specified property.
        /// This value will be applied to all slots that have do have a custom value set.
        /// </summary>
        LITL_API bool setDefaultMat4(StringId property, mat4 const& value) noexcept;

        /// <summary>
        /// Sets the default texture value for the specified property.
        /// This value will be applied to all slots that have do have a custom value set.
        /// </summary>
        LITL_API bool setDefaultTexture(StringId property, TextureHandle handle) noexcept;

        /// <summary>
        /// Returns the material blend mode: opaque, mask, or transparent.
        /// </summary>
        /// <returns></returns>
        [[nodiscard]] LITL_API MaterialBlendMode getBlendMode() const noexcept;

        /// <summary>
        /// Is the material rendered by the shadow pass?
        /// </summary>
        [[nodiscard]] LITL_API bool getCastsShadows() const noexcept;

        /// <summary>
        /// Is the material rendered by the shadow pass?
        /// </summary>
        LITL_API void setCastsShadows(bool casts) noexcept;

    private:

        struct Impl;
        std::unique_ptr<Impl> m_pImpl;
    };
}

#endif