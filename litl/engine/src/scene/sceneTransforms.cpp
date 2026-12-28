#include "litl-engine/scene/sceneTransforms.hpp"
#include "litl-core/assert.hpp"
#include "litl-core/constants.hpp"

namespace litl
{
    void SceneTransforms::reserve(uint32_t entityCount) noexcept
    {
        if (entityCount > m_worldMatrices.size())
        {
            m_worldMatrices.resize(entityCount);
            m_previousWorldMatrices.resize(entityCount);
            m_wasReset.resize(entityCount, 0u);
        }
    }

    void SceneTransforms::beginFrame() noexcept
    {
        ++m_frame;
        m_frameResets.clear();

        std::scoped_lock lock(m_pendingResetsMutex);
        m_frameResets.swap(m_pendingResets);
    }

    mat4 SceneTransforms::getWorldMatrix(uint32_t entityGpuIndex) const noexcept
    {
        LITL_ASSERT_MSG((entityGpuIndex < m_worldMatrices.size()), "Out-of-bounds index specified to SceneTransforms::getWorldMatrix", {});
        return m_worldMatrices[entityGpuIndex];
    }

    void SceneTransforms::setWorldMatrix(Entity entity, uint32_t entityGpuIndex, uint32_t parentGpuIndex, mat4 const& worldMatrix) noexcept
    {
        LITL_ASSERT_MSG(!entity.isNull(), "Null entity specified to SceneTransforms::setWorldMatrix", );
        LITL_ASSERT_MSG((entityGpuIndex < m_worldMatrices.size()), "Out-of-bounds index specified to SceneTransforms::setWorldMatrix", );

        if (entity.index >= m_lastTransforms.size())
        {
            m_lastTransforms.resize(static_cast<size_t>(entity.index) + 1u);
        }

        LastTransform& last = m_lastTransforms[entity.index];

        const bool parentWasReset = (parentGpuIndex < m_wasReset.size()) && (m_wasReset[parentGpuIndex] != 0u);
        const bool wasReset = parentWasReset || (!m_frameResets.empty() && m_frameResets.contains(entity));
        const bool wasInPreviousFrame = (last.entity == entity) && ((last.frame + 1u) == m_frame);

        m_worldMatrices[entityGpuIndex] = worldMatrix;
        m_previousWorldMatrices[entityGpuIndex] = (wasInPreviousFrame && !wasReset) ? last.worldMatrix : worldMatrix;
        m_wasReset[entityGpuIndex] = wasReset ? 1u : 0u;

        last = LastTransform{ .worldMatrix = worldMatrix, .entity = entity, .frame = m_frame };
    }

    void SceneTransforms::resetMotion(Entity entity) noexcept
    {
        std::scoped_lock lock(m_pendingResetsMutex);
        m_pendingResets.insert(entity);
    }

    std::span<mat4 const> SceneTransforms::getWorldMatrices() const noexcept
    {
        return m_worldMatrices;
    }

    std::span<mat4 const> SceneTransforms::getPreviousWorldMatrices() const noexcept
    {
        return m_previousWorldMatrices;
    }
}
