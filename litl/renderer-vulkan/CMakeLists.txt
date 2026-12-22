# Vulkan
find_package(Vulkan REQUIRED)

if (VULKAN_FOUND)
	message(STATUS "Vulkan SDK found")
else()
	message(FATAL_ERROR "Vulkan SDK not found!")
endif()

# Volk
FetchContent_Declare(volk GIT_REPOSITORY https://github.com/zeux/volk.git GIT_TAG 1.4.350 GIT_SHALLOW TRUE SYSTEM)
set(VOLK_PULL_IN_VULKAN ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(volk)

# Vulkan Memory Allocator (VMA)
FetchContent_Declare(VulkanMemoryAllocator GIT_REPOSITORY https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator.git GIT_TAG v3.3.0 GIT_SHALLOW TRUE SYSTEM)
FetchContent_MakeAvailable(VulkanMemoryAllocator)

add_library(litl-renderer-vulkan STATIC
	"src/litl-renderer-vulkan/renderer.cpp"
	"src/litl-renderer-vulkan/resourceManager.cpp" 
	"src/litl-renderer-vulkan/swapChainSupport.cpp"
	"src/litl-renderer-vulkan/impl/impl.cpp"
	"src/litl-renderer-vulkan/ops/rendererResourceOps.cpp" 
	"src/litl-renderer-vulkan/ops/rendererDrawOps.cpp" 
	"src/litl-renderer-vulkan/ops/rendererCommandOps.cpp"  
	"src/litl-renderer-vulkan/resources/pipelineLayoutDescriptor.cpp" 
	"src/litl-renderer-vulkan/resources/cache/pipelineLayoutCache.cpp" 
	"src/litl-renderer-vulkan/conversions.cpp" 
	"src/litl-renderer-vulkan/ops/rendererTesting.cpp" 
	"src/litl-renderer-vulkan/ops/rendererMiscOps.cpp" 
	"src/litl-renderer-vulkan/resources/map/shaderModuleReferenceMap.cpp" 
	"src/litl-renderer-vulkan/resources/utility/stagingBuffer.cpp" 
	"src/litl-renderer-vulkan/resources/utility/stagingTexture.cpp" 
	"src/litl-renderer-vulkan/resources/cache/samplerCache.cpp" 
	"src/litl-renderer-vulkan/resources/utility/descriptorSetAllocator.cpp" 
	"src/litl-renderer-vulkan/resources/utility/descriptorSetChangeTracker.cpp"
	"src/litl-renderer-vulkan/resources/utility/destructionQueue.cpp" 
	"src/litl-renderer-vulkan/requiredFeatures.cpp" 
	"src/litl-renderer-vulkan/rendererContext.cpp" 
	"src/litl-renderer-vulkan/resources/utility/textureTable.cpp" 
	"src/litl-renderer-vulkan/resources/utility/samplerArray.cpp" 
	"src/litl-renderer-vulkan/resources/utility/timestampQueryPool.cpp" 
	"src/litl-renderer-vulkan/platformSpecific.cpp" )

target_include_directories(litl-renderer-vulkan
	PUBLIC
		"${CMAKE_CURRENT_SOURCE_DIR}/include"
	PRIVATE
		${Vulkan_INCLUDE_DIRS}
)

# Tell every translation unit that includes vulkan.h to skip prototypes so Volk's function pointers are the only entry points.
target_compile_definitions(litl-renderer-vulkan
	PUBLIC
		VK_NO_PROTOTYPES
)

target_link_libraries(litl-renderer-vulkan
	PRIVATE
		litl-core
		litl-renderer
		litl-platform
		glfw
		Vulkan::Headers
		GPUOpen::VulkanMemoryAllocator
		volk::volk_headers
)

target_compile_features(litl-renderer-vulkan PUBLIC cxx_std_23)


if (MSVC)
	target_compile_options(litl-renderer-vulkan PRIVATE /EHs-c- /D_HAS_EXCEPTIONS=0 /GR-)
	target_compile_definitions(litl-renderer-vulkan PRIVATE $<$<PLATFORM_ID:Windows>:VK_USE_PLATFORM_WIN32_KHR>)
else()
	target_compile_options(litl-renderer-vulkan PRIVATE -fno-exceptions -fno-rtti)
endif()