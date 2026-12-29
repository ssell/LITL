#include <array>
#include <cstring>
#include <format>
#include <string>
#include <variant>

#include "tests.hpp"
#include "litl-import/importService.hpp"
#include "litl-core/math/types/color.hpp"
#include "litl-core/formats/srgb.hpp"

namespace litl::tests
{
    namespace
    {
        void appendU32(std::vector<std::byte>& bytes, uint32_t value)
        {
            const auto* valueBytes = reinterpret_cast<std::byte const*>(&value);
            bytes.insert(bytes.end(), valueBytes, valueBytes + sizeof(value));
        }

        /// <summary>
        /// Wraps the JSON and binary chunks in a GLB container.
        /// </summary>
        [[nodiscard]] std::vector<std::byte> buildGlb(std::string json, std::vector<std::byte> bin)
        {
            // Chunks must be 4-byte aligned.
            json.resize((json.size() + 3ull) & ~3ull, ' ');
            bin.resize((bin.size() + 3ull) & ~3ull, std::byte{ 0 });

            std::vector<std::byte> glb;
            appendU32(glb, 0x46546C67u);        // "glTF"
            appendU32(glb, 2u);
            appendU32(glb, static_cast<uint32_t>(12ull + 8ull + json.size() + 8ull + bin.size()));

            appendU32(glb, static_cast<uint32_t>(json.size()));
            appendU32(glb, 0x4E4F534Au);        // "JSON"
            glb.insert(glb.end(), reinterpret_cast<std::byte const*>(json.data()), reinterpret_cast<std::byte const*>(json.data()) + json.size());

            appendU32(glb, static_cast<uint32_t>(bin.size()));
            appendU32(glb, 0x004E4942u);        // "BIN"
            glb.insert(glb.end(), bin.begin(), bin.end());

            return glb;
        }

        [[nodiscard]] import::MaterialIntermediateData const* getMaterial(import::ImportedData& data, uint32_t index)
        {
            auto* result = data.items[index].getDataPtr<import::MaterialImportResult>();
            return (result != nullptr) ? result->intermediateMaterial.get() : nullptr;
        }

        template<typename T>
        [[nodiscard]] T getPropertyValue(import::MaterialIntermediateData const* material, std::string_view name, T fallback)
        {
            const auto property = material->getProperty(name);

            if (!property.has_value())
            {
                return fallback;
            }

            auto const* value = std::get_if<T>(&property.value().value);
            return (value != nullptr) ? *value : fallback;
        }
    }

    /**
     * The test_cube.glb used in these tests has the following features:
     * 
     *     * A cube mesh that has sides of length 2. Cube center is at (0, 0, 0) and bounds min/max of (-1,-1,-1) and (1,1,1).
     *     * An embedded PNG texture that is a copy of the test_png image
     *     * An embedded material that applies the test_png image, a roughness value of 1 (glb default is 0.5) and metallic of 0.5 (glb default is 0.0)
     */

