#include <algorithm>
#include <filesystem>
#include <fstream>

#include "tests.hpp"
#include "litl-engine/assets/assetTask.hpp"
#include "litl-engine/assets/fileAssetSource.hpp"

namespace litl::tests
{
    LITL_TEST_CASE("File asset source skips reserved folder", "[engine::assets]")
    {
        const auto root = std::filesystem::current_path() / "asset_tests";

        for (auto const* path : { "materials/glow.litlmat", "LITL/materials/lit.litlmat", "models/litl/cube.glb", "litl.png" })
        {
            std::filesystem::create_directories((root / path).parent_path());
            std::ofstream{ root / path } << "test";
        }

        const auto getKeys = [&](std::string_view reservedFolder)
        {
            FileAssetSource source{ root.string(), reservedFolder };
            std::vector<AssetRegistration> registrations{};
            source.enumerate(registrations);

            std::vector<std::string> keys{};

            for (auto const& registration : registrations)
            {
                keys.push_back(registration.key);
            }

            std::ranges::sort(keys);
            return keys;
        };

        const auto allKeys = getKeys({});
        const auto projectKeys = getKeys("litl");
        std::filesystem::remove_all(root);

        // Keys do not depend on where the root folder is, and only the folder directly below it is reserved.
        REQUIRE(allKeys == std::vector<std::string>{ "litl", "litl/materials/lit", "materials/glow", "models/litl/cube" });
        REQUIRE(projectKeys == std::vector<std::string>{ "litl", "materials/glow", "models/litl/cube" });
    } LITL_END_TEST_CASE
}
