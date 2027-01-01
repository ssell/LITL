# ------------------------------------------------------------------------------------------
# litl-core
# ------------------------------------------------------------------------------------------

add_library(litl-core STATIC
	"src/litl-core/logging/logging.cpp" 
	"src/litl-core/logging/sinks/consoleSink.cpp" 
	"src/litl-core/logging/sinks/loggingSink.cpp" 
	"src/litl-core/logging/sinks/fileSink.cpp" 
	"src/litl-core/assert.cpp"
	"src/litl-core/hash.cpp" 
	"src/litl-core/types.cpp"
	"src/litl-core/containers/flatHashMap.cpp" 
	"src/litl-core/job/jobDeque.cpp" 
	"src/litl-core/job/jobScheduler.cpp" 
	"src/litl-core/job/jobPool.cpp" 
	"src/litl-core/job/jobFence.cpp" 
	"src/litl-core/thread.cpp"  
	"src/litl-core/math/random/randomLCG.cpp" 
	"src/litl-core/math/random/randomMT19937.cpp" 
	"src/litl-core/math/math.cpp" 
	"src/litl-core/services/serviceCollection.cpp" 
	"src/litl-core/services/serviceProvider.cpp" 
	"src/litl-core/services/serviceScope.cpp"  
	"src/litl-core/job/jobHandle.cpp" 
	"src/litl-core/math/dag.cpp"
	"src/litl-core/math/types.cpp" 
	"src/litl-core/file.cpp" 
	"src/litl-core/task/taskThreadPool.cpp" 
	"src/litl-core/task/taskThreadQueue.cpp" 
	"src/litl-core/math/geometry/geoMesh.cpp" 
	"src/litl-core/directory.cpp" 
	"src/litl-core/formats/binaryBlockFile.cpp" 
	"src/litl-core/math/geometry/tools/orientation.cpp" 
	"src/litl-core/math/geometry/tools/normals.cpp" 
	"src/litl-core/math/geometry/tools/triangulate.cpp" 
	"src/litl-core/formats/srgb.cpp"  
	"src/litl-core/string.cpp" 
	"src/litl-core/stringIdNames.cpp"
	"src/litl-core/math/projection.cpp" 
	"src/litl-core/layerRangeAllocator.cpp" 
	"src/litl-core/math/shadows.cpp")
		
target_include_directories(litl-core 
	PUBLIC 
		"${CMAKE_CURRENT_SOURCE_DIR}/include"
	PRIVATE
		"${CMAKE_SOURCE_DIR}/deps/xxHash"
)

# Texture and model import dominates load times in Debug
litl_optimize_in_debug("src/litl-core/formats/srgb.cpp")

target_compile_features(litl-core PUBLIC cxx_std_23)

if (MSVC)
	target_compile_options(litl-core PRIVATE /EHs-c- /D_HAS_EXCEPTIONS=0 /GR-)
else()
	target_compile_options(litl-core PRIVATE -fno-exceptions -fno-rtti)
endif()


# ------------------------------------------------------------------------------------------
# glm
# ------------------------------------------------------------------------------------------

FetchContent_Declare(glm GIT_REPOSITORY https://github.com/g-truc/glm.git GIT_TAG 1.0.3)
FetchContent_MakeAvailable(glm)

target_link_libraries(litl-core PUBLIC glm::glm)

# glm reads these the first time any of its headers is included. They are set here, and not in a header, so that they apply
# whatever the include order. Files that disagree on them end up with different versions of the same inline functions.
target_compile_definitions(litl-core
	PUBLIC
		GLM_FORCE_RADIANS
		GLM_FORCE_DEPTH_ZERO_TO_ONE		# clip-space Z in [0, 1] (Vulkan/D3D) instead of [-1, 1] (OpenGL)
		GLM_FORCE_LEFT_HANDED			# once again match Vulkan/D3D
		GLM_ENABLE_EXPERIMENTAL			# for euler angle support
)

# ------------------------------------------------------------------------------------------
# abseil-cpp
# ------------------------------------------------------------------------------------------

FetchContent_Declare(abseil-cpp GIT_REPOSITORY https://github.com/abseil/abseil-cpp.git GIT_TAG 20260107.0)
FetchContent_MakeAvailable(abseil-cpp)

target_link_libraries(litl-core PUBLIC absl::flat_hash_set absl::flat_hash_map)

# ------------------------------------------------------------------------------------------
# spirv-reflect
# ------------------------------------------------------------------------------------------

target_sources(litl-core PRIVATE "${CMAKE_SOURCE_DIR}/deps/SPIRV-Reflect/spirv_reflect.cpp")
target_include_directories(litl-core PRIVATE "${CMAKE_SOURCE_DIR}/deps/SPIRV-Reflect")

# ------------------------------------------------------------------------------------------
# xxhash
# ------------------------------------------------------------------------------------------

target_include_directories(litl-core PRIVATE "${CMAKE_SOURCE_DIR}/deps/xxHash")