    LITL_TEST_CASE("Import GLB", "[import::glb]")
    {
        constexpr std::string_view location = "assets/models/test_cube.glb";
        const File source(location);
        const auto sourceBytes = source.readAllBytes();

        REQUIRE(sourceBytes.has_value() == true);

        import::ImportService importer{};
        import::ImportedData data{};
        const import::Result result = importer.importForMemory(import::ImportSourceType::ModelGlb, location, *sourceBytes, {}, {}, data, true);

        REQUIRE(result.success == true);
        REQUIRE(result.error == import::ErrorType::None);
        REQUIRE(data.items.size() == 4);
        REQUIRE(data.items[0].getType() == import::ImportedDataType::Model);        // This ordering is of course dependent on the order-of-operations in glb.cpp remaining the same.
        REQUIRE(data.items[1].getType() == import::ImportedDataType::Texture);
        REQUIRE(data.items[2].getType() == import::ImportedDataType::Material);
        REQUIRE(data.items[3].getType() == import::ImportedDataType::Mesh);

        // ---------------------------------------------------------------------------------
        // Model Test
        // ---------------------------------------------------------------------------------

        auto* modelResult = data.items[0].getDataPtr<import::ModelImportResult>();
        REQUIRE(modelResult != nullptr);
        REQUIRE(modelResult->dataItems.size() == 2);                            // mesh and material
        REQUIRE(modelResult->textureLinks.size() == 1);                         // baseColor

        REQUIRE(modelResult->dataItems[0].modelNameIndex == 0);
        REQUIRE(modelResult->dataItems[0].importedDataItemIndex == 2);          // 2 == material (see data.items[] checks above)
        REQUIRE(modelResult->dataItems[1].modelNameIndex == 0);
        REQUIRE(modelResult->dataItems[1].importedDataItemIndex == 3);          // 3 == mesh (see data.items[] checks above)

        REQUIRE(modelResult->textureLinks[0].materialItemIndex == 2);           // 2 == material (see data.items[] checks above)
        REQUIRE(modelResult->textureLinks[0].textureItemIndex == 1);            // 1 == texture (see data.items[] checks above)
        REQUIRE(modelResult->textureLinks[0].propertyName == "baseColor");

        auto* model = modelResult->model.get();

        REQUIRE(model != nullptr);

        const auto modelName = model->getName();
        REQUIRE(modelName == "model_0");

        const auto modelNodes = model->getNodes();
        REQUIRE(modelNodes.size() == 1);
        REQUIRE(modelNodes[0].name == "Cube");
        REQUIRE(mat4(modelNodes[0].localTransform).isIdentity());
        REQUIRE(modelNodes[0].meshIndex == 0);
        REQUIRE(modelNodes[0].materialIndices.size() == 1);
        REQUIRE(modelNodes[0].materialIndices[0] == 0);
        REQUIRE(modelNodes[0].children.size() == 0);

        const auto modelRootNodes = model->getRootNodes();
        REQUIRE(modelRootNodes.size() == 1);
        REQUIRE(modelRootNodes[0] == 0);

        const auto meshNames = model->getMeshNames();
        REQUIRE(meshNames.size() == 1);
        REQUIRE(meshNames[0] == "cube.002");

        const auto materialNames = model->getMaterialNames();
        REQUIRE(materialNames.size() == 1);
        REQUIRE(materialNames[0] == "material.001");

        // ---------------------------------------------------------------------------------
        // Texture Test
        // ---------------------------------------------------------------------------------

        auto* textureResult = data.items[1].getDataPtr<import::TextureImportResult>();
        REQUIRE(textureResult != nullptr);

        auto* texture = textureResult->intermediateTexture.get();
        REQUIRE(texture != nullptr);

        const auto& textureDescriptor = texture->getDataDescriptor();
        REQUIRE(textureDescriptor.format == DataFormat::RGBA8_SRGB);
        REQUIRE(textureDescriptor.width == 3);
        REQUIRE(textureDescriptor.height == 3);
        REQUIRE(textureDescriptor.depth == 1);
        REQUIRE(textureDescriptor.arrayLayers == 1);
        REQUIRE(textureDescriptor.faceCount == 1);
        REQUIRE(textureDescriptor.transfer == TransferFunction::SRGB);
        REQUIRE(textureDescriptor.semantic == import::TextureSemantic::BaseColor);
        REQUIRE(textureDescriptor.isCubeMap == false);
        REQUIRE(textureDescriptor.alphaPremultiplied == false);
        REQUIRE(textureDescriptor.mipmaps == true);

        const auto textureLevels = texture->getTextureLevels();
        REQUIRE(textureLevels.size() == 2);
        REQUIRE(textureLevels[0].byteOffset == 0);
        REQUIRE(textureLevels[0].byteSize == 36);                       // 9 pixels * 4 channels * 1 byte per channel
        REQUIRE(textureLevels[0].width == 3);
        REQUIRE(textureLevels[0].height == 3);
        REQUIRE(textureLevels[0].depth == 1);
        REQUIRE(textureLevels[1].byteOffset == 36);                     // Start when previous level ended
        REQUIRE(textureLevels[1].byteSize == 4);                        // 1 pixel * 4 channels * 1 byte per channel
        REQUIRE(textureLevels[1].width == 1);
        REQUIRE(textureLevels[1].height == 1);
        REQUIRE(textureLevels[1].depth == 1);

        // The texture runs through our import pipeline (so PngImporter) which has its own byte-level tests that we do not need to duplicate here.
        REQUIRE(texture->getPixelBytes().size() == 40);

        // ---------------------------------------------------------------------------------
        // Material Test
        // ---------------------------------------------------------------------------------

        auto* materialResult = data.items[2].getDataPtr<import::MaterialImportResult>();
        REQUIRE(materialResult != nullptr);

        auto* material = materialResult->intermediateMaterial.get();
        REQUIRE(material != nullptr);

        const auto& shaders = material->getShaders();
        REQUIRE(shaders[0].stage == import::LitlMatShaderStage::Vertex);
        REQUIRE(shaders[0].resource == "litl/shaders/lit");
        REQUIRE(shaders[0].entry == "vertexMain");
        REQUIRE(shaders[1].stage == import::LitlMatShaderStage::Fragment);
        REQUIRE(shaders[1].resource == "litl/shaders/lit");
        REQUIRE(shaders[1].entry == "fragmentMain");

        const auto& settings = material->getSettings();
        REQUIRE(settings.materialName == "Material.001");
        REQUIRE(settings.cullMode == import::LitlMatCullMode::Back);
        REQUIRE(settings.clockwise == true);
        REQUIRE(settings.frequentUpdates == false);

        const auto tint = material->getProperty("tint");
        REQUIRE(tint.has_value());
        REQUIRE(tint.value().name == "tint");
        REQUIRE(tint.value().type == import::LitlMatPropertyType::Color);
        auto const* tintValue = std::get_if<color>(&tint.value().value);
        REQUIRE(tintValue != nullptr);
        REQUIRE(*tintValue == colors::White);

        const auto roughness = material->getProperty("roughnessFactor");
        REQUIRE(roughness.has_value());
        REQUIRE(roughness.value().name == "roughnessFactor");
        REQUIRE(roughness.value().type == import::LitlMatPropertyType::Float);
        auto const* roughnessValue = std::get_if<float>(&roughness.value().value);
        REQUIRE(roughnessValue != nullptr);
        REQUIRE(isOne(*roughnessValue));

        const auto metallic = material->getProperty("metallicFactor");
        REQUIRE(metallic.has_value());
        REQUIRE(metallic.value().name == "metallicFactor");
        REQUIRE(metallic.value().type == import::LitlMatPropertyType::Float);
        auto const* metallicValue = std::get_if<float>(&metallic.value().value);
        REQUIRE(metallicValue != nullptr);
        REQUIRE(fequals(*metallicValue, 0.5f));

        // Textures are linked to the material by the engine, not importer since the importer is not able to resolve the final name.
        const auto baseColor = material->getProperty("baseColor");
        REQUIRE(!baseColor.has_value());

        // ---------------------------------------------------------------------------------
        // Mesh Test
        // ---------------------------------------------------------------------------------

        auto* meshResult = data.items[3].getDataPtr<import::MeshImportResult>();

        REQUIRE(meshResult != nullptr);
        REQUIRE(meshResult->summary.meshCount == 1u);
        REQUIRE(meshResult->summary.vertexCount == 24u);
        REQUIRE(meshResult->summary.indexCount == 36u);

        auto* mesh = meshResult->mesh.get();
        REQUIRE(mesh != nullptr);

        const auto vertices = mesh->getVertices();
        REQUIRE(vertices.size() == 24u);
        REQUIRE(vertices[0].position == vec3{ -1.0f, -1.0f, -1.0f });
        REQUIRE(vertices[0].texcoord == vec2{ 0.375f, 0.0f });
        REQUIRE(vertices[0].normal == vec3{ 0.0f, 0.0f, -1.0f });
        REQUIRE(vertices[0].tangent == vec4{ 0.0f, 0.0f, 0.0f, 1.0f });     // This will break when tangent generation is added
        REQUIRE(vertices[23].position == vec3{ 1.0f, 1.0f, 1.0f });
        REQUIRE(vertices[23].texcoord == vec2{ 0.625f, 0.5f });
        REQUIRE(vertices[23].normal == vec3{ 1.0f, 0.0f, 0.0f });
        REQUIRE(vertices[23].tangent == vec4{ 0.0f, 0.0f, 0.0f, 1.0f });

        const auto indices = mesh->getIndices();
        REQUIRE(indices.size() == 36u);
        REQUIRE(indices[0] == 2u);
        REQUIRE(indices[35] == 4u);

        const auto submeshes = mesh->getSubmeshes();
        REQUIRE(submeshes.size() == 1u);
        REQUIRE(submeshes[0].firstIndex == 0u);
        REQUIRE(submeshes[0].indexCount == 36u);
        REQUIRE(submeshes[0].materialSlot == 0u);
        REQUIRE(submeshes[0].bounds.min == vec3{ -1.0f, -1.0f, -1.0f });
        REQUIRE(submeshes[0].bounds.max == vec3{ 1.0f, 1.0f, 1.0f });
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Import GLB Emissive", "[import::glb]")
    {
        const auto png = File(std::string_view{ "assets/textures/test_png.png" }).readAllBytes();
        REQUIRE(png.has_value() == true);

        // The textures are in the opposite order of the images: image 0 is the emissive map (texture 1), and image 1 is the normal map (texture 0).
        const std::string json = std::format(R"({{
            "asset": {{ "version": "2.0" }},
            "extensionsUsed": ["KHR_materials_emissive_strength"],
            "buffers": [{{ "byteLength": {0} }}],
            "bufferViews": [{{ "buffer": 0, "byteLength": {0} }}],
            "images": [
                {{ "name": "glow", "bufferView": 0, "mimeType": "image/png" }},
                {{ "name": "bump", "bufferView": 0, "mimeType": "image/png" }}
            ],
            "textures": [{{ "source": 1 }}, {{ "source": 0 }}],
            "materials": [
                {{ "name": "mapped", "normalTexture": {{ "index": 0 }}, "emissiveTexture": {{ "index": 1 }}, "emissiveFactor": [1.0, 0.5, 0.25], "extensions": {{ "KHR_materials_emissive_strength": {{ "emissiveStrength": 40.0 }} }} }},
                {{ "name": "factorOnly", "emissiveFactor": [0.0, 1.0, 0.0] }},
                {{ "name": "none" }}
            ]
        }})", png->size());

