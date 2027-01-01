#include <algorithm>
#include <cstring>

#include "litl-core/logging/logging.hpp"
#include "litl-core/math/common.hpp"
#include "litl-engine/objects/objectPool.hpp"
#include "litl-engine/objects/material/materialConstants.hpp"
#include "litl-engine/objects/material/materialProperties.hpp"
#include "litl-engine/objects/material/deferredMaterialCommands.hpp"
#include "litl-engine/objects/texture.hpp"
#include "litl-renderer/resources/sampler.hpp"
#include "litl-renderer/resources/texture.hpp"
#include "litl-renderer/utility.hpp"

namespace litl
{
    namespace
    {
        [[nodiscard]] bool insertUniqueNonOverlappingProperties(std::vector<ResourceProperty> const& reflectedProperties, std::vector<ResourceProperty>& properties, StringIdMap<uint32_t>& propertyMap) noexcept
        {
            for (auto& reflectedProperty : reflectedProperties)
            {
                // Valid name
                if (reflectedProperty.hashedName == StringId{})
                {
                    continue;
                }

                // Dedupe
                if (propertyMap.find(reflectedProperty.hashedName) != propertyMap.end())
                {
                    continue;
                }

                // Range is open
                for (auto& preexistingProperty : properties)
                {
                    if (overlap(reflectedProperty.offset, (reflectedProperty.offset + reflectedProperty.sizePadded - 1u), preexistingProperty.offset, (preexistingProperty.offset + preexistingProperty.sizePadded - 1u)))
                    {
                        logWarning("MaterialProperties::configure encountered property block overlap between properties '", preexistingProperty.name, "' and '", reflectedProperty.name, "'");
                        return false;
                    }
                }

                propertyMap[reflectedProperty.hashedName] = static_cast<uint32_t>(properties.size());
                properties.push_back(reflectedProperty);
            }

            return true;
        }
    }

    bool MaterialProperties::configure(MaterialPropertyReflection const& reflectedProperties, uint32_t framesInFlight, ObjectPool& objectPool) noexcept
    {
        m_pObjectPool = &objectPool;

        if (!m_propertyBlocks.empty())
        {
            // TODO update for shader hot reload
            return true;    // no action for now
        }

        if (reflectedProperties.sizeBytes == 0u)
        {
            logWarning("MaterialProperties::configure provided with reflected properties with element size of 0. Rejecting.");
            return false;
        }

        if (!insertUniqueNonOverlappingProperties(reflectedProperties.properties, m_properties, m_propertyMap))
        {
            m_properties.clear();
            m_propertyMap.clear();
            return false;
        }

        m_slotSizeBytes = reflectedProperties.sizeBytes;
        m_framesInFlight = framesInFlight;
        m_defaultPropertyBlob.resize(m_slotSizeBytes, std::byte{ 0 });
        m_frequentUpdateBlock.residents.reserve(MaterialSlotsPerBlock);

        allocateBlock();

        return true;
    }

    void MaterialProperties::toggleTier3DataSeparation(bool enabled) noexcept
    {
        if (enabled == m_enabledTier3DataSeparation)
        {
            return;
        }

        m_enabledTier3DataSeparation = enabled;

        if (!m_enabledTier3DataSeparation)
        {
            // Downgrade any current Tier 3 residents
            for (auto resident : m_frequentUpdateBlock.residents)
            {
                uint32_t block = resident / MaterialSlotsPerBlock;
                uint32_t localSlot = resident % MaterialSlotsPerBlock;

                auto& slot = m_propertyBlocks[block]->slots[localSlot];

                slot.lastWriteFrame = 0u;
                slot.consecutiveWriteFrames = 0u;

                // The next call to freeSlots will handle actually removing them m_frequentUpdateBlocks.
            }
        }
    }

    void MaterialProperties::setMaterialHandle(MaterialHandle handle) noexcept
    {
        m_materialHandle = handle;
    }

    bool MaterialProperties::setDefaultPropertyBlob(std::span<std::byte const> defaultBlob) noexcept
    {
        if (defaultBlob.size() != m_defaultPropertyBlob.size())
        {
            logWarning("Attempting to set new default property blob for Material that does not match existing blob size.");
            return false;
        }

        m_defaultPropertyBlob.clear();
        m_defaultPropertyBlob.insert(m_defaultPropertyBlob.begin(), defaultBlob.begin(), defaultBlob.end());

        return true;
    }

    void MaterialProperties::setCurrentFrame(uint32_t currFrame) noexcept
    {
        m_currFrame = currFrame;
    }

    void MaterialProperties::allocateBlock() noexcept
    {
        m_propertyBlocks.push_back(std::make_unique<MaterialPropertyBlock>());
        auto& newBlock = m_propertyBlocks.back();

        newBlock->data.resize(m_slotSizeBytes * MaterialSlotsPerBlock, std::byte{ 0 });
        newBlock->slots.resize(MaterialSlotsPerBlock);
        newBlock->vacantSlotCount = MaterialSlotsPerBlock;
        newBlock->dirtyFrameCount = m_framesInFlight;
    }

