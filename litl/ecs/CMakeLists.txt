add_library(litl-ecs STATIC 
	"src/litl-ecs/world.cpp" 
	"src/litl-ecs/archetype/archetype.cpp" 
	"src/litl-ecs/archetype/chunk.cpp" 
	"src/litl-ecs/archetype/archetypeRegistry.cpp" 
	"src/litl-ecs/archetype/chunkLayout.cpp" 
	"src/litl-ecs/component.cpp" 
	"src/litl-ecs/componentRegistry.cpp" 
	"src/litl-ecs/entity/entityRegistry.cpp" 
	"src/litl-ecs/system/systemGraph.cpp" 
	"src/litl-ecs/system/systemManager.cpp"
	"src/litl-ecs/system/system.cpp"
	"src/litl-ecs/system/systemRegistry.cpp"
	"src/litl-ecs/system/systemCollection.cpp"  
	"src/litl-ecs/system/systemCollectionContext.cpp" 
	"src/litl-ecs/system/systemInfoGraph.cpp" 
	"src/litl-ecs/entity/entityCommands.cpp" 
	"src/litl-ecs/entity/entityCommandQueue.cpp" 
	"src/litl-ecs/entity/entityCommandProcessor.cpp" 
	"src/litl-ecs/archetype/archetypeComponents.cpp" 
	"src/litl-ecs/entity/entityRecord.cpp")

target_include_directories(litl-ecs
	PUBLIC
		"${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_link_libraries(litl-ecs PRIVATE litl-core)

target_compile_features(litl-ecs
	PUBLIC
		cxx_std_23
)

if (MSVC)
	target_compile_options(litl-ecs PRIVATE /EHs-c- /D_HAS_EXCEPTIONS=0 /GR-)
else()
	target_compile_options(litl-ecs PRIVATE -fno-exceptions -fno-rtti)
endif()