        const auto glb = buildGlb(json, std::vector<std::byte>(png->begin(), png->end()));

        import::ImportService importer{};
        import::ImportedData data{};
        const import::Result result = importer.importForMemory(import::ImportSourceType::ModelGlb, "assets/models/emissive.glb", glb, {}, {}, data, true);

        REQUIRE(result.success == true);
        REQUIRE(data.items.size() == 6);        // model, 2 textures, 3 materials

        // The emissive map is color data and the normal map is not, regardless of the texture order.
        auto* emissiveTexture = data.items[1].getDataPtr<import::TextureImportResult>();
        auto* normalTexture = data.items[2].getDataPtr<import::TextureImportResult>();
        REQUIRE(emissiveTexture != nullptr);
        REQUIRE(normalTexture != nullptr);
        REQUIRE(emissiveTexture->intermediateTexture->getDataDescriptor().transfer == TransferFunction::SRGB);
        REQUIRE(normalTexture->intermediateTexture->getDataDescriptor().transfer == TransferFunction::Linear);

        // Map, factor, and strength
        auto const* mapped = getMaterial(data, 3u);
        REQUIRE(mapped != nullptr);
        REQUIRE(getPropertyValue<color>(mapped, "emissiveColor", colors::White) == color{ 1.0f, 0.5f, 0.25f, 1.0f });
        REQUIRE(fequals(getPropertyValue<float>(mapped, "emissiveStrength", -1.0f), 40.0f));
        REQUIRE(!mapped->getProperty("emissiveMap").has_value());           // Linked by the engine