    bool MaterialPropertyBlock::acquireSlot(uint32_t slotSize, uint32_t frame, uint32_t framesInFlight, uint32_t& localSlotIndex, uint32_t& localSlotVersion, std::span<std::byte const> defaultBlob) noexcept
    {
        if (vacantSlotCount == 0u)
        {
            return false;
        }

        for (localSlotIndex = 0u; localSlotIndex < MaterialSlotsPerBlock; ++localSlotIndex)
        {
            if (!slots[localSlotIndex].occupied)
            {
                break;
            }
        }

        if (localSlotIndex == MaterialSlotsPerBlock)
        {
            // Shouldn't get here ...
            return false;
        }

        slots[localSlotIndex].occupied = true;
        slots[localSlotIndex].lastActiveFrame = frame;

        localSlotVersion = ++slots[localSlotIndex].version;
        vacantSlotCount = (vacantSlotCount == 0u ? 0u : (vacantSlotCount - 1u));

        std::memcpy(data.data() + (slotSize * localSlotIndex), defaultBlob.data(), defaultBlob.size_bytes());
        dirtyFrameCount = framesInFlight;

        return true;
    }

    MaterialPropertySlotId MaterialProperties::allocateSlot() noexcept
    {
        if (!m_ready)
        {
            std::scoped_lock lock{ m_deferredWriteMutex };
            m_deferredSlotAllocationCount++;

            return MaterialPropertySlotId{
                .index = (m_deferredSlotAllocationCount - 1),
                .version = 1u
            };
        }

        if (m_slotSizeBytes == 0u)
        {
            // A material with no property block is legitimate but we can't allocate a slot for it.
            return {};
        }

        uint32_t localSlotIndex = 0u;
        uint32_t localSlotVersion = 0u;

        for (uint32_t i = 0u; i < static_cast<uint32_t>(m_propertyBlocks.size()); ++i)
        {
            if (m_propertyBlocks[i]->acquireSlot(m_slotSizeBytes, m_currFrame, m_framesInFlight, localSlotIndex, localSlotVersion, m_defaultPropertyBlob))
            {
                return MaterialPropertySlotId{
                    .index = ((MaterialSlotsPerBlock * i) + localSlotIndex),
                    .version = localSlotVersion
                };
            }
        }

        allocateBlock();

        if (m_propertyBlocks.back()->acquireSlot(m_slotSizeBytes, m_currFrame, m_framesInFlight, localSlotIndex, localSlotVersion, m_defaultPropertyBlob))
        {
            return MaterialPropertySlotId{
                .index = ((MaterialSlotsPerBlock * static_cast<uint32_t>(m_propertyBlocks.size() - 1)) + localSlotIndex),
                .version = localSlotVersion
            };
        }
        else
        {
            // This shouldn't be possible, but log just in case ...
            logWarning("Failed to acquire new material slot.");
            return {};
        }
    }

    uint32_t MaterialProperties::getSlotIndex(MaterialPropertySlotId slotId) const noexcept
    {
        uint32_t blockIndex, localSlot, slotVersion;

        if (getBlockLocalSlot(slotId, blockIndex, localSlot, slotVersion, true))
        {
            auto& slot = m_propertyBlocks[blockIndex]->slots[localSlot];
            return (slot.frequentGlobalSlot == constants::uint32_null_index ? slotId.index : slot.frequentGlobalSlot);
        }

        return constants::uint32_null_index;
    }

    void MaterialProperties::markSlotActive(MaterialPropertySlotId slot) noexcept
    {
        uint32_t blockIndex, localSlotIndex, localSlotVersion;

        if (slot.isValid() && getBlockLocalSlot(slot, blockIndex, localSlotIndex, localSlotVersion, true))
        {
            m_propertyBlocks[blockIndex]->slots[localSlotIndex].lastActiveFrame = m_currFrame;
        }
    }

    void MaterialProperties::markAllBlocksDirty() noexcept
    {
        for (auto& propertyBlock : m_propertyBlocks)
        {
            propertyBlock->dirtyFrameCount = m_framesInFlight;
        }
    }

    uint32_t MaterialProperties::getFrequentUpdateSlot(MaterialPropertySlotId slotId) noexcept
    {
        uint32_t blockIndex, localSlot, slotVersion;

        if (getBlockLocalSlot(slotId, blockIndex, localSlot, slotVersion, true))
        {
            auto& slot = m_propertyBlocks[blockIndex]->slots[localSlot];

            if (slot.isInFrequentUpdateBlock)
            {
                return slot.frequentGlobalSlot;
            }
        }

        return constants::uint32_null_index;
    }

    void MaterialProperties::rebuildFrequentUpdateBlock() noexcept
    {
        if (m_frequentUpdateBlock.residents.empty())
        {
            return;
        }

        const uint32_t frequentUpdateBlockFirstIndex = static_cast<uint32_t>(m_propertyBlocks.size()) * MaterialSlotsPerBlock;
        uint32_t blockIndex, localSlot;

        m_frequentUpdateBlock.data.resize(m_frequentUpdateBlock.residents.size() * m_slotSizeBytes, std::byte{ 0 });

        // For each resident, copy its slot into the frequentUpdatBlock data buffer.
        for (uint32_t i = 0u; i < static_cast<uint32_t>(m_frequentUpdateBlock.residents.size()); ++i)
        {
            const auto resident = m_frequentUpdateBlock.residents[i];
            std::byte* residentDataPtr = getSlotDataPtr({ resident }, blockIndex, localSlot, false);

            if (residentDataPtr != nullptr)
            {
                m_propertyBlocks[blockIndex]->slots[localSlot].frequentGlobalSlot = frequentUpdateBlockFirstIndex + i;
                memcpy(m_frequentUpdateBlock.data.data() + (i * m_slotSizeBytes), residentDataPtr, m_slotSizeBytes);
            }
        }
    }

