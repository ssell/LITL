cmake_minimum_required (VERSION 3.10)
project (litl-samples-triangle VERSION 1.0.0 LANGUAGES C CXX)

add_executable(litl-samples-triangle)

target_sources(litl-samples-triangle 
	PRIVATE
		"src/main.cpp")

target_include_directories(litl-samples-triangle 
	PUBLIC 
		"${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_link_libraries(litl-samples-triangle PRIVATE litl-engine)
target_compile_definitions(litl-samples-triangle PRIVATE $<$<CONFIG:Debug>:DEBUG>)

# Copy the samples asset directory
add_custom_command(TARGET litl-samples-triangle POST_BUILD
	COMMAND ${CMAKE_COMMAND} -E copy_directory
		"${CMAKE_CURRENT_SOURCE_DIR}/assets"
		$<TARGET_FILE_DIR:litl-samples-triangle>/assets
)

# Copy the common LITL asset directory. The engine needs its own shaders (composite, etc.) to draw anything to the window.
add_custom_command(TARGET litl-samples-triangle POST_BUILD
	COMMAND ${CMAKE_COMMAND} -E copy_directory
		${LITL_ASSETS_DIR}
		$<TARGET_FILE_DIR:litl-samples-triangle>/assets
)
