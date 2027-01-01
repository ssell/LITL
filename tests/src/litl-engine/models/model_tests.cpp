#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "tests.hpp"
#include "litl-core/services/serviceCollection.hpp"
#include "litl-core/services/serviceProvider.hpp"
#include "litl-engine/assets/assetManager.hpp"
#include "litl-engine/config.hpp"
#include "litl-engine/models/model.hpp"
#include "litl-engine/objects/objectPool.hpp"
#include "litl-engine/serialization/describedJson.hpp"
#include "litl-engine/tasks/taskManager.hpp"

namespace litl::tests
{
    LITL_TEST_CASE("Model keeps the names of its assets in JSON", "[engine::models]")
    {
        // Neither asset exists, which must not matter for saving and loading.
        const Model model{ .model = "models/missing", .fallbackMaterial = "materials/missing" };
        std::vector<std::string> problems{};
        const auto json = writeDescribedJson(model, problems);

        REQUIRE(json == "{\n   \"model\": \"models/missing\",\n   \"fallbackMaterial\": \"materials/missing\"\n}");

        Model read{};
        REQUIRE(readDescribedJson(read, json, problems));
        REQUIRE(read == model);
        REQUIRE(problems.empty());
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Model fields name the kind of asset", "[engine::models]")
    {
        REQUIRE(StructTypeOf<Model>.findField("model")->hints.text == TextContent::ModelAsset);
        REQUIRE(StructTypeOf<Model>.findField("fallbackMaterial")->hints.text == TextContent::MaterialAsset);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Asset names are listed by type", "[engine::assets]")
    {
        const auto root = std::filesystem::current_path() / "model_tests";

        for (auto const* path : { "models/Cube.glb", "models/arch.glb", "materials/glow.litlmat" })
        {
            std::filesystem::create_directories((root / path).parent_path());
            std::ofstream{ root / path } << "test";
        }

        ServiceCollection collection{};
        collection.addSingleton<Configuration>();
        collection.addSingleton<ObjectPool>();
        collection.addSingleton<TaskManager>();
        const auto services = collection.build();
        services->get<Configuration>()->assets.engineFolder = root;

        AssetManager assets{};
        assets.setup(Authority<Engine>::mint(), *services);

        const auto models = assets.getAssetNames(AssetType::Model);
        const auto materials = assets.getAssetNames(AssetType::Material);
        const auto textures = assets.getAssetNames(AssetType::Texture);
        std::filesystem::remove_all(root);

        REQUIRE(models == std::vector<std::string>{ "models/arch", "models/cube" });
        REQUIRE(materials == std::vector<std::string>{ "materials/glow" });
        REQUIRE(textures.empty());
    } LITL_END_TEST_CASE
}