        auto* model = data.items[0].getDataPtr<import::ModelImportResult>();
        REQUIRE(model != nullptr);

        uint32_t emissiveLinks = 0u;

        for (const auto& link : model->textureLinks)
        {
            if (link.propertyName == "emissiveMap")
            {
                ++emissiveLinks;
                REQUIRE(link.materialItemIndex == 3u);
                REQUIRE(link.textureItemIndex == 1u);
                REQUIRE(link.textureChannel == TextureChannel::All);
            }
        }

        REQUIRE(emissiveLinks == 1u);

        // Factor without a map must sample white, as unset textures sample pink.
        auto const* factorOnly = getMaterial(data, 4u);
        REQUIRE(factorOnly != nullptr);
        REQUIRE(getPropertyValue<color>(factorOnly, "emissiveColor", colors::White) == color{ 0.0f, 1.0f, 0.0f, 1.0f });
        REQUIRE(fequals(getPropertyValue<float>(factorOnly, "emissiveStrength", -1.0f), 1.0f));
        REQUIRE(getPropertyValue<std::string>(factorOnly, "emissiveMap", "") == "white");

        // No emission
        auto const* none = getMaterial(data, 5u);
        REQUIRE(none != nullptr);
        REQUIRE(getPropertyValue<color>(none, "emissiveColor", colors::White) == color{ 0.0f, 0.0f, 0.0f, 1.0f });
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Import GLB Images In Parallel", "[import::glb]")
    {
        const auto png = File(std::string_view{ "assets/textures/test_png.png" }).readAllBytes();
        REQUIRE(png.has_value() == true);

        constexpr uint32_t imageCount = 32u;
        constexpr uint32_t brokenImage = 5u;        // Fails to decode
        constexpr uint32_t unsupportedImage = 9u;   // Never requested

        std::string images;
        std::string textures;
        std::string materials;

        // Every third image is a normal map, so the transfer function shows whether an item is in the right place.
        for (uint32_t i = 0u; i < imageCount; ++i)
        {
            const std::string_view separator = (i == 0u) ? "" : ",";
            images += std::format(R"({}{{ "name": "image{}", "bufferView": {}, "mimeType": "{}" }})", separator, i, (i == brokenImage) ? 1 : 0, (i == unsupportedImage) ? "image/webp" : "image/png");
            textures += std::format(R"({}{{ "source": {} }})", separator, i);
            materials += std::format(R"({}{{ "{}": {{ "index": {} }} }})", separator, ((i % 3u) == 0u) ? "normalTexture" : "emissiveTexture", i);
        }

        // The broken image is the first bytes of the PNG.
        const std::string json = std::format(R"({{ "asset": {{ "version": "2.0" }}, "buffers": [{{ "byteLength": {0} }}], "bufferViews": [{{ "buffer": 0, "byteLength": {0} }}, {{ "buffer": 0, "byteLength": 16 }}],
            "images": [{1}], "textures": [{2}], "materials": [{3}] }})", png->size(), images, textures, materials);

        const auto glb = buildGlb(json, std::vector<std::byte>(png->begin(), png->end()));

        import::ImportService importer{};
        import::ImportedData data{};
        const import::Result result = importer.importForMemory(import::ImportSourceType::ModelGlb, "assets/models/many.glb", glb, {}, {}, data, true);

        // The model still imports without the bad images.
        constexpr uint32_t textureCount = imageCount - 2u;
        REQUIRE(result.success == true);
        REQUIRE(data.items.size() == 1u + textureCount + imageCount);       // model, textures, materials

        uint32_t itemIndex = 1u;

        for (uint32_t i = 0u; i < imageCount; ++i)
        {
            if ((i == brokenImage) || (i == unsupportedImage))
            {
                continue;
            }

            auto* texture = data.items[itemIndex++].getDataPtr<import::TextureImportResult>();
            REQUIRE(texture != nullptr);
            REQUIRE(texture->intermediateTexture != nullptr);
            REQUIRE(texture->intermediateTexture->validate() == true);
            REQUIRE(texture->intermediateTexture->getDataDescriptor().transfer == (((i % 3u) == 0u) ? TransferFunction::Linear : TransferFunction::SRGB));
        }

        // Each material is linked to the texture of its own image.
        auto* model = data.items[0].getDataPtr<import::ModelImportResult>();
        REQUIRE(model != nullptr);
        REQUIRE(model->textureLinks.size() == textureCount);

        for (const auto& link : model->textureLinks)
        {
            const uint32_t image = link.materialItemIndex - (1u + textureCount);
            const uint32_t skippedImages = ((image > brokenImage) ? 1u : 0u) + ((image > unsupportedImage) ? 1u : 0u);
            REQUIRE(link.textureItemIndex == 1u + image - skippedImages);
        }
    } LITL_END_TEST_CASE
}