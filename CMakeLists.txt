cmake_minimum_required (VERSION 3.16)
project (litl VERSION 1.0.0 LANGUAGES C CXX)

include(FetchContent)
include(cmake/litlAddGame.cmake)

# ------------------------------------------------------------------------------------------
# -- Options
# ------------------------------------------------------------------------------------------

option(LITL_BUILD_TESTS "Build Tests" ON)
option(LITL_ENABLE_VULKAN "Enable Vulkan Renderer" ON)
option(LITL_ENABLE_PLATFORM_GLFW "Enable GLFW Platform" ON)
option(LITL_BUILD_SHARED_ENGINE "Also build the engine as a single DLL, along with the editor and game modules (experimental)" OFF)

# ------------------------------------------------------------------------------------------
# -- Compiler Setup
# ------------------------------------------------------------------------------------------

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# set(CMAKE_COMPILE_WARNING_AS_ERROR ON)
# ^ this would be nice, but multiple dependencies (VMA, rapidobj, etc.) currently have warnings that break compilation ...

# Builds the given source files with optimizations even in Debug. Intended for the few hot loops (image decoding, etc.) that make Debug builds
# painfully slow to load assets. Stepping through these files in a debugger is less reliable, so remove a file from its list while debugging it.
# Must be called from the same CMakeLists.txt that adds the files to a target.
function(litl_optimize_in_debug)
	if (MSVC AND CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
		# clang-cl lets these override the default /Ob0 /Od /RTC1. Note that cl.exe instead rejects combining /RTC1 with /O2.
		set(litl_optimize_flags "$<$<CONFIG:Debug>:/O2;/Ob2>")
	elseif (NOT MSVC)
		set(litl_optimize_flags "$<$<CONFIG:Debug>:-O2>")
	else()
		return()
	endif()

	set_property(SOURCE ${ARGN} APPEND PROPERTY COMPILE_OPTIONS "${litl_optimize_flags}")
endfunction()

# ------------------------------------------------------------------------------------------
# -- Shared Common and Deps
# ------------------------------------------------------------------------------------------

# Assets
set(LITL_ASSETS_DIR "${CMAKE_SOURCE_DIR}/assets")

# The engine DLL, and everything that uses it, goes into a single folder. Windows looks for DLLs next to the executable, as does the
# editor for game modules. This also keeps Debug and Release apart, as each build has its own.
set(LITL_SHARED_BIN_DIR "${CMAKE_BINARY_DIR}/bin")

# ------------------------------------------------------------------------------------------
# -- Child Directories
# ------------------------------------------------------------------------------------------

add_subdirectory(litl/core)
add_subdirectory(litl/import)
add_subdirectory(litl/ecs)
add_subdirectory(litl/renderer)
add_subdirectory(litl/platform)
add_subdirectory(litl/engine)
add_subdirectory(samples)

if (LITL_ENABLE_VULKAN)
	add_subdirectory(litl/renderer-vulkan)
endif() 

if (LITL_ENABLE_PLATFORM_GLFW)
	add_subdirectory(litl/platform-glfw)
endif()

if (LITL_BUILD_SHARED_ENGINE)
	add_subdirectory(litl/engine-shared)
	add_subdirectory(litl/editor)
endif()

if (LITL_BUILD_TESTS)
	add_subdirectory(tests)
endif()