    void MaterialProperties::upgradeSlotToFrequentBlock(MaterialPropertySlotId slotId) noexcept
    {
        uint32_t blockIndex, localSlot, slotVersion;

        if (getBlockLocalSlot(slotId, blockIndex, localSlot, slotVersion, true))
        {
            auto& slot = m_propertyBlocks[blockIndex]->slots[localSlot];

            if (!slot.isInFrequentUpdateBlock)
            {
                slot.isInFrequentUpdateBlock = true;
                m_frequentUpdateBlock.residents.push_back(slotId.index);
            }
        }
    }

    bool MaterialProperties::gatherFrequentUpdateBlockPointer(MaterialPropertyBlockPointer& blockPointer) noexcept
    {
        if (m_frequentUpdateBlock.residents.empty())
        {
            return false;
        }

        blockPointer.sourcePtr = m_frequentUpdateBlock.data;
        blockPointer.blockOffset = static_cast<uint32_t>(m_propertyBlocks.size()) * MaterialSlotsPerBlock * m_slotSizeBytes;

        return true;
    }

    void MaterialProperties::freeSlots() noexcept
    {
        auto downgradeSlotFromFrequentUpdateBlock = [&](uint32_t globalSlotIndex, MaterialPropertyBlock& block, MaterialPropertySlot& slot) noexcept -> void
        {
            m_frequentUpdateBlock.removeResident(globalSlotIndex);

            slot.consecutiveWriteFrames = 0u;
            slot.frequentGlobalSlot = constants::uint32_null_index;
            slot.isInFrequentUpdateBlock = false;
            block.dirtyFrameCount = m_framesInFlight;                   // Data in the non-frequent slot on the GPU may be stale. Force a refresh.
        };

        for (uint32_t i = 0u; i < static_cast<uint32_t>(m_propertyBlocks.size()); ++i)
        {
            auto& block = m_propertyBlocks[i];

            for (uint32_t j = (m_currFrame % MaterialSlotExpirationFrames); j < MaterialSlotsPerBlock; j += MaterialSlotExpirationFrames)       // Stagger only check 1/8 slots per frame
            {
                auto& slot = block->slots[j];
                const uint32_t globalSlotIndex = (MaterialSlotsPerBlock * i) + j;

                // If the slot is labelled active but hasn't been used, then mark it as vacant so it can be reused.
                if (slot.occupied)
                {
                    if ((slot.lastActiveFrame + MaterialSlotExpirationFrames) < m_currFrame)
                    {
                        // Reset the slot tracking
                        slot.occupied = false;
                        slot.consecutiveWriteFrames = 0u;
                        slot.lastActiveFrame = 0u;
                        slot.lastWriteFrame = 0u;
                        slot.version++;
                        block->vacantSlotCount++;

                        if (slot.isInFrequentUpdateBlock)
                        {
                            downgradeSlotFromFrequentUpdateBlock(globalSlotIndex, *block, slot);
                        }
                    }
                    else if (slot.isInFrequentUpdateBlock && ((m_currFrame - slot.lastWriteFrame) >= MaterialSlotDowngradeFromFrequentFrames))
                    {
                        downgradeSlotFromFrequentUpdateBlock(globalSlotIndex, *block, slot);
                    }
                }
            }
        }
    }

    uint32_t MaterialProperties::individualSlotMemoryRequirements() const noexcept
    {
        return m_slotSizeBytes;
    }

    size_t MaterialProperties::totalMemoryRequirements() const noexcept
    {
        return (m_slotSizeBytes * MaterialSlotsPerBlock * m_propertyBlocks.size()) + (m_slotSizeBytes * m_frequentUpdateBlock.residents.size());
    }

    uint32_t MaterialProperties::propertyCount() const noexcept
    {
        return static_cast<uint32_t>(m_properties.size());
    }

    void MaterialProperties::gatherDirtyBlocks(std::vector<MaterialPropertyBlockPointer>& dirtyBlocks) noexcept
    {
        dirtyBlocks.clear();
        dirtyBlocks.reserve(m_propertyBlocks.size());

        for (uint32_t i = 0u; i < static_cast<uint32_t>(m_propertyBlocks.size()); ++i)
        {
            if (m_propertyBlocks[i]->dirtyFrameCount > 0u)
            {
                dirtyBlocks.push_back(MaterialPropertyBlockPointer{
                    .sourcePtr = m_propertyBlocks[i]->data,
                    .blockOffset = i * MaterialSlotsPerBlock * m_slotSizeBytes
                });
            }
        }
    }

    void MaterialProperties::clearDirtyBlocks() noexcept
    {
        for (auto& propertyBlock : m_propertyBlocks)
        {
            propertyBlock->dirtyFrameCount = (propertyBlock->dirtyFrameCount == 0u ? 0u : propertyBlock->dirtyFrameCount - 1u);
        }
    }

    bool MaterialProperties::getBlockLocalSlot(MaterialPropertySlotId slotId, uint32_t& blockIndex, uint32_t& localSlot, uint32_t& slotVersion, bool validateVersion) const noexcept
    {
        if (static_cast<size_t>(slotId.index) >= (m_propertyBlocks.size() * MaterialSlotsPerBlock))
        {
            return false;
        }

        blockIndex = slotId.index / MaterialSlotsPerBlock;
        localSlot = slotId.index % MaterialSlotsPerBlock;
        slotVersion = m_propertyBlocks[blockIndex]->slots[localSlot].version;

        return !validateVersion || (slotId.version == slotVersion);
    }

    std::byte* MaterialProperties::getSlotDataPtr(MaterialPropertySlotId slotId, uint32_t& blockIndex, uint32_t& localSlot, bool validateVersion) const noexcept
    {
        uint32_t localSlotVersion;

        if (getBlockLocalSlot(slotId, blockIndex, localSlot, localSlotVersion, validateVersion))
        {
            return (m_propertyBlocks[blockIndex]->data.data() + (localSlot * m_slotSizeBytes));
        }

        return nullptr;
    }

    ResourceProperty const* MaterialProperties::getReflectedProperty(StringId property) const noexcept
    {
        auto find = m_propertyMap.find(property);

        if (find == m_propertyMap.end())
        {
            return nullptr;
        }

        return &m_properties[find->second];
    }

    bool MaterialProperties::deferSetData(DeferredPropertyWriteType type, StringId propertyId, ValidPropertyType const& value, MaterialPropertySlotId slotId, bool defaultValue) noexcept
    {
        std::scoped_lock lock{ m_deferredWriteMutex };
        m_deferredWriteRequests.emplace_back();
        auto* request = &m_deferredWriteRequests.back();

        request->propertyId = propertyId;
        request->slotId = slotId;
        request->type = type;
        request->value = value;
        request->defaultValue = defaultValue;

        return true;
    }

    void MaterialProperties::processDeferredDataSet(DeferredDataSetRequest const& request) noexcept
    {
        switch (request.type)
        {
        case DeferredPropertyWriteType::Bool:
            if (auto* value = std::get_if<bool>(&request.value); value != nullptr) { setBool(request.propertyId, *value, request.slotId, request.defaultValue); }
            break;
        case DeferredPropertyWriteType::Int32:
            if (auto* value = std::get_if<int32_t>(&request.value); value != nullptr) { setInt32(request.propertyId, *value, request.slotId, request.defaultValue); }
            break;
        case DeferredPropertyWriteType::Uint32:
            if (auto* value = std::get_if<uint32_t>(&request.value); value != nullptr) { setUint32(request.propertyId, *value, request.slotId, request.defaultValue); }
            break;
        case DeferredPropertyWriteType::Float:
            if (auto* value = std::get_if<float>(&request.value); value != nullptr) { setFloat(request.propertyId, *value, request.slotId, request.defaultValue); }
            break;
        case DeferredPropertyWriteType::Double:
            if (auto* value = std::get_if<double>(&request.value); value != nullptr) { setDouble(request.propertyId, *value, request.slotId, request.defaultValue); }
            break;
        case DeferredPropertyWriteType::Vec2:
            if (auto* value = std::get_if<vec2>(&request.value); value != nullptr) { setVec2(request.propertyId, *value, request.slotId, request.defaultValue); }
            break;
        case DeferredPropertyWriteType::Vec3:
            if (auto* value = std::get_if<vec3>(&request.value); value != nullptr) { setVec3(request.propertyId, *value, request.slotId, request.defaultValue); }
            break;
        case DeferredPropertyWriteType::Vec4:
            if (auto* value = std::get_if<vec4>(&request.value); value != nullptr) { setVec4(request.propertyId, *value, request.slotId, request.defaultValue); }
            break;
        case DeferredPropertyWriteType::Color:
            if (auto* value = std::get_if<color>(&request.value); value != nullptr) { setColor(request.propertyId, *value, request.slotId, request.defaultValue); }
            break;
        case DeferredPropertyWriteType::Mat3:
            if (auto* value = std::get_if<mat3>(&request.value); value != nullptr) { setMat3(request.propertyId, *value, request.slotId, request.defaultValue); }
            break;
        case DeferredPropertyWriteType::Mat4:
            if (auto* value = std::get_if<mat4>(&request.value); value != nullptr) { setMat4(request.propertyId, *value, request.slotId, request.defaultValue); }
            break;

        case DeferredPropertyWriteType::Texture:
            if (auto* value = std::get_if<TextureHandle>(&request.value); value != nullptr) { setTexture(request.propertyId, *value, request.slotId, request.defaultValue); }
            break;

        default:
            break;
        }
    }

    bool MaterialProperties::setData(uint32_t propertyOffset, uint32_t propertySize, void const* propertyData, MaterialPropertySlotId slotId, bool defaultValue) noexcept
    {
        if (defaultValue)
        {
            if ((propertyOffset + propertySize) > static_cast<uint32_t>(m_defaultPropertyBlob.size()))
            {
                return false;       // out-of-bounds
            }

            std::memcpy(m_defaultPropertyBlob.data() + propertyOffset, propertyData, propertySize);

            return true;
        }
        else
        {
            uint32_t blockIndex, localSlot;
            std::byte* slotDataPtr = getSlotDataPtr(slotId, blockIndex, localSlot, true);

            if (slotDataPtr == nullptr)
            {
                return false;
            }

            std::memcpy(slotDataPtr + propertyOffset, propertyData, static_cast<size_t>(propertySize));
            auto& slotRef = m_propertyBlocks[blockIndex]->slots[localSlot];

            if (slotRef.lastWriteFrame == (m_currFrame - 1u))
            {
                slotRef.consecutiveWriteFrames++;
            }
            else if (slotRef.lastWriteFrame != m_currFrame)
            {
                slotRef.consecutiveWriteFrames = 0u;
            }

            slotRef.lastWriteFrame = m_currFrame;

            if (!slotRef.isInFrequentUpdateBlock)
            {
                m_propertyBlocks[blockIndex]->dirtyFrameCount = m_framesInFlight;

                if (m_enabledTier3DataSeparation && (slotRef.consecutiveWriteFrames >= MaterialSlotUpgradeToFrequentFrames))
                {
                    DeferredMaterialCommands::enqueueUpgradeSlotCommand(UpdateSlotToFrequentBlockCommand{
                        .handle = m_materialHandle,
                        .slot = slotId
                    });
                }
            }

            return true;
        }
    }

    bool MaterialProperties::setBool(StringId property, bool value, MaterialPropertySlotId slot, bool defaultValue) noexcept
    {
        if (!m_ready)
        {
            return deferSetData(DeferredPropertyWriteType::Bool, property, value, slot, defaultValue);
        }

        auto* reflectedProperty = getReflectedProperty(property);

        if (reflectedProperty == nullptr)
        {
            return false;
        }

        if ((reflectedProperty->variable.scalarType != ShaderScalarType::Bool) ||
            (reflectedProperty->variable.scalarSize != sizeof(uint32_t)) ||
            (reflectedProperty->variable.componentCount != 1u))
        {
            return false;
        }

        // bool on the cpu is 1 byte, but on the gpu it is 4 bytes.
        const uint32_t value32 = (value ? 1u : 0u);
        return setData(reflectedProperty->offset, reflectedProperty->variable.scalarSize * reflectedProperty->variable.componentCount, &value32, slot, defaultValue);
    }

    bool MaterialProperties::setBool(StringId property, uint8_t value, MaterialPropertySlotId slot, bool defaultValue) noexcept
    {
        return setBool(property, (value == 0 ? false : true), slot, defaultValue);
    }

    bool MaterialProperties::setInt32(StringId property, int32_t value, MaterialPropertySlotId slot, bool defaultValue) noexcept
    {
        if (!m_ready)
        {
            return deferSetData(DeferredPropertyWriteType::Int32, property, value, slot, defaultValue);
        }

        auto* reflectedProperty = getReflectedProperty(property);

        if (reflectedProperty == nullptr)
        {
            return false;
        }

        if ((reflectedProperty->variable.scalarType != ShaderScalarType::Integer) ||
            (reflectedProperty->variable.scalarSize != sizeof(int32_t)) ||
            (reflectedProperty->variable.componentCount != 1u))
        {
            return false;
        }

        if (has_any(reflectedProperty->variable.flag, ShaderVariableFlagBits::Unsigned))
        {
            // It is actually an unsigned integer.
            return false;
        }

        return setData(reflectedProperty->offset, reflectedProperty->variable.scalarSize * reflectedProperty->variable.componentCount, &value, slot, defaultValue);
    }

    bool MaterialProperties::setUint32(StringId property, uint32_t value, MaterialPropertySlotId slot, bool defaultValue) noexcept
    {
        if (!m_ready)
        {
            return deferSetData(DeferredPropertyWriteType::Uint32, property, value, slot, defaultValue);
        }

        auto* reflectedProperty = getReflectedProperty(property);

        if (reflectedProperty == nullptr)
        {
            return false;
        }

        if ((reflectedProperty->variable.scalarType != ShaderScalarType::Integer) || 
            (reflectedProperty->variable.scalarSize != sizeof(uint32_t)) ||
            (reflectedProperty->variable.componentCount != 1u))
        {
            return false;
        }

        if (!has_any(reflectedProperty->variable.flag, ShaderVariableFlagBits::Unsigned))
        {
            // It is actually a signed integer.
            return false;
        }

        return setData(reflectedProperty->offset, reflectedProperty->variable.scalarSize * reflectedProperty->variable.componentCount, &value, slot, defaultValue);
    }

    bool MaterialProperties::setFloat(StringId property, float value, MaterialPropertySlotId slot, bool defaultValue) noexcept
    {
        if (!m_ready)
        {
            return deferSetData(DeferredPropertyWriteType::Float, property, value, slot, defaultValue);
        }

        auto* reflectedProperty = getReflectedProperty(property);

        if (reflectedProperty == nullptr)
        {
            return false;
        }

        if ((reflectedProperty->variable.scalarType != ShaderScalarType::Float) ||
            (reflectedProperty->variable.scalarSize != sizeof(float)) ||
            (reflectedProperty->variable.componentCount != 1u))
        {
            return false;
        }

        return setData(reflectedProperty->offset, reflectedProperty->variable.scalarSize * reflectedProperty->variable.componentCount, &value, slot, defaultValue);
    }

