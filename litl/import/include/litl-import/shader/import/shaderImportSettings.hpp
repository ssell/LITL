#ifndef LITL_IMPORT_SHADER_SETTINGS_H__
#define LITL_IMPORT_SHADER_SETTINGS_H__

#include <string_view>
#include <type_traits>

namespace litl::import
{
    struct ShaderImportSettings
    {
        /// <summary>
        /// The folder that has the "litl/" folder of engine-provided modules, as in 'import litl.library;'. UTF-8.
        /// This is only a view, so the string must outlive the import.
        /// </summary>
        std::string_view moduleFolder{ "assets/litl/shaders" };
    };

    static_assert(std::is_trivially_copyable_v<ShaderImportSettings>);
}

#endif