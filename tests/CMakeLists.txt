# ------------------------------------------------------------------------------------------
# Catch2
# ------------------------------------------------------------------------------------------

FetchContent_Declare(Catch2 GIT_REPOSITORY https://github.com/catchorg/Catch2.git GIT_TAG v3.12.0)
FetchContent_MakeAvailable(Catch2)

include (Catch)

# ------------------------------------------------------------------------------------------
# litl-tests
# ------------------------------------------------------------------------------------------

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(litl-tests
	"src/litl-editor/inspector_tests.cpp"
	"src/litl-core/containers/concurrentQueue_tests.cpp"
	"src/litl-core/containers/concurrentSingleQueue_tests.cpp" 
	"src/litl-core/logging/logging_tests.cpp" 
	"src/litl-core/hash_tests.cpp" 
	"src/litl-core/containers/flatHashMap_tests.cpp" 
	"src/litl-core/refptr_tests.cpp" 
	"src/litl-core/renderer/shaderReflection_tests.cpp" 
	"src/litl-core/containers/pagedVector_tests.cpp" 
	"src/litl-core/math/general_math_tests.cpp" 
	"src/litl-ecs/component_tests.cpp" 
	"src/litl-ecs/chunk_tests.cpp" 
	"src/litl-ecs/archetype_tests.cpp" 
	"src/litl-ecs/entity_tests.cpp" 
	"src/litl-ecs/world_tests.cpp" 
	"src/litl-ecs/system_tests.cpp" 
	"src/litl-engine/frame_tests.cpp" 
	"src/litl-core/math/random_tests.cpp" 
	"src/litl-core/threadinfo_tests.cpp" 
	"src/litl-core/job/jobDeque_tests.cpp" 
	"src/litl-core/job/jobPool_tests.cpp" 
	"src/litl-core/job/jobScheduler_tests.cpp" 
	"src/litl-core/job/job_tests.cpp" 
	"src/litl-core/services/serviceCollection_tests.cpp" 
	"src/litl-core/types_tests.cpp"   
	"src/litl-core/math/dag_tests.cpp" 
	"src/litl-ecs/systemGraph_tests.cpp" 
	"src/litl-ecs/systemInfoGraph_tests.cpp" 
	"src/litl-ecs/entityCommands_tests.cpp" 
	"src/litl-core/containers/fixedSortedArray_tests.cpp" 
	"src/litl-ecs/archetypeComponents_tests.cpp" 
	"src/litl-core/math/vec3_tests.cpp" 
	"src/litl-core/containers/memoryArena_tests.cpp" 
	"src/litl-core/containers/ringBuffer_tests.cpp" 
	"src/litl-core/math/mat4_tests.cpp" 
	"src/litl-core/math/vec4_tests.cpp" 
	"src/litl-core/math/mat3_tests.cpp" 
	"src/litl-core/math/quat_tests.cpp" 
	"src/litl-core/math/types_tests.cpp" 
	"src/litl-engine/scene/scenegraph_tests.cpp" 
	"src/litl-core/assert_tests.cpp" 
	"src/litl-engine/scene/scene_tests.cpp" 
	"src/litl-core/math/bounds_tests.cpp"  
	"src/litl-engine/scene/uniformGridPartition_tests.cpp" 
	"src/litl-core/handles_tests.cpp" 
	"src/litl-core/containers/alignedByteBuffer_tests.cpp" 
	"src/litl-core/containers/flatHashSet_tests.cpp" 
	"src/litl-engine/scene/sceneChangeProcessor_tests.cpp" 
	"src/litl-core/task_tests.cpp" 
	"src/litl-core/moveOnlyFunc_tests.cpp" 
	"src/litl-engine/asset_tests.cpp" 
	"src/litl-import/importObj_tests.cpp" 
	"src/litl-import/litlbmsh_tests.cpp" 
	"src/litl-core/math/normals_tests.cpp" 
	"src/litl-core/math/uncommon_tests.cpp" 
	"src/litl-core/math/geomesh_tests.cpp" 
	"src/litl-import/importLitlMat_tests.cpp" 
	"src/litl-import/importSlang_tests.cpp" 
	"src/litl-import/importFbx_tests.cpp" 
	"src/litl-core/file_tests.cpp" 
	"src/litl-import/importService_tests.cpp" 
	"src/litl-core/formats/dataFormats_tests.cpp" 
	"src/litl-import/importTga_tests.cpp" 
	"src/litl-core/formats/srgb_tests.cpp" 
	"src/litl-core/math/textureUtils_tests.cpp" 
	"src/litl-renderer/utility_tests.cpp" 
	"src/litl-core/string_tests.cpp" 
	"src/litl-import/importBmp_tests.cpp" 
	"src/litl-import/importPng_tests.cpp"
	"src/litl-renderer/texture_tests.cpp" 
	"src/litl-ecs/systemTraits_tests.cpp" 
	"src/litl-import/importGlb_tests.cpp" 
	"src/litl-import/textureIntermediateData_tests.cpp"
	"src/litl-platform/input/inputCallbacks_tests.cpp" 
	"src/litl-platform/input/inputCapture_tests.cpp" 
	"src/litl-platform/input/inputSource_tests.cpp"  
	"src/litl-platform/input/input_tests.cpp" 
	"src/litl-platform/input/inputActions_tests.cpp" 
	"src/litl-core/math/projection_tests.cpp" 
	"src/litl-platform/window/windowCallbacks_tests.cpp" 
	"src/litl-core/job/perJobVector_tests.cpp" 
	"src/litl-core/layerRangeAllocator_tests.cpp" 
	"src/litl-engine/lights/shadowAllocator_tests.cpp" 
	"src/litl-engine/lights/pointShadows_tests.cpp" 
	"src/litl-engine/lights/directionalLight_tests.cpp" 
	"src/litl-engine/lights/pointLight_tests.cpp" 
	"src/litl-engine/lights/lightClusters_tests.cpp" 
	"src/litl-core/math/shadowsMath_tests.cpp" 
	"src/litl-engine/render/resourceStateTracker_tests.cpp"
	"src/litl-renderer/frameBufferedSlotWrites_tests.cpp"
	"src/litl-renderer/gpuTimestampScopes_tests.cpp"
	"src/litl-renderer/gpuTimingAverager_tests.cpp"
	"src/litl-engine/objects/camera_tests.cpp"
	"src/litl-engine/cameras/cameraSettings_tests.cpp"
	"src/litl-engine/models/materialOverrides_tests.cpp"
	"src/litl-engine/models/model_tests.cpp"
	"src/litl-engine/render/cameraTargets_tests.cpp"
	"src/litl-engine/render/gbufferShader_tests.cpp"
	"src/litl-engine/render/postProcessSettings_tests.cpp"
	"src/litl-engine/render/taa_tests.cpp"
	"src/litl-engine/gameModule_tests.cpp"
	"src/litl-engine/project_tests.cpp"
	"src/litl-core/reflection/reflection_tests.cpp"
	"src/litl-core/shortText_tests.cpp"
	"src/litl-engine/ecs/engineComponents_tests.cpp"
	"src/litl-engine/descriptions_tests.cpp"
	"src/litl-engine/serialization/describedJson_tests.cpp")

target_link_libraries(litl-tests
	PRIVATE
		litl-engine
		Catch2::Catch2WithMain
)

target_compile_features(litl-tests PUBLIC cxx_std_23)
target_compile_definitions(litl-tests PRIVATE "LITL_TESTS_SOURCE_FOLDER=\"${CMAKE_SOURCE_DIR}\"")

if (MSVC)
	target_compile_options(litl-tests PRIVATE /EHs-c- /D_HAS_EXCEPTIONS=0 /GR-)
else()
	target_compile_options(litl-tests PRIVATE -fno-exceptions -fno-rtti)
endif()

target_include_directories(litl-tests
	PRIVATE 
		"${CMAKE_CURRENT_SOURCE_DIR}/include"
		"${CMAKE_SOURCE_DIR}/litl/editor/include")		# Only for the parts of the editor that are just a header

# ------------------------------------------------------------------------------------------
# data copy
# ------------------------------------------------------------------------------------------

add_custom_target(copy-tests-data
	COMMAND ${CMAKE_COMMAND} -E copy_directory
	"${CMAKE_CURRENT_SOURCE_DIR}/data/"
	"${CMAKE_CURRENT_BINARY_DIR}/data"
	COMMENT "Copying test data ...")

add_dependencies(litl-tests copy-tests-data)

# The engine shaders, for tests that compile or reflect the real thing. Always copied, so that editing only a shader is picked up.
add_custom_target(copy-tests-engine-shaders
	COMMAND ${CMAKE_COMMAND} -E copy_directory
	"${CMAKE_SOURCE_DIR}/assets/litl/shaders"
	"${CMAKE_CURRENT_BINARY_DIR}/assets/litl/shaders"
	COMMENT "Copying engine shaders for tests ...")

add_dependencies(litl-tests copy-tests-engine-shaders)

# ------------------------------------------------------------------------------------------
# individual asset copy
# ------------------------------------------------------------------------------------------

set (LITL_TEST_ASSETS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/data/assets")

set (LITL_TESTS_ASSETS
	"${LITL_TEST_ASSETS_DIR}/mesh/bunny.obj"
	"${LITL_TEST_ASSETS_DIR}/mesh/cube.fbx"
	"${LITL_TEST_ASSETS_DIR}/materials/test.litlmat"
	"${LITL_TEST_ASSETS_DIR}/models/sponza.obj"
	"${LITL_TEST_ASSETS_DIR}/models/sponza.mtl"
	"${LITL_TEST_ASSETS_DIR}/models/test_cube.glb"
	"${LITL_TEST_ASSETS_DIR}/shaders/test.slang"
	"${LITL_TEST_ASSETS_DIR}/textures/test_bmp.bmp"
	"${LITL_TEST_ASSETS_DIR}/textures/test_png.png"
	"${LITL_TEST_ASSETS_DIR}/textures/test_tga.tga"
)

foreach(TEST_ASSET_PATH IN LISTS LITL_TESTS_ASSETS)
	# Get just the sub-path (ie "mesh/bunny.obj")
	string(REPLACE ${LITL_TEST_ASSETS_DIR} "" RELATIVE_ASSET "${TEST_ASSET_PATH}")

	add_custom_command(
		TARGET litl-tests POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E copy_if_different
			${TEST_ASSET_PATH}
			"$<TARGET_FILE_DIR:litl-tests>/assets/${RELATIVE_ASSET}"
		COMMENT "Updating asset: ${RELATIVE_ASSET}"
		VERBATIM
	)
endforeach()

# ------------------------------------------------------------------------------------------
# test discovery
# ------------------------------------------------------------------------------------------

catch_discover_tests(litl-tests)

# ------------------------------------------------------------------------------------------
# game modules
# ------------------------------------------------------------------------------------------

if (LITL_BUILD_SHARED_ENGINE)
	add_subdirectory(module)
endif()
