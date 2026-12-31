# ------------------------------------------------------------------------------------------
# litl-editor
#
# Opens a project file (.litlproj), and loads and runs its game module (DLL), with the UI of the editor on top.
# Only added if LITL_BUILD_SHARED_ENGINE is set.
# ------------------------------------------------------------------------------------------

# Dear ImGui. Only the editor uses it, and neither the engine nor the games do.
# From the docking branch, which gets the same releases. Without it, panels can not be attached to each other.
# It has no CMake files of its own. Its backends are not used, as the editor draws and handles input through the engine.
FetchContent_Declare(imgui GIT_REPOSITORY https://github.com/ocornut/imgui.git GIT_TAG v1.93.1-docking GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(imgui)

add_library(imgui STATIC
	"${imgui_SOURCE_DIR}/imgui.cpp"
	"${imgui_SOURCE_DIR}/imgui_demo.cpp"
	"${imgui_SOURCE_DIR}/imgui_draw.cpp"
	"${imgui_SOURCE_DIR}/imgui_tables.cpp"
	"${imgui_SOURCE_DIR}/imgui_widgets.cpp"
)

target_include_directories(imgui SYSTEM PUBLIC "${imgui_SOURCE_DIR}")

# Otherwise typed characters beyond 16 bits, such as emoji, are replaced.
target_compile_definitions(imgui PUBLIC IMGUI_USE_WCHAR32)

add_executable(litl-editor
	"src/litl-editor/editorCamera.cpp"
	"src/litl-editor/editorUi.cpp"
	"src/litl-editor/panels/editorPanel.cpp"
	"src/litl-editor/panels/entityTreePanel.cpp"
	"src/litl-editor/panels/gpuTimingsPanel.cpp"
	"src/litl-editor/panels/inspectorPanel.cpp"
	"src/litl-editor/main.cpp"
	"src/litl-editor/panels/outputPanel.cpp"
	"src/litl-editor/uiInput.cpp"
	"src/litl-editor/uiRenderer.cpp"
)

target_include_directories(litl-editor PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(litl-editor PRIVATE litl-engine-shared imgui)

# Next to the engine DLL and the game modules.
set_target_properties(litl-editor PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${LITL_SHARED_BIN_DIR}")

# Uses the engine assets in the source folder and not a copy, so that changes to them are never lost.
target_compile_definitions(litl-editor PRIVATE "LITL_ENGINE_ASSETS_FOLDER=\"${LITL_ASSETS_DIR}\"")

# Standard library types are passed between the editor, the engine, and the module. So they all need the same settings.
target_compile_options(litl-editor PRIVATE /EHs-c- /D_HAS_EXCEPTIONS=0 /GR-)
