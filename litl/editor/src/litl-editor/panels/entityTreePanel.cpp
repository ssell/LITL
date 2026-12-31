#include <algorithm>
#include <format>
#include <string_view>
#include <imgui.h>

#include "litl-editor/panels/entityTreePanel.hpp"
#include "litl-core/assert.hpp"
#include "litl-core/services/serviceProvider.hpp"
#include "litl-ecs/world.hpp"
#include "litl-engine/assets/assetManager.hpp"
#include "litl-engine/cameras/cameraSettings.hpp"
#include "litl-engine/ecs/components/cameraRef.hpp"
#include "litl-engine/ecs/components/editorOnly.hpp"
#include "litl-engine/ecs/components/meshRef.hpp"
#include "litl-engine/ecs/components/modelInstance.hpp"
#include "litl-engine/ecs/components/modelPart.hpp"
#include "litl-engine/ecs/components/name.hpp"
#include "litl-engine/lights/directional/directionalLight.hpp"
#include "litl-engine/lights/point/pointLight.hpp"
#include "litl-engine/objects/camera.hpp"
#include "litl-engine/objects/objectPool.hpp"
#include "litl-engine/scene/sceneView.hpp"

namespace litl::editor
{
    void EntityTreePanel::setup(ServiceProvider& services) noexcept
    {
        m_pWorld = services.get<World>().get();
        m_pSceneView = services.get<SceneView>().get();
        m_pAssetManager = services.get<AssetManager>().get();
        m_pObjectPool = services.get<ObjectPool>().get();
    }

    void EntityTreePanel::draw(EditorContext& context) noexcept
    {
        ImGui::SetNextWindowPos(ImVec2{ 10.0f, 30.0f }, ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2{ 260.0f, 500.0f }, ImGuiCond_FirstUseEver);

        if (ImGui::Begin(Name, m_pCloseFlag))
        {
            ImGui::Checkbox("Show model parts", &m_showModelParts);
            ImGui::SetItemTooltip("Also list the entities that are created for the nodes of a model.");
            ImGui::Separator();

            // The list is made again for each frame, so there is nothing to keep up to date when entities change.
            std::erase_if(m_openEntities, [this](Entity entity) { return !m_pWorld->isAlive(entity); });

            m_rows.clear();
            m_roots.clear();
            m_pSceneView->getRoots(m_roots);
            addRows(m_roots, 0u);

            if (ImGui::BeginChild("List", ImVec2{ 0.0f, 0.0f }, ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar))
            {
                // Rows are padded instead of having a gap between them, as a click into a gap would clear the selection.
                const ImGuiStyle& style = ImGui::GetStyle();
                ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2{ style.FramePadding.x, style.ItemSpacing.y * 0.5f });
                ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2{ style.ItemSpacing.x, 0.0f });

                // Only the rows that can be seen are drawn, and only those need a label.
                ImGuiListClipper clipper{};
                clipper.Begin(static_cast<int>(m_rows.size()));

                while (clipper.Step())
                {
                    for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i)
                    {
                        drawRow(m_rows[static_cast<size_t>(i)], context);
                    }
                }

                ImGui::PopStyleVar(2);

