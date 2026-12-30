# ------------------------------------------------------------------------------------------
# litl_add_game
#
# Adds a game that runs both in the editor and as its own program:
#
#     litl_add_game(litl-samples-boids
#         MODULE  boids                   # Name of the DLL, and the "module" in the project file (.litlproj)
#         SOURCES "src/boids.cpp" ...     # Must use LITL_GAME_MODULE once. See litl-engine/gameModule.hpp.
#     )
#
# The program is src/main.cpp, which is not part of SOURCES. Headers are in the include folder. Both are relative to the CMakeLists.txt
# that calls this.
#
#     LITL_BUILD_SHARED_ENGINE=ON     The game is a DLL (target <name>-module), which the program links to and litl-editor can load.
#     LITL_BUILD_SHARED_ENGINE=OFF    The game and the engine are part of the program.
#
# The program loads its assets from a copy of the engine assets next to it. The editor does not use that copy.
# ------------------------------------------------------------------------------------------

function(litl_add_game NAME)
	cmake_parse_arguments(PARSE_ARGV 1 GAME "" "MODULE" "SOURCES")

	if (NOT GAME_MODULE OR NOT GAME_SOURCES)
		message(FATAL_ERROR "litl_add_game(${NAME}) needs a MODULE and SOURCES")
	endif()

	add_executable(${NAME} "src/main.cpp")
	set(GAME_TARGETS ${NAME})

	if (LITL_BUILD_SHARED_ENGINE)
		add_library(${NAME}-module SHARED ${GAME_SOURCES})
		list(APPEND GAME_TARGETS ${NAME}-module)

		set_target_properties(${NAME}-module PROPERTIES OUTPUT_NAME "${GAME_MODULE}")
		set_target_properties(${GAME_TARGETS} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${LITL_SHARED_BIN_DIR}")

		target_link_libraries(${NAME}-module PUBLIC litl-engine-shared)
		target_link_libraries(${NAME} PRIVATE ${NAME}-module)

		# All games of a build share one folder. So copy the assets once, and not at the same time from the build step of each game.
		if (NOT TARGET litl-shared-assets)
			add_custom_target(litl-shared-assets
				COMMAND ${CMAKE_COMMAND} -E copy_directory "${LITL_ASSETS_DIR}" "${LITL_SHARED_BIN_DIR}/assets"
				COMMENT "Copying engine assets ..."
				VERBATIM
			)
		endif()

		add_dependencies(${NAME} litl-shared-assets)
	else()
		target_sources(${NAME} PRIVATE ${GAME_SOURCES})
		target_link_libraries(${NAME} PRIVATE litl-engine)

		add_custom_command(TARGET ${NAME} POST_BUILD
			COMMAND ${CMAKE_COMMAND} -E copy_directory "${LITL_ASSETS_DIR}" "$<TARGET_FILE_DIR:${NAME}>/assets"
			VERBATIM
		)
	endif()

	foreach(GAME_TARGET IN LISTS GAME_TARGETS)
		target_include_directories(${GAME_TARGET} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")
		target_compile_definitions(${GAME_TARGET} PRIVATE $<$<CONFIG:Debug>:DEBUG>)

		if (LITL_BUILD_SHARED_ENGINE)
			# Standard library types are passed between the programs, the engine, and the module. So they all need the same settings.
			target_compile_options(${GAME_TARGET} PRIVATE /EHs-c- /D_HAS_EXCEPTIONS=0 /GR-)
		endif()
	endforeach()
endfunction()
