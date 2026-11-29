# test/plugin_api — plugin API test suite.
#
# Every target here is registered with CTest under a plugin_api* name so
# the suite runs with:  ctest -R plugin_api
# Populated across the plugin-API refactor phases:
#   F2: class-based plugins (CS_PLUGIN), dependency ordering, missing-dep
#       refusal, config round-trip — driven by run_tests.py against a
#       real server boot.
#   F4/F5/F8: events, registries, Lua sandbox vs trusted (later phases).
#
# Build everything the suite needs with:
#   cmake --build <build> --target plugin_api_suite

# ---- suite target ----
# Pulls in the server binary and every test plugin. The Lua test plugins
# are plain files: run_tests.py copies them from the source tree.
add_custom_target(plugin_api_suite
    DEPENDS CurseStone cursestone-example-cpp cursestone-example-plugin
    COMMENT "Building the plugin_api test suite (server + test plugins)"
)

# ---- native test plugins (class-based CS_PLUGIN backend) ----
# Real shared libraries built exactly like a third-party plugin: against
# the public SDK headers, linked to cursestone::sdk, no "lib" prefix.
foreach(name IN ITEMS TestBase TestDep TestMissingDep TestEvents TestWrongHash)
    add_library(${name} SHARED plugins/${name}.cpp)
    set_target_properties(${name} PROPERTIES
        PREFIX ""
        CXX_VISIBILITY_PRESET hidden
    )
    # The public SDK headers (cursestone::) cover the common path; deep
    # access to a real class (World::name() here) includes its core
    # header — the supported "no limits" path for in-tree plugins.
    target_include_directories(${name} PRIVATE ${CMAKE_SOURCE_DIR}/src)
    # Stamp the descriptor with THIS SDK's ABI hash (F8 validation).
    target_compile_definitions(${name} PRIVATE
        CURSESTONE_ABI_HASH="${CURSESTONE_ABI_HASH}")
    target_link_libraries(${name} PRIVATE cursestone::sdk)
    add_dependencies(plugin_api_suite ${name})
endforeach()

# ---- the integration test ----
# run_tests.py boots the real server against a throwaway data dir that
# contains the test plugins, drives the console through stdin, and
# asserts the ordering/refusal markers in the server log.
add_test(
    NAME plugin_api
    COMMAND
        ${CMAKE_SOURCE_DIR}/test/plugin_api/run_tests.py
        $<TARGET_FILE:CurseStone>
        $<TARGET_FILE:TestBase>
        $<TARGET_FILE:TestDep>
        $<TARGET_FILE:TestMissingDep>
        $<TARGET_FILE:TestEvents>
        $<TARGET_FILE:TestWrongHash>
        ${CMAKE_SOURCE_DIR}/test/plugin_api/lua
)
set_tests_properties(plugin_api PROPERTIES
    TIMEOUT 180
)
