#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>

#include <glm/gtc/packing.hpp>

#include "tests.hpp"
#include "litl-core/constants.hpp"
#include "litl-core/file.hpp"
#include "litl-core/math/types.hpp"
#include "litl-engine/objects/material/material.hpp"
#include "litl-engine/lights/lightData.hpp"
#include "litl-engine/render/cameraTargets.hpp"
#include "litl-engine/render/debugView.hpp"
#include "litl-engine/render/renderStructs.hpp"
#include "litl-engine/render/taa.hpp"
#include "litl-import/importService.hpp"

namespace litl::tests
{
    namespace
    {
        // ---------------------------------------------------------------------------------
        // C++ mirrors of the functions in assets/litl/shaders/litl/gbuffer.slang.
        // These check the math and the matrix conventions, not the shader itself. Keep them in sync.
        // ---------------------------------------------------------------------------------

        [[nodiscard]] vec3 unprojectDepth(mat4 const& invMatrix, vec2 uv, float depth) noexcept
        {
            const vec4 position = invMatrix * vec4{ (uv.x() * 2.0f) - 1.0f, (uv.y() * 2.0f) - 1.0f, depth, 1.0f };
            return position.xyz() / position.w();
        }

        [[nodiscard]] vec3 reconstructPositionFromViewDepth(vec2 uv, float viewDepth, mat4 const& projection) noexcept
        {
            // In C++ the first index is the column, but in the shader it is the row.
            const float clipW = (projection[2][3] * viewDepth) + projection[3][3];
            const float clipX = ((uv.x() * 2.0f) - 1.0f) * clipW;
            const float clipY = ((uv.y() * 2.0f) - 1.0f) * clipW;

            return vec3{
                (clipX - (projection[2][0] * viewDepth) - projection[3][0]) / projection[0][0],
                (clipY - (projection[2][1] * viewDepth) - projection[3][1]) / projection[1][1],
                viewDepth
            };
        }

        [[nodiscard]] float signNotZero(float v) noexcept
        {
            return (v >= 0.0f) ? 1.0f : -1.0f;
        }

        [[nodiscard]] vec2 encodeOctahedral(vec3 n) noexcept
        {
            const float sum = std::abs(n.x()) + std::abs(n.y()) + std::abs(n.z());
            const float x = n.x() / sum;
            const float y = n.y() / sum;

            const vec2 e = (n.z() >= 0.0f) ?
                vec2{ x, y } :
                vec2{ (1.0f - std::abs(y)) * signNotZero(x), (1.0f - std::abs(x)) * signNotZero(y) };

            return vec2{ (e.x() * 0.5f) + 0.5f, (e.y() * 0.5f) + 0.5f };
        }

        [[nodiscard]] vec3 decodeOctahedral(vec2 encoded) noexcept
        {
            const vec2 e{ (encoded.x() * 2.0f) - 1.0f, (encoded.y() * 2.0f) - 1.0f };
            const float z = 1.0f - std::abs(e.x()) - std::abs(e.y());
            const float fold = std::max(-z, 0.0f);

            return vec3{ e.x() - (signNotZero(e.x()) * fold), e.y() - (signNotZero(e.y()) * fold), z }.normalized();
        }

        [[nodiscard]] vec2 calculateVelocity(vec3 position, vec3 previousPosition, mat4 const& previousViewProj) noexcept
        {
            constexpr float MaxVelocity = 100.0f;

            const vec4 current = previousViewProj * vec4{ position.x(), position.y(), position.z(), 1.0f };
            const vec4 previous = previousViewProj * vec4{ previousPosition.x(), previousPosition.y(), previousPosition.z(), 1.0f };

            if ((current.w() <= 0.0f) || (previous.w() <= 0.0f))
            {
                const bool moved = (position.x() != previousPosition.x()) || (position.y() != previousPosition.y()) || (position.z() != previousPosition.z());
                return moved ? vec2{ MaxVelocity, MaxVelocity } : vec2::zero();
            }

            return vec2{
                std::clamp(((previous.x() / previous.w()) - (current.x() / current.w())) * 0.5f, -MaxVelocity, MaxVelocity),
                std::clamp(((previous.y() / previous.w()) - (current.y() / current.w())) * 0.5f, -MaxVelocity, MaxVelocity)
            };
        }

        // ---------------------------------------------------------------------------------
        // Utilities
        // ---------------------------------------------------------------------------------

        [[nodiscard]] float distanceBetween(vec3 a, vec3 b) noexcept
        {
            const float x = a.x() - b.x();
            const float y = a.y() - b.y();
            const float z = a.z() - b.z();

            return std::sqrt((x * x) + (y * y) + (z * z));
        }

        /// <summary>
        /// Projects the point like the vertex shader and rasterizer do, reconstructs it from the resulting uv and depth, and returns how far off it is.
        /// </summary>
        [[nodiscard]] float reconstructionError(vec3 point, mat4 const& matrix) noexcept
        {
            const vec4 clip = matrix * vec4{ point.x(), point.y(), point.z(), 1.0f };
            const vec2 uv{ ((clip.x() / clip.w()) + 1.0f) * 0.5f, ((clip.y() / clip.w()) + 1.0f) * 0.5f };

            return distanceBetween(unprojectDepth(matrix.inverted(), uv, clip.z() / clip.w()), point);
        }

        template<typename Fn>
        void forEachSphereNormal(Fn&& fn) noexcept
        {
            constexpr uint32_t count = 20000u;

            for (uint32_t i = 0u; i < count; ++i)
            {
                // Fibonacci sphere
                const float z = 1.0f - ((2.0f * (static_cast<float>(i) + 0.5f)) / static_cast<float>(count));
                const float radius = std::sqrt(std::max(1.0f - (z * z), 0.0f));
                const float phi = static_cast<float>(i) * 2.39996323f;

                fn(vec3{ radius * std::cos(phi), radius * std::sin(phi), z }.normalized());
            }
        }

        [[nodiscard]] bool importEngineShader(std::string_view path, import::ImportedData& data) noexcept
        {
            const File source(path);
            const auto sourceBytes = source.readAllBytes();

            if (!sourceBytes.has_value())
            {
                return false;
            }

            import::ImportService importer{};
            const import::Result result = importer.importForMemory(import::ImportSourceType::ShaderSlang, path, *sourceBytes, {}, {}, data, true);

            return result.success && (data.items.size() == 1u) && (data.items[0].getDataPtr<import::ShaderImportResult>() != nullptr);
        }

        struct ExpectedField
        {
            std::string_view name;
            std::size_t offset;
        };
    }

    // -------------------------------------------------------------------------------------
    // Position reconstruction
    // -------------------------------------------------------------------------------------

    LITL_TEST_CASE("Reconstruct World Position, Perspective", "[engine::render::gbufferShader]")
    {
        // The default camera planes
        const mat4 proj = mat4::perspective(constants::pi / 3.0f, 16.0f / 9.0f, 0.01f, 1000.0f);
        const vec3 eye{ -5.0f, 1.5f, 0.25f };
        const vec3 target{ 5.0f, 3.0f, 4.0f };
        const mat4 view = mat4::lookAt(eye, target, vec3::up());
        const mat4 viewProj = proj * view;
        const mat4 invView = view.inverted();

        for (const float viewDepth : { 0.05f, 0.5f, 5.0f, 50.0f, 200.0f })
        {
            for (const float x : { -0.5f, 0.0f, 0.5f })
            {
                for (const float y : { -0.5f, 0.0f, 0.5f })
                {
                    const vec4 world = invView * vec4{ x * viewDepth, y * viewDepth, viewDepth, 1.0f };

                    REQUIRE(reconstructionError(world.xyz(), viewProj) < std::max(viewDepth * 0.002f, 0.0001f));
                }
            }
        }
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Reconstruct World Position, Orthographic", "[engine::render::gbufferShader]")
    {
        const mat4 proj = mat4::orthographic(-10.0f, 10.0f, -5.0f, 5.0f, 0.1f, 100.0f);
        const mat4 viewProj = proj * mat4::lookAt(vec3{ 0.0f, 2.0f, -10.0f }, vec3{ 0.0f, 2.0f, 0.0f }, vec3::up());

        REQUIRE(reconstructionError(vec3{ 0.0f, 2.0f, 0.0f }, viewProj) < 0.001f);
        REQUIRE(reconstructionError(vec3{ 7.0f, 5.0f, 60.0f }, viewProj) < 0.001f);
        REQUIRE(reconstructionError(vec3{ -7.0f, -1.0f, -5.0f }, viewProj) < 0.001f);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Reconstruct View Position", "[engine::render::gbufferShader]")
    {
        constexpr float zNear = 0.1f;
        constexpr float zFar = 100.0f;

        const mat4 invProj = mat4::perspective(constants::pi * 0.5f, 1.0f, zNear, zFar).inverted();

        // Reverse-Z, +z forward
        REQUIRE(std::abs(unprojectDepth(invProj, vec2{ 0.5f, 0.5f }, 1.0f).z() - zNear) < 0.0001f);
        REQUIRE(std::abs(unprojectDepth(invProj, vec2{ 0.5f, 0.5f }, 0.0f).z() - zFar) < 0.1f);

        // uv (0, 0) is the upper-left corner, which in view space is -x and +y
        const vec3 upperLeft = unprojectDepth(invProj, vec2{ 0.0f, 0.0f }, 0.5f);
        REQUIRE(upperLeft.x() < 0.0f);
        REQUIRE(upperLeft.y() > 0.0f);

        // View depth does not depend on the uv, which is what reconstructViewDepth relies on
        REQUIRE(std::abs(upperLeft.z() - unprojectDepth(invProj, vec2{ 0.5f, 0.5f }, 0.5f).z()) < 0.0001f);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Reconstruct Position From View Depth", "[engine::render::gbufferShader]")
    {
        const mat4 perspective = mat4::perspective(constants::pi / 3.0f, 16.0f / 9.0f, 0.01f, 1000.0f);
        const mat4 orthographic = mat4::orthographic(-10.0f, 10.0f, -5.0f, 5.0f, 0.1f, 100.0f);

        for (mat4 const& projection : { perspective, orthographic, jitterProjection(perspective, vec2{ 0.4f, -0.3f }, vec2{ 64.0f, 36.0f }), jitterProjection(orthographic, vec2{ 0.4f, -0.3f }, vec2{ 64.0f, 36.0f }) })
        {
            for (vec3 const& point : { vec3{ 0.0f, 0.0f, 5.0f }, vec3{ 1.5f, -0.75f, 3.0f }, vec3{ -4.0f, 3.0f, 60.0f } })
            {
                const vec4 clip = projection * vec4{ point.x(), point.y(), point.z(), 1.0f };
                const vec2 uv{ ((clip.x() / clip.w()) + 1.0f) * 0.5f, ((clip.y() / clip.w()) + 1.0f) * 0.5f };

                REQUIRE(distanceBetween(reconstructPositionFromViewDepth(uv, point.z(), projection), point) < 0.001f);
            }
        }
    } LITL_END_TEST_CASE

    // -------------------------------------------------------------------------------------
    // Normal encoding
    // -------------------------------------------------------------------------------------

    LITL_TEST_CASE("Octahedral Round Trip", "[engine::render::gbufferShader]")
    {
        float maxError = 0.0f;
        float minEncoded = 1.0f;
        float maxEncoded = 0.0f;

        forEachSphereNormal([&](vec3 normal)
            {
                const vec2 encoded = encodeOctahedral(normal);

                maxError = std::max(maxError, distanceBetween(decodeOctahedral(encoded), normal));
                minEncoded = std::min({ minEncoded, encoded.x(), encoded.y() });
                maxEncoded = std::max({ maxEncoded, encoded.x(), encoded.y() });
            });

        REQUIRE(maxError < 0.00001f);
        REQUIRE(minEncoded >= 0.0f);         // Anything outside of [0, 1] would be clamped by the UNorm format
        REQUIRE(maxEncoded <= 1.0f);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Octahedral Round Trip on the Axes", "[engine::render::gbufferShader]")
    {
        // Zero components are where sign() instead of signNotZero() would break
        constexpr float d = 0.70710678f;

        for (const vec3 normal : {
            vec3{ 1.0f, 0.0f, 0.0f }, vec3{ -1.0f, 0.0f, 0.0f },
            vec3{ 0.0f, 1.0f, 0.0f }, vec3{ 0.0f, -1.0f, 0.0f },
            vec3{ 0.0f, 0.0f, 1.0f }, vec3{ 0.0f, 0.0f, -1.0f },
            vec3{ d, 0.0f, -d }, vec3{ -d, 0.0f, -d }, vec3{ 0.0f, d, -d }, vec3{ 0.0f, -d, -d } })
        {
            REQUIRE(distanceBetween(decodeOctahedral(encodeOctahedral(normal)), normal) < 0.00001f);
        }
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Octahedral Precision in GBuffer1", "[engine::render::gbufferShader]")
    {
        REQUIRE(getCameraTargetDescriptor(CameraTargetId::GBuffer1).format == DataFormat::RG16_UNorm);

        // A chord of 0.0001 is about 0.006 degrees.
        float maxError = 0.0f;

        forEachSphereNormal([&](vec3 normal)
            {
                const vec2 encoded = encodeOctahedral(normal);
                const vec2 stored{ glm::unpackUnorm1x16(glm::packUnorm1x16(encoded.x())), glm::unpackUnorm1x16(glm::packUnorm1x16(encoded.y())) };

                maxError = std::max(maxError, distanceBetween(decodeOctahedral(stored), normal));
            });

        REQUIRE(maxError < 0.0001f);
    } LITL_END_TEST_CASE

    // -------------------------------------------------------------------------------------
    // Velocity
    // -------------------------------------------------------------------------------------

    LITL_TEST_CASE("Velocity added to camera reprojection finds the previous pixel", "[engine::render::gbufferShader]")
    {
        const mat4 proj = mat4::perspective(constants::pi / 3.0f, 16.0f / 9.0f, 0.01f, 1000.0f);
        const mat4 previousViewProj = proj * mat4::lookAt(vec3{ -5.0f, 1.5f, 0.25f }, vec3{ 5.0f, 1.5f, 0.25f }, vec3::up());
        const mat4 currentViewProj = proj * mat4::lookAt(vec3{ -4.9f, 1.6f, 0.2f }, vec3{ 5.0f, 1.4f, 0.5f }, vec3::up());

        const vec3 previousPosition{ 1.0f, 2.0f, -0.5f };
        const vec3 position{ 1.2f, 1.9f, -0.1f };

        const auto project = [](mat4 const& matrix, vec3 p)
        {
            const vec4 clip = matrix * vec4{ p.x(), p.y(), p.z(), 1.0f };
            return vec3{ ((clip.x() / clip.w()) + 1.0f) * 0.5f, ((clip.y() / clip.w()) + 1.0f) * 0.5f, clip.z() / clip.w() };
        };

        // What taa.slang does with the depth buffer, which only follows the camera
        const vec3 now = project(currentViewProj, position);
        const vec4 clip = getReprojectionMatrix(currentViewProj, previousViewProj) * vec4{ (now.x() * 2.0f) - 1.0f, (now.y() * 2.0f) - 1.0f, now.z(), 1.0f };
        const vec2 cameraOnly{ ((clip.x() / clip.w()) + 1.0f) * 0.5f, ((clip.y() / clip.w()) + 1.0f) * 0.5f };

        const vec2 velocity = calculateVelocity(position, previousPosition, previousViewProj);
        const vec3 expected = project(previousViewProj, previousPosition);

        REQUIRE(std::abs(cameraOnly.x() - expected.x()) > 0.01f);       // The camera alone is not enough
        REQUIRE(std::abs(cameraOnly.x() + velocity.x() - expected.x()) < 0.00005f);
        REQUIRE(std::abs(cameraOnly.y() + velocity.y() - expected.y()) < 0.00005f);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Velocity without motion or behind the camera", "[engine::render::gbufferShader]")
    {
        const mat4 viewProj = mat4::perspective(constants::pi / 3.0f, 1.0f, 0.01f, 1000.0f) * mat4::lookAt(vec3::zero(), vec3{ 1.0f, 0.0f, 0.0f }, vec3::up());
        const vec3 inFront{ 5.0f, 1.0f, 1.0f };
        const vec3 behind{ -5.0f, 1.0f, 1.0f };

        const vec2 still = calculateVelocity(inFront, inFront, viewProj);
        const vec2 stillBehind = calculateVelocity(behind, behind, viewProj);
        const vec2 fromBehind = calculateVelocity(inFront, behind, viewProj);

        REQUIRE(still.x() == 0.0f);
        REQUIRE(still.y() == 0.0f);
        REQUIRE(stillBehind.x() == 0.0f);
        REQUIRE(stillBehind.y() == 0.0f);
        REQUIRE(fromBehind.x() == 100.0f);          // Ends up off screen, so the history is not used
    } LITL_END_TEST_CASE

    // -------------------------------------------------------------------------------------
    // Struct layout
    // -------------------------------------------------------------------------------------

    LITL_TEST_CASE("RenderPerPassData matches PerPassData", "[engine::render::gbufferShader]")
    {
        // Compiles the real lit.slang, which also imports gbuffer.slang through the library.
        import::ImportedData data{};

        REQUIRE(importEngineShader("assets/litl/shaders/lit.slang", data));

        const auto* shader = data.items[0].getDataPtr<import::ShaderImportResult>();

        REQUIRE(shader->intermediateShader != nullptr);

        const PushConstantReferenceProperty* passData = nullptr;

        for (const auto& entryPoint : shader->intermediateShader->getReflection().entryPoints)
        {
            for (const auto& pushConstants : entryPoint.pushConstants)
            {
                for (const auto& reference : pushConstants.referenceProperties)
                {
                    if (reference.name == "passData")
                    {
                        passData = &reference;
                    }
                }
            }
        }

        REQUIRE(passData != nullptr);
        REQUIRE(passData->stride == sizeof(RenderPerPassData));

        constexpr std::array expectedFields{
            ExpectedField{ "view", offsetof(RenderPerPassData, viewMatrix) },
            ExpectedField{ "projection", offsetof(RenderPerPassData, projMatrix) },
            ExpectedField{ "viewProjection", offsetof(RenderPerPassData, viewProjMatrix) },
            ExpectedField{ "invView", offsetof(RenderPerPassData, invViewMatrix) },
            ExpectedField{ "invProjection", offsetof(RenderPerPassData, invProjMatrix) },
            ExpectedField{ "invViewProjection", offsetof(RenderPerPassData, invViewProjMatrix) },
            ExpectedField{ "cameraPosition", offsetof(RenderPerPassData, cameraPosition) },
            ExpectedField{ "viewportSize", offsetof(RenderPerPassData, viewportSize) },
            ExpectedField{ "invViewportSize", offsetof(RenderPerPassData, invViewportSize) },
            ExpectedField{ "shadowData", offsetof(RenderPerPassData, shadowDataAddr) },
            ExpectedField{ "exposure", offsetof(RenderPerPassData, exposure) },
            ExpectedField{ "previousViewProjection", offsetof(RenderPerPassData, prevViewProjMatrix) },
            ExpectedField{ "lightClusters", offsetof(RenderPerPassData, lightClustersAddr) }
        };

        for (const auto& expected : expectedFields)
        {
            const auto field = std::ranges::find_if(passData->properties, [&expected](ResourceProperty const& property) { return property.name == expected.name; });

            INFO(expected.name);
            REQUIRE(field != passData->properties.end());
            REQUIRE(field->offset == expected.offset);
        }
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("LightData matches the shader", "[engine::render::gbufferShader]")
    {
        import::ImportedData data{};

        REQUIRE(importEngineShader("assets/litl/shaders/lit.slang", data));

        const auto* shader = data.items[0].getDataPtr<import::ShaderImportResult>();

        REQUIRE(shader->intermediateShader != nullptr);

        const auto& entryPoints = shader->intermediateShader->getReflection().entryPoints;

        REQUIRE(!entryPoints.empty());
        REQUIRE(!entryPoints[0].pushConstants.empty());

        const auto& references = entryPoints[0].pushConstants[0].referenceProperties;
        const auto lightData = std::ranges::find_if(references, [](PushConstantReferenceProperty const& reference) { return reference.name == "lightData"; });

        REQUIRE(lightData != references.end());
        REQUIRE(lightData->stride == sizeof(LightData));

        constexpr std::array expectedFields{
            ExpectedField{ "ambient", offsetof(LightData, ambientColor) },
            ExpectedField{ "directionalLights", offsetof(LightData, directionalLightsAddr) },
            ExpectedField{ "directionalLightCount", offsetof(LightData, directionalLightsCount) },
            ExpectedField{ "pointLightCount", offsetof(LightData, pointLightsCount) },
            ExpectedField{ "pointLights", offsetof(LightData, pointLightsAddr) }
        };

        for (const auto& expected : expectedFields)
        {
            const auto field = std::ranges::find_if(lightData->properties, [&expected](ResourceProperty const& property) { return property.name == expected.name; });

            INFO(expected.name);
            REQUIRE(field != lightData->properties.end());
            REQUIRE(field->offset == expected.offset);
        }
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("RenderPushConstants matches PushConstants", "[engine::render::gbufferShader]")
    {
        import::ImportedData data{};

        REQUIRE(importEngineShader("assets/litl/shaders/lit.slang", data));

        const auto* shader = data.items[0].getDataPtr<import::ShaderImportResult>();

        REQUIRE(shader->intermediateShader != nullptr);

        constexpr std::array expectedFields{
            ExpectedField{ "frameData", offsetof(RenderPushConstants, perFrameDataAddr) },
            ExpectedField{ "passData", offsetof(RenderPushConstants, perPassDataAddr) },
            ExpectedField{ "instanceData", offsetof(RenderPushConstants, instanceDataAddr) },
            ExpectedField{ "worldMatrices", offsetof(RenderPushConstants, worldMatricesAddr) },
            ExpectedField{ "materialProperties", offsetof(RenderPushConstants, materialPropertiesAddr) },
            ExpectedField{ "lightData", offsetof(RenderPushConstants, lightDataAddr) },
            ExpectedField{ "previousWorldMatrices", offsetof(RenderPushConstants, prevWorldMatricesAddr) }
        };

        const auto& entryPoints = shader->intermediateShader->getReflection().entryPoints;

        REQUIRE(!entryPoints.empty());
        REQUIRE(!entryPoints[0].pushConstants.empty());

        const auto& properties = entryPoints[0].pushConstants[0].properties;

        REQUIRE(properties.size() == expectedFields.size());

        for (const auto& expected : expectedFields)
        {
            const auto field = std::ranges::find_if(properties, [&expected](ResourceProperty const& property) { return property.name == expected.name; });

            INFO(expected.name);
            REQUIRE(field != properties.end());
            REQUIRE(field->offset == expected.offset);
        }
    } LITL_END_TEST_CASE

    // -------------------------------------------------------------------------------------
    // G-buffer entry point
    // -------------------------------------------------------------------------------------

    LITL_TEST_CASE("lit.slang writes every G-buffer target", "[engine::render::gbufferShader]")
    {
        import::ImportedData data{};

        REQUIRE(importEngineShader("assets/litl/shaders/lit.slang", data));

        const auto& reflection = data.items[0].getDataPtr<import::ShaderImportResult>()->intermediateShader->getReflection();
        const auto entryPoint = reflection.getEntryPoint(Material::GBufferEntryPointName);

        REQUIRE(entryPoint.has_value());
        REQUIRE((*entryPoint)->stage == ShaderStage::Fragment);
        REQUIRE((*entryPoint)->fragmentOutputs.size() == GBufferTargets.size());

        for (uint32_t i = 0u; i < static_cast<uint32_t>(GBufferTargets.size()); ++i)
        {
            const bool written = std::ranges::any_of((*entryPoint)->fragmentOutputs, [i](ShaderInputOutputVariable const& output) { return output.location == i; });

            INFO(getCameraTargetDescriptor(GBufferTargets[i]).name);
            REQUIRE(written);
        }

        // The forward path is a separate entry point with one output
        const auto forwardEntryPoint = reflection.getEntryPoint("fragmentMain");

        REQUIRE(forwardEntryPoint.has_value());
        REQUIRE((*forwardEntryPoint)->fragmentOutputs.size() == 1u);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("unlit.slang is forward only", "[engine::render::gbufferShader]")
    {
        import::ImportedData data{};

        REQUIRE(importEngineShader("assets/litl/shaders/unlit.slang", data));
        REQUIRE(data.items[0].getDataPtr<import::ShaderImportResult>()->intermediateShader->getReflection().getEntryPoint(Material::GBufferEntryPointName).has_value() == false);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("deferredLighting.slang declares what DeferredLightingPass binds", "[engine::render::gbufferShader]")
    {
        import::ImportedData data{};

        REQUIRE(importEngineShader("assets/litl/shaders/deferredLighting.slang", data));

        const auto& reflection = data.items[0].getDataPtr<import::ShaderImportResult>()->intermediateShader->getReflection();
        const auto entryPoint = reflection.getEntryPoint("computeMain");

        REQUIRE(entryPoint.has_value());
        REQUIRE((*entryPoint)->stage == ShaderStage::Compute);
        REQUIRE((*entryPoint)->computeInfo.has_value());
        REQUIRE((*entryPoint)->computeInfo->localSizeZ == 1u);

        // Bound by name, so a rename on either side would only show up as a runtime error.
        constexpr std::array<std::string_view, GBufferTargets.size() + 4u> expected{ "g_GBuffer0", "g_GBuffer1", "g_GBuffer2", "g_GBuffer3", "g_Velocity", "g_Depth", "g_Output", "g_Ssao", "g_SsaoDepth" };

        for (std::string_view name : expected)
        {
            INFO(name);
            REQUIRE(std::ranges::any_of((*entryPoint)->resources, [name](ResourceBinding const& resource) { return resource.name == name; }));
        }
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("bloom.slang declares what BloomPass binds", "[engine::render::bloom]")
    {
        import::ImportedData data{};

        REQUIRE(importEngineShader("assets/litl/shaders/bloom.slang", data));

        const auto& reflection = data.items[0].getDataPtr<import::ShaderImportResult>()->intermediateShader->getReflection();
        const auto entryPoint = reflection.getEntryPoint("computeMain");

        REQUIRE(entryPoint.has_value());
        REQUIRE((*entryPoint)->stage == ShaderStage::Compute);
        REQUIRE((*entryPoint)->computeInfo.has_value());
        REQUIRE((*entryPoint)->computeInfo->localSizeZ == 1u);

        for (std::string_view name : { std::string_view{ "g_Source" }, std::string_view{ "g_Output" } })
        {
            INFO(name);
            REQUIRE(std::ranges::any_of((*entryPoint)->resources, [name](ResourceBinding const& resource) { return resource.name == name; }));
        }
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("taa.slang declares what TaaPass binds", "[engine::render::taa]")
    {
        import::ImportedData data{};

        REQUIRE(importEngineShader("assets/litl/shaders/taa.slang", data));

        const auto& reflection = data.items[0].getDataPtr<import::ShaderImportResult>()->intermediateShader->getReflection();
        const auto entryPoint = reflection.getEntryPoint("computeMain");

        REQUIRE(entryPoint.has_value());
        REQUIRE((*entryPoint)->stage == ShaderStage::Compute);
        REQUIRE((*entryPoint)->computeInfo.has_value());
        REQUIRE((*entryPoint)->computeInfo->localSizeZ == 1u);

        for (std::string_view name : { std::string_view{ "g_SceneColor" }, std::string_view{ "g_Depth" }, std::string_view{ "g_History" }, std::string_view{ "g_Output" }, std::string_view{ "g_Velocity" } })
        {
            INFO(name);
            REQUIRE(std::ranges::any_of((*entryPoint)->resources, [name](ResourceBinding const& resource) { return resource.name == name; }));
        }
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("ssao.slang declares what SsaoPass binds", "[engine::render::ssao]")
    {
        import::ImportedData data{};

        REQUIRE(importEngineShader("assets/litl/shaders/ssao.slang", data));

        const auto& reflection = data.items[0].getDataPtr<import::ShaderImportResult>()->intermediateShader->getReflection();
        const auto entryPoint = reflection.getEntryPoint("computeMain");

        REQUIRE(entryPoint.has_value());
        REQUIRE((*entryPoint)->stage == ShaderStage::Compute);
        REQUIRE((*entryPoint)->computeInfo.has_value());
        REQUIRE((*entryPoint)->computeInfo->localSizeZ == 1u);

        for (std::string_view name : { std::string_view{ "g_Depth" }, std::string_view{ "g_Input" }, std::string_view{ "g_Output" } })
        {
            INFO(name);
            REQUIRE(std::ranges::any_of((*entryPoint)->resources, [name](ResourceBinding const& resource) { return resource.name == name; }));
        }
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("deferredLighting.slang matches DebugView", "[engine::render::gbufferShader]")
    {
        std::ifstream file{ "assets/litl/shaders/deferredLighting.slang", std::ios::binary };
        REQUIRE(file.is_open());

        const std::string source{ std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>() };

        for (uint32_t i = 0u; i < static_cast<uint32_t>(DebugView::Count); ++i)
        {
            const std::string expected = "DebugView" + std::string{ getDebugViewName(static_cast<DebugView>(i)) } + " = " + std::to_string(i) + ";";

            INFO(expected);
            REQUIRE(source.find(expected) != std::string::npos);
        }
    } LITL_END_TEST_CASE
}
