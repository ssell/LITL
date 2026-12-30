# ------------------------------------------------------------------------------------------
# litl-editor
#
# Opens a project file (.litlproj), and loads and runs its game module (DLL). There is no UI yet.
# Only added if LITL_BUILD_SHARED_ENGINE is set.
# ------------------------------------------------------------------------------------------

add_executable(litl-editor "src/main.cpp")

target_link_libraries(litl-editor PRIVATE litl-engine-shared)

# Next to the engine DLL and the game modules.
set_target_properties(litl-editor PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${LITL_SHARED_BIN_DIR}")

# Uses the engine assets in the source folder and not a copy, so that changes to them are never lost.
target_compile_definitions(litl-editor PRIVATE "LITL_ENGINE_ASSETS_FOLDER=\"${LITL_ASSETS_DIR}\"")

# Standard library types are passed between the editor, the engine, and the module. So they all need the same settings.
target_compile_options(litl-editor PRIVATE /EHs-c- /D_HAS_EXCEPTIONS=0 /GR-)
