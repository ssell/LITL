# ------------------------------------------------------------------------------------------
# litl-module-host
#
# Loads a game module (DLL) at run time and runs it. A stand-in for the editor.
# Experimental (v0.6 step 0a). Only added if LITL_BUILD_SHARED_ENGINE is set.
# ------------------------------------------------------------------------------------------

add_executable(litl-module-host "src/main.cpp")

target_link_libraries(litl-module-host PRIVATE litl-engine-shared)

# Standard library types are passed between the host, the engine, and the module. So they all need the same settings.
target_compile_options(litl-module-host PRIVATE /EHs-c- /D_HAS_EXCEPTIONS=0 /GR-)

add_custom_command(TARGET litl-module-host POST_BUILD
	COMMAND ${CMAKE_COMMAND} -E copy_if_different
	$<TARGET_FILE:litl-engine-shared>
	$<TARGET_FILE_DIR:litl-module-host>
)