                if (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::IsAnyItemHovered())
                {
                    context.selectedEntity = Entity::null();
                    context.selectedEntityLabel = "";
                }
            }

            ImGui::EndChild();
        }

        ImGui::End();
    }

    void EntityTreePanel::addRows(std::vector<Entity> const& entities, uint32_t depth) noexcept
    {
        for (const Entity entity : entities)
        {
            if (!isListed(entity))
            {
                continue;
            }

            m_rows.push_back(Row{ .entity = entity, .depth = depth });

            if (m_openEntities.contains(entity))
            {
                std::vector<Entity> children{};
                m_pSceneView->getChildren(entity, children);
                addRows(children, depth + 1u);
            }
        }
    }

    void EntityTreePanel::drawRow(Row const& row, EditorContext& context) noexcept
    {
        const bool hasChildren = hasListedChildren(row.entity);
        const bool wasOpen = hasChildren && m_openEntities.contains(row.entity);
        const float indent = static_cast<float>(row.depth) * ImGui::GetStyle().IndentSpacing;

        // The rows are a flat list, so the tree node itself must not indent what follows.
        ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick | ImGuiTreeNodeFlags_SpanAvailWidth |
            ImGuiTreeNodeFlags_FramePadding;

        if (!hasChildren)
        {
            flags |= ImGuiTreeNodeFlags_Leaf;
        }

        if (row.entity == context.selectedEntity)
        {
            flags |= ImGuiTreeNodeFlags_Selected;
        }

        ImGui::PushID(static_cast<int>(row.entity.index));

        if (indent > 0.0f)
        {
            ImGui::Indent(indent);          // 0 would be replaced by a default
        }

        ImGui::SetNextItemOpen(wasOpen);
        const bool isOpen = ImGui::TreeNodeEx("Entity", flags, "%s", getLabel(row.entity).c_str());

        if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen())
        {
            context.selectedEntity = row.entity;
            context.selectedEntityLabel = getLabel(context.selectedEntity);
        }

        if (indent > 0.0f)
        {
            ImGui::Unindent(indent);
        }

        ImGui::PopID();

        if (hasChildren && (isOpen != wasOpen))
        {
            // Applies to the rows of the next frame
            if (isOpen)
            {
                m_openEntities.insert(row.entity);
            }
            else
            {
                m_openEntities.erase(row.entity);
            }
        }
    }

    bool EntityTreePanel::isListed(Entity entity) const noexcept
    {
        return !m_pWorld->hasComponent<EditorOnly>(entity) && (m_showModelParts || !m_pWorld->hasComponent<ModelPart>(entity));
    }

    bool EntityTreePanel::hasListedChildren(Entity entity) noexcept
    {
        m_children.clear();
        m_pSceneView->getChildren(entity, m_children);
        return std::ranges::any_of(m_children, [this](Entity child) { return isListed(child); });
    }

    std::string EntityTreePanel::getLabel(Entity entity) const noexcept
    {
        if (const auto name = m_pWorld->getComponent<litl::Name>(entity); name.has_value() && !name->value.empty())
        {
            return std::string{ name->value.view() };
        }

        // The key of a model is a path, such as "litl/models/cube".
        const auto getModelName = [this](ModelAssetHandle handle) -> std::string_view
            {
                ModelAsset const* model = m_pAssetManager->getModel(handle);
                const std::string_view key = (model != nullptr) ? std::string_view{ model->key } : std::string_view{};
                return key.empty() ? "Model" : key.substr(key.rfind('/') + 1u);
            };

        std::string_view kind = "Entity";

        if (const auto cameraRef = m_pWorld->getComponent<CameraRef>(entity); cameraRef.has_value())
        {
            Camera const* camera = m_pObjectPool->getCamera(cameraRef->handle);

            if ((camera != nullptr) && !camera->getDescriptor().objectInfo.name.empty())
            {
                return std::string{ camera->getDescriptor().objectInfo.name };
            }

            kind = "Camera";
        }
        else if (m_pWorld->hasComponent<CameraSettings>(entity))
        {
            kind = "Camera";
        }
        else if (m_pWorld->hasComponent<DirectionalLight>(entity))
        {
            kind = "DirectionalLight";
        }
        else if (m_pWorld->hasComponent<PointLight>(entity))
        {
            kind = "PointLight";
        }
        else if (const auto model = m_pWorld->getComponent<ModelInstance>(entity); model.has_value())
        {
            kind = getModelName(model->modelHandle);
        }
        else if (const auto pendingModel = m_pWorld->getComponent<PendingModelInstance>(entity); pendingModel.has_value())
        {
            kind = getModelName(pendingModel->modelHandle);
        }
        else if (const auto failedModel = m_pWorld->getComponent<FailedModelInstance>(entity); failedModel.has_value())
        {
            kind = getModelName(failedModel->modelHandle);
        }
        else if (m_pWorld->hasComponent<MeshRef>(entity))
        {
            kind = "Mesh";
        }

        return std::format("{} {}", kind, entity.index);
    }
}