    bool MaterialProperties::setDouble(StringId property, double value, MaterialPropertySlotId slot, bool defaultValue) noexcept
    {
        if (!m_ready)
        {
            return deferSetData(DeferredPropertyWriteType::Double, property, value, slot, defaultValue);
        }

        auto* reflectedProperty = getReflectedProperty(property);

        if (reflectedProperty == nullptr)
        {
            return false;
        }

        if ((reflectedProperty->variable.scalarType != ShaderScalarType::Float) ||
            (reflectedProperty->variable.scalarSize != sizeof(double)) ||
            (reflectedProperty->variable.componentCount != 1u))
        {
            return false;
        }

        return setData(reflectedProperty->offset, reflectedProperty->variable.scalarSize * reflectedProperty->variable.componentCount, &value, slot, defaultValue);
    }

    bool MaterialProperties::setVec2(StringId property, vec2 value, MaterialPropertySlotId slot, bool defaultValue) noexcept
    {
        if (!m_ready)
        {
            return deferSetData(DeferredPropertyWriteType::Vec2, property, value, slot, defaultValue);
        }

        auto* reflectedProperty = getReflectedProperty(property);

        if (reflectedProperty == nullptr)
        {
            return false;
        }

        static_assert(sizeof(vec2) == (sizeof(float) * 2));

        if ((reflectedProperty->variable.scalarType != ShaderScalarType::Float) ||
            (reflectedProperty->variable.scalarSize != sizeof(float)) ||
            (reflectedProperty->variable.componentCount != 2u))
        {
            return false;
        }

        return setData(reflectedProperty->offset, reflectedProperty->variable.scalarSize * reflectedProperty->variable.componentCount, &value, slot, defaultValue);
    }

    bool MaterialProperties::setVec3(StringId property, vec3 value, MaterialPropertySlotId slot, bool defaultValue) noexcept
    {
        if (!m_ready)
        {
            return deferSetData(DeferredPropertyWriteType::Vec3, property, value, slot, defaultValue);
        }

        auto* reflectedProperty = getReflectedProperty(property);

        if (reflectedProperty == nullptr)
        {
            return false;
        }

        static_assert(sizeof(vec3) == (sizeof(float) * 3));

        if ((reflectedProperty->variable.scalarType != ShaderScalarType::Float) ||
            (reflectedProperty->variable.scalarSize != sizeof(float)) ||
            (reflectedProperty->variable.componentCount != 3u))
        {
            return false;
        }

        return setData(reflectedProperty->offset, reflectedProperty->variable.scalarSize * reflectedProperty->variable.componentCount, &value, slot, defaultValue);
    }

    bool MaterialProperties::setVec4(StringId property, vec4 const& value, MaterialPropertySlotId slot, bool defaultValue) noexcept
    {
        if (!m_ready)
        {
            return deferSetData(DeferredPropertyWriteType::Vec4, property, value, slot, defaultValue);
        }

        auto* reflectedProperty = getReflectedProperty(property);

        if (reflectedProperty == nullptr)
        {
            return false;
        }

        static_assert(sizeof(vec4) == (sizeof(float) * 4));

        if ((reflectedProperty->variable.scalarType != ShaderScalarType::Float) ||
            (reflectedProperty->variable.scalarSize != sizeof(float)) ||
            (reflectedProperty->variable.componentCount != 4u))
        {
            return false;
        }

        return setData(reflectedProperty->offset, reflectedProperty->variable.scalarSize * reflectedProperty->variable.componentCount, &value, slot, defaultValue);
    }

    bool MaterialProperties::setColor(StringId property, color const& value, MaterialPropertySlotId slot, bool defaultValue) noexcept
    {
        if (!m_ready)
        {
            return deferSetData(DeferredPropertyWriteType::Color, property, value, slot, defaultValue);
        }

        auto* reflectedProperty = getReflectedProperty(property);

        if (reflectedProperty == nullptr)
        {
            return false;
        }

        static_assert(sizeof(color) == (sizeof(float) * 4));

        if ((reflectedProperty->variable.scalarType != ShaderScalarType::Float) ||
            (reflectedProperty->variable.scalarSize != sizeof(float)) ||
            ((reflectedProperty->variable.componentCount != 3u) && (reflectedProperty->variable.componentCount != 4u)))      // accept both RGB and RBA (float3 and float4)
        {
            return false;
        }

        return setData(reflectedProperty->offset, reflectedProperty->variable.scalarSize * reflectedProperty->variable.componentCount, &value, slot, defaultValue);
    }

    bool MaterialProperties::setMat3(StringId property, mat3 const& value, MaterialPropertySlotId slot, bool defaultValue) noexcept
    {
        if (!m_ready)
        {
            return deferSetData(DeferredPropertyWriteType::Mat3, property, value, slot, defaultValue);
        }

        auto* reflectedProperty = getReflectedProperty(property);

        if (reflectedProperty == nullptr)
        {
            return false;
        }

        static_assert(sizeof(mat3) == (sizeof(float) * 9));

        if ((reflectedProperty->variable.scalarType != ShaderScalarType::Float) ||
            (reflectedProperty->variable.scalarSize != sizeof(float)) ||
            (reflectedProperty->variable.componentCount != 9u))
        {
            return false;
        }

        const uint32_t matStride = reflectedProperty->variable.matrixStride;

        if (matStride == 12u)
        {
            return setData(reflectedProperty->offset, reflectedProperty->variable.scalarSize * reflectedProperty->variable.componentCount, &value, slot, defaultValue);
        }
        else if (matStride == 16u)      // 4 bytes padding at the end of each column
        {
            const uint32_t colSize = static_cast<uint32_t>(sizeof(float) * 3);

            return
                setData(reflectedProperty->offset + (matStride * 0u), colSize, value[0], slot, defaultValue) &&
                setData(reflectedProperty->offset + (matStride * 1u), colSize, value[1], slot, defaultValue) &&
                setData(reflectedProperty->offset + (matStride * 2u), colSize, value[2], slot, defaultValue);
        }
        else
        {
            return false;
        }
    }

