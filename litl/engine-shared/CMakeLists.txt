# ------------------------------------------------------------------------------------------
# litl-engine-shared
#
# All litl-* libraries in a single DLL, so that programs and game modules share one copy of the engine and its static data.
# Experimental (v0.6 step 0a). Only added if LITL_BUILD_SHARED_ENGINE is set.
# ------------------------------------------------------------------------------------------

set(LITL_SHARED_PARTS
	litl-core
	litl-ecs
	litl-import
	litl-renderer
	litl-platform
	litl-engine
	litl-renderer-vulkan
	litl-platform-glfw
)

add_library(litl-engine-shared SHARED)

# Generates a header that game modules include.
add_dependencies(litl-engine-shared litl-headers-hash)

# Take the object files of the libraries instead of linking to the libraries themselves, as the linker only takes what it needs from
# a static library. Only functions marked with LITL_API (litl-core/api.hpp) are exported.
foreach(LITL_PART IN LISTS LITL_SHARED_PARTS)
	target_sources(litl-engine-shared PRIVATE $<TARGET_OBJECTS:${LITL_PART}>)
	target_compile_definitions(${LITL_PART} PRIVATE LITL_API_EXPORT)

	# Object files do not bring along the usage requirements of their library.
	target_include_directories(litl-engine-shared INTERFACE $<TARGET_PROPERTY:${LITL_PART},INTERFACE_INCLUDE_DIRECTORIES>)
	target_compile_definitions(litl-engine-shared INTERFACE $<TARGET_PROPERTY:${LITL_PART},INTERFACE_COMPILE_DEFINITIONS>)
endforeach()

set_target_properties(litl-engine-shared PROPERTIES
	OUTPUT_NAME "litl"
	RUNTIME_OUTPUT_DIRECTORY "${LITL_SHARED_BIN_DIR}"
	LINKER_LANGUAGE CXX
)

target_compile_definitions(litl-engine-shared INTERFACE LITL_API_IMPORT)

target_compile_features(litl-engine-shared INTERFACE cxx_std_23)

# Third-party libraries end up inside of the DLL and are not exported.
target_link_libraries(litl-engine-shared
	PUBLIC
		glm::glm
	PRIVATE
		absl::flat_hash_set
		absl::flat_hash_map
		glfw
		"$ENV{VULKAN_SDK}/Lib/slang.lib"
)

# Public engine headers include abseil. Only pass on its headers: linking to it would give each program a second copy.
target_include_directories(litl-engine-shared SYSTEM INTERFACE $<TARGET_PROPERTY:absl::flat_hash_set,INTERFACE_INCLUDE_DIRECTORIES>)
