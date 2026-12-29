add_library(litl-engine STATIC
	"src/engine.cpp"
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

target_link_libraries(litl-engine 
	PUBLIC 
		litl-core 
		litl-import
		litl-ecs
		litl-renderer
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