    bool MaterialProperties::setMat4(StringId property, mat4 const& value, MaterialPropertySlotId slot, bool defaultValue) noexcept
    {
        if (!m_ready)
        {
            return deferSetData(DeferredPropertyWriteType::Mat4, property, value, slot, defaultValue);
        }

        auto* reflectedProperty = getReflectedProperty(property);

        if (reflectedProperty == nullptr)
        {
            return false;
        }

        static_assert(sizeof(mat4) == (sizeof(float) * 16));

        if ((reflectedProperty->variable.scalarType != ShaderScalarType::Float) ||
            (reflectedProperty->variable.scalarSize != sizeof(float)) ||
            (reflectedProperty->variable.componentCount != 16u) ||
            (reflectedProperty->variable.matrixStride != 16u))
        {
            return false;
        }

        return setData(reflectedProperty->offset, reflectedProperty->variable.scalarSize * reflectedProperty->variable.componentCount, &value, slot, defaultValue);
    }

    bool MaterialProperties::setTexture(StringId property, TextureHandle handle, MaterialPropertySlotId slot, bool defaultValue) noexcept
    {
        if (m_pObjectPool == nullptr)
        {
            return false;
        }

        Texture* texture = m_pObjectPool->getTexture(handle);

        return setTexture(property, texture, slot, defaultValue);
    }

    bool MaterialProperties::setTexture(StringId property, Texture* texture, MaterialPropertySlotId slot, bool defaultValue) noexcept
    {
        if (texture == nullptr)
        {
            return false;
        }

        if (!m_ready)
        {
            return deferSetData(DeferredPropertyWriteType::Texture, property, texture->getHandle(), slot, defaultValue);
        }

        auto* reflectedProperty = getReflectedProperty(property);

        if (reflectedProperty == nullptr)
        {
            return false;
        }

        // Is this an index into our global texture table?
        if ((reflectedProperty->variable.scalarType == ShaderScalarType::Integer) &&
            (reflectedProperty->variable.scalarSize == sizeof(uint32_t)) &&
            (reflectedProperty->variable.componentCount == 1u))
        {
            uint32_t textureIndex = static_cast<uint32_t>(TextureTableReservedIndices::Pink);

            if (texture != nullptr)
            {
                const auto& textureDescriptor = texture->getDescriptor();

                if (textureDescriptor.textureInfo.residesInTextureTable)
                {
                    textureIndex = texture->getTextureTableIndex();
                }
                else
                {
                    logError("Attempting to set global texture table index for material but the provided texture '", textureDescriptor.objectInfo.name, "' does not reside in the global texture table.");
                }
            }
            else
            {
                logError("Attempting to set global texture table index for material but the provided texture does not exist.");
            }

            uint32_t samplerIndex = static_cast<uint32_t>(SamplerPredefines::LinearRepeatAniso);        // Oblique surfaces (floors, etc.) stay sharper compared to LinearRepeat at nearly no extra cost.

            // ... todo specify sampler in material ...

            const uint32_t packedTextureSamplerIndex = packTextureSlotSamplerIndex(textureIndex, samplerIndex);

            return setData(reflectedProperty->offset, reflectedProperty->variable.scalarSize * reflectedProperty->variable.componentCount, &packedTextureSamplerIndex, slot, defaultValue);
        }
        // Is this a non-global texture table texture? (TODO)
        else
        {
            logWarning("Attempting to set non-global texture table texture in material. This is currently not yet supported.");
            return false;
        }

        return false;
    }

    bool MaterialProperties::setTextureIndex(StringId property, uint32_t index, MaterialPropertySlotId slot, bool defaultValue) noexcept
    {
        auto* reflectedProperty = getReflectedProperty(property);

        if (reflectedProperty == nullptr)
        {
            return false;
        }

        // Is this an index into our global texture table?
        if ((reflectedProperty->variable.scalarType == ShaderScalarType::Integer) &&
            (reflectedProperty->variable.scalarSize == sizeof(uint32_t)) &&
            (reflectedProperty->variable.componentCount == 1u))
        {
            uint32_t samplerIndex = static_cast<uint32_t>(SamplerPredefines::LinearRepeat);
            // ... todo specify sampler in material ...
            const uint32_t packedTextureSamplerIndex = packTextureSlotSamplerIndex(index, samplerIndex);

            return setData(reflectedProperty->offset, reflectedProperty->variable.scalarSize * reflectedProperty->variable.componentCount, &packedTextureSamplerIndex, slot, defaultValue);
        }
        else
        {
            return false;
        }
    }

