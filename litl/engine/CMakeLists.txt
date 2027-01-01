add_library(litl-engine STATIC
	"src/engine.cpp"
	"src/gameModule.cpp"
	"src/project.cpp"
	"src/frameLimiter.cpp" 
	"src/config.cpp" 
	"src/bootstrap.cpp" 
	"src/scene/scenegraph.cpp" 
	"src/scene/partition/uniformGridPartition.cpp" 
	"src/scene/sceneManager.cpp" 
	"src/scene/scene.cpp"  
	"src/scene/sceneView.cpp" 
	"src/engineCallbacks.cpp" 
	"src/scene/sceneChangeProcessor.cpp"
	"src/containers/containerSpecializations.cpp"
	"src/objects/objectPool.cpp" 
	"src/objects/mesh.cpp" 
	"src/objects/gpuBuffer.cpp"  
	"src/scene/sceneTransforms.cpp" 
	"src/scene/sceneCulling.cpp"  
	"src/objects/camera.cpp" 
	"src/scene/sceneCameras.cpp" 
	"src/cameras/cameraManager.cpp"
	"src/cameras/cameraSettings.cpp"
	"src/cameras/cameraSettingsSystem.cpp"
	"src/models/materialOverrides.cpp"
	"src/models/materialOverridesManager.cpp"
	"src/models/materialOverridesSystem.cpp"
	"src/models/modelManager.cpp"
	"src/models/modelMaterials.cpp"
	"src/models/modelSystem.cpp"
	"src/ecs/engineComponents.cpp"
	"src/serialization/describedJson.cpp"
	"src/ecs/systems/cullingSystem.cpp" 
	"src/render/passes/renderPass.cpp" 
	"src/render/renderManager.cpp" 
	"src/objects/material/material.cpp" 
	"src/assets/assetManager.cpp" 
	"src/tasks/taskManager.cpp" 
	"src/objects/texture.cpp" 
	"src/objects/text.cpp" 
	"src/tasks/ownedTask.cpp" 
	"src/assets/textAsset.cpp" 
	"src/assets/textureAsset.cpp" 
	"src/assets/meshAsset.cpp" 
	"src/assets/materialAsset.cpp"  
	"src/objects/material/materialProperties.cpp" 
	"src/objects/material/materialManager.cpp" 
	"src/ecs/systems/activeMaterialSystem.cpp" 
	"src/objects/material/deferredMaterialCommands.cpp"  
	"src/assets/shaderAsset.cpp" 
	"src/objects/shader.cpp"
	"src/assets/assetDependencies.cpp" 
	"src/assets/asset.cpp" 
	"src/objects/material/materialBindings.cpp"  
	"src/assets/modelAsset.cpp"  
	"src/assets/assetLoadTask.cpp"  
	"src/ecs/systems/modelInstantiationSystem.cpp" 
	"src/utility.cpp" 
	"src/ecs/systems/meshInstantiationSystem.cpp"
	"src/assets/fileAssetSource.cpp" 
	"src/platformFactory.cpp"
	"src/objects/renderTexture.cpp" 
	"src/render/passes/forwardOpaquePass.cpp" 
	"src/render/passes/gbufferPass.cpp"
	"src/render/passes/deferredLightingPass.cpp"
	"src/render/passes/ssaoPass.cpp"
	"src/render/passes/lightClusterPass.cpp"
	"src/render/passes/bloomPass.cpp"
	"src/render/passes/taaPass.cpp"
	"src/render/passes/compositePass.cpp" 
	"src/render/passes/depthOnlyPass.cpp" 
	"src/render/passes/forwardTransparentPass.cpp"
	"src/lights/lightManager.cpp"
 "src/lights/directional/directionalLightSystem.cpp" "src/lights/directional/directionalLight.cpp" "src/lights/point/pointLightSystem.cpp" "src/lights/point/pointLight.cpp" "src/render/passes/shadowPass.cpp" "src/render/renderView.cpp" "src/lights/shadows/shadowAllocator.cpp" "src/lights/shadows/shadowManager.cpp" "src/lights/shadows/shadowConfiguration.cpp" "src/lights/shadows/pointShadows.cpp" "src/render/resourceStateTracker.cpp" "src/render/cameraTargetRegistry.cpp" "src/render/cameraTargets.cpp" "src/render/postProcessSettings.cpp" "src/render/taa.cpp" "src/render/passes/computePass.cpp")

target_include_directories(litl-engine PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")

# Hash of all public engine headers (see gameModule.hpp). Generated during the build, whenever one of the headers changes.
set(LITL_GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
set(LITL_HASH_FILE "${LITL_GENERATED_DIR}/litl-engine/headersHash.hpp")
set(LITL_HASH_SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/cmake/writeHeadersHash.cmake")

file(GLOB_RECURSE LITL_PUBLIC_HEADERS CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/litl/*/include/*")
list(FILTER LITL_PUBLIC_HEADERS EXCLUDE REGEX "/litl/editor/include/")		# Not used by games. Same as in the script.

add_custom_command(
	OUTPUT "${LITL_HASH_FILE}"
	COMMAND ${CMAKE_COMMAND} "-DLITL_HEADERS_ROOT=${CMAKE_SOURCE_DIR}/litl" "-DLITL_HASH_FILE=${LITL_HASH_FILE}" -P "${LITL_HASH_SCRIPT}"
	DEPENDS ${LITL_PUBLIC_HEADERS} "${LITL_HASH_SCRIPT}"
	COMMENT "Hashing engine headers ..."
	VERBATIM
)

add_custom_target(litl-headers-hash DEPENDS "${LITL_HASH_FILE}")
add_dependencies(litl-engine litl-headers-hash)
target_include_directories(litl-engine PUBLIC "${LITL_GENERATED_DIR}")

target_link_libraries(litl-engine 
	PUBLIC 
		litl-core 
		litl-import
		litl-ecs
		litl-renderer
	PRIVATE
		glaze::glaze		# project files, described values
)

if (LITL_ENABLE_VULKAN)
	target_compile_definitions(litl-engine PUBLIC LITL_RENDERER_VULKAN)
	target_link_libraries(litl-engine PUBLIC litl-renderer-vulkan)
endif()

if (LITL_ENABLE_PLATFORM_GLFW)
	target_compile_definitions(litl-engine PUBLIC LITL_PLATFORM_GLFW)
	target_link_libraries(litl-engine PUBLIC litl-platform-glfw)
endif()

# Texture and model import dominates load times in Debug
litl_optimize_in_debug(
	"src/assets/textureAsset.cpp"
	"src/objects/texture.cpp")

target_compile_features(litl-engine PUBLIC cxx_std_23)

if (MSVC)
	target_compile_options(litl-engine PRIVATE /EHs-c- /D_HAS_EXCEPTIONS=0 /GR-)
else()
	target_compile_options(litl-engine PRIVATE -fno-exceptions -fno-rtti)
endif()