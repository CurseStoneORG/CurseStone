# test/plugin_api — plugin API test suite.
#
# Every target here is registered with CTest under a plugin_api* name so
# the suite runs with:  ctest -R plugin_api
# Populated across the plugin-API refactor phases:
#   F1: SDK boundary link test (external consumer shape).
#   F2: plugin base class + dependency load order (native + ABI hash).
#   F4: event priority / cancellation / custom events.
#   F5: registries (commands, entities, items).
#   F8: Lua sandbox vs trusted + execution limits.
enable_testing()

# ---- SDK boundary (F1) ----
# An external consumer shape: link the exported target, include only the
# public include dir plus the in-tree core headers, address the exported
# singletons, and never define anything. A missing CS_API mark shows up
# here as an undefined reference at link time.
add_executable(plugin_api_sdk_link SdkLink.cpp)
target_include_directories(plugin_api_sdk_link PRIVATE
    ${CMAKE_SOURCE_DIR}/src
)
target_link_libraries(plugin_api_sdk_link PRIVATE cursestone::sdk)
add_test(NAME plugin_api_sdk_link COMMAND plugin_api_sdk_link)