    void MaterialProperties::setReady() noexcept
    {
        if (m_ready)
        {
            return;
        }

        m_ready = true;
        createInfos();

        for (auto& writeRequest : m_deferredWriteRequests)
        {
            if (writeRequest.defaultValue)
            {
                processDeferredDataSet(writeRequest);
            }
        }
        
        while (m_deferredSlotAllocationCount > 0u)
        {
            std::ignore = allocateSlot();
            m_deferredSlotAllocationCount--;
        }

        for (auto& writeRequest : m_deferredWriteRequests)
        {
            if (!writeRequest.defaultValue)
            {
                processDeferredDataSet(writeRequest);
            }
        }
    }

    bool MaterialProperties::isReady() const noexcept
    {
        return m_ready;
    }

    void MaterialProperties::markAsColor(StringId property) noexcept
    {
        m_colors.push_back(property);
    }

    void MaterialProperties::markAsInteger(StringId property) noexcept
    {
        m_integers.push_back(property);
    }

    void MaterialProperties::createInfos() noexcept
    {
        m_infos.clear();

        for (ResourceProperty const& property : m_properties)
        {
            ShaderVariable const& variable = property.variable;

            const bool isColor = std::ranges::contains(m_colors, property.hashedName);

            if (has_any(variable.flag, ShaderVariableFlagBits::Array) || has_any(variable.flag, ShaderVariableFlagBits::Matrix) || (variable.scalarSize != sizeof(float)))
            {
                continue;
            }

            std::optional<FieldKind> kind{};

            if (variable.scalarType == ShaderScalarType::Float)
            {
                switch (variable.componentCount)
                {
                case 1u: kind = FieldKind::Float; break;
                case 2u: kind = FieldKind::Vec2; break;
                case 3u: kind = (isColor ? FieldKind::Color : FieldKind::Vec3); break;
                case 4u: kind = (isColor ? FieldKind::Color : FieldKind::Vec4); break;
                default: break;
                }
            }
            else if (variable.componentCount == 1u)
            {
                if (variable.scalarType == ShaderScalarType::Bool)
                {
                    kind = FieldKind::Bool;
                }
                else if (variable.scalarType == ShaderScalarType::Integer)
                {
                    if (!has_any(variable.flag, ShaderVariableFlagBits::Unsigned))
                    {
                        kind = FieldKind::Int32;
                    }
                    else if (std::ranges::contains(m_integers, property.hashedName))
                    {
                        kind = FieldKind::UInt32;
                    }
                }
            }

            if (kind.has_value())
            {
                m_infos.push_back(MaterialPropertyInfo{ .name = property.name, .id = property.hashedName, .kind = *kind });
            }
        }
    }

    std::span<MaterialPropertyInfo const> MaterialProperties::getInfos() const noexcept
    {
        return m_infos;
    }

    std::optional<MaterialValue> MaterialProperties::getDefaultValue(StringId property) const noexcept
    {
        const auto info = std::ranges::find(m_infos, property, &MaterialPropertyInfo::id);

        if (info == m_infos.end())
        {
            return std::nullopt;
        }

        const auto read = [this, property]<typename T>(T value)
            {
                ResourceProperty const* reflected = getReflectedProperty(property);
                const size_t size = (std::min)(static_cast<size_t>(reflected->variable.scalarSize) * reflected->variable.componentCount, sizeof(T));

                std::memcpy(&value, m_defaultPropertyBlob.data() + reflected->offset, size);
                return value;
            };

        switch (info->kind)
        {
        case FieldKind::Bool: return (read(uint32_t{ 0u }) != 0u);              // 4 bytes on the GPU
        case FieldKind::Int32: return read(int32_t{ 0 });
        case FieldKind::UInt32: return read(uint32_t{ 0u });
        case FieldKind::Float: return read(0.0f);
        case FieldKind::Vec2: return read(vec2{});
        case FieldKind::Vec3: return read(vec3{});
        case FieldKind::Vec4: return read(vec4{});
        case FieldKind::Color: return read(color{ 0.0f, 0.0f, 0.0f, 1.0f });    // The alpha is not in the shader if it only has three components
        default: return std::nullopt;
        }
    }

    bool MaterialProperties::setValue(StringId property, MaterialValue const& value, MaterialPropertySlotId slot) noexcept
    {
        switch (value.getKind())
        {
        case FieldKind::Bool: return setBool(property, *value.get<bool>(), slot, false);
        case FieldKind::Int32: return setInt32(property, *value.get<int32_t>(), slot, false);
        case FieldKind::UInt32: return std::ranges::contains(m_integers, property) && setUint32(property, *value.get<uint32_t>(), slot, false);
        case FieldKind::Float: return setFloat(property, *value.get<float>(), slot, false);
        case FieldKind::Vec2: return setVec2(property, *value.get<vec2>(), slot, false);
        case FieldKind::Vec3: return setVec3(property, *value.get<vec3>(), slot, false);
        case FieldKind::Vec4: return setVec4(property, *value.get<vec4>(), slot, false);
        case FieldKind::Color: return setColor(property, *value.get<color>(), slot, false);
        default: return false;
        }
    }

    bool MaterialProperties::resetSlot(MaterialPropertySlotId slot) noexcept
    {
        return m_ready && setData(0u, static_cast<uint32_t>(m_defaultPropertyBlob.size()), m_defaultPropertyBlob.data(), slot, false);
    }

    void FrequentUpdateBlock::removeResident(uint32_t slot) noexcept
    {
        std::erase(residents, slot);
    }
}