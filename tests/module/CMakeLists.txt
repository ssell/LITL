# ------------------------------------------------------------------------------------------
# litl-module-tests
#
# Tests that need actual game modules (DLLs). Only added if LITL_BUILD_SHARED_ENGINE is set, as litl-tests uses the static engine.
# ------------------------------------------------------------------------------------------

function(litl_module_test_options TARGET)
	target_link_libraries(${TARGET} PRIVATE litl-engine-shared)
	target_include_directories(${TARGET} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src" "${CMAKE_SOURCE_DIR}/tests/include")

	# Standard library types are passed between the tests, the engine, and the modules. So they all need the same settings.
	target_compile_options(${TARGET} PRIVATE /EHs-c- /D_HAS_EXCEPTIONS=0 /GR-)
endfunction()

add_library(litl-test-module SHARED "src/testModule.cpp")
litl_module_test_options(litl-test-module)

# The same module, but claims that it was built with other engine headers.
add_library(litl-test-module-outdated SHARED "src/testModule.cpp")
litl_module_test_options(litl-test-module-outdated)
target_compile_definitions(litl-test-module-outdated PRIVATE LITL_TEST_MODULE_OUTDATED)

add_executable(litl-module-tests "src/gameModule_tests.cpp")
litl_module_test_options(litl-module-tests)
target_link_libraries(litl-module-tests PRIVATE Catch2::Catch2WithMain)
add_dependencies(litl-module-tests litl-test-module litl-test-module-outdated)

# Before the test discovery, as that runs the program.
add_custom_command(TARGET litl-module-tests POST_BUILD
	COMMAND ${CMAKE_COMMAND} -E copy_if_different
	$<TARGET_FILE:litl-engine-shared>
	$<TARGET_FILE_DIR:litl-module-tests>
)

catch_discover_tests(litl-module-tests)
