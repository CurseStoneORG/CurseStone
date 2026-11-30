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
    DEPENDS CurseStone cursestone-example-cpp
    COMMENT "Building the plugin_api test suite (server + test plugins)"
)

# ---- native test plugins (class-based CS_PLUGIN backend) ----
# Real shared libraries built exactly like a third-party plugin: against
# the public SDK headers, linked to cursestone::sdk, no "lib" prefix.
foreach(name IN ITEMS TestBase TestDep TestMissingDep TestEvents TestWrongHash TestThrow
                     TestCrtDebug)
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

# W3: TestCrtDebug carries the DEBUG CRT banner inside the otherwise-
# Release build. On MSVC, _DEBUG + _ITERATOR_DEBUG_LEVEL=2 flip this TU's
# CS_CRT_FLAGS to "debug" (the release runtime DLLs are still linked —
# the plugin loads fine, which is the point: the LOADER must refuse it
# via the descriptor banner before any STL crosses the boundary). On
# non-MSVC the banner is empty and the plugin loads like any other —
# the driver asserts the platform split.
if(MSVC)
    target_compile_definitions(TestCrtDebug PRIVATE _DEBUG _ITERATOR_DEBUG_LEVEL=2)
endif()

# The F10 external probe rides the suite: building the suite builds it.
# The NPC example rides too: a stale EXCLUDE_FROM_ALL .so would otherwise
# fail its E1010 stamp check mid-suite (every public-header edit bumps the
# ABI hash) and the driver would wait out its marker timeouts.
add_dependencies(plugin_api_suite entity_probe cursestone-example-npc)

# ---- the integration test ----
# run_tests.py boots the real server against a throwaway data dir that
# contains the test plugins, drives the console through stdin, and
# asserts the ordering/refusal markers in the server log.
# ---- C ABI removal regression (LegacyShell) ----
# A bare shared library with no CurseStone SDK entry symbols: what an old
# legacy-C-ABI plugin looks like now. The loader must refuse it with the
# actionable 1008 diagnostic.
add_library(cursestone-legacy-shell SHARED plugins/LegacyShell.c)
set_target_properties(cursestone-legacy-shell PROPERTIES PREFIX "")
add_dependencies(plugin_api_suite cursestone-legacy-shell)

# ---- F10 external SDK consumer (EntityProbe) ----
# A standalone CMake project built against the INSTALLED SDK (its own
# find_package(CurseStone) run, zero access to the source tree): the
# proof that the installed surface (facades + <cursestone/core/...>
# mirror) is complete enough to subclass the real entity classes.
set(CS_SDK_INSTALL_DIR ${CMAKE_BINARY_DIR}/sdk-install)
set(CS_PROBE_BUILD_DIR ${CMAKE_BINARY_DIR}/external/entity-probe)
# The probe MUST match the server's configuration. MSBuild is
# multi-config and a plain --build defaults to Debug: a Debug-built DLL
# linked against a Release server aborts the loader at descriptor read
# (std::vector<std::string> layout flips with _ITERATOR_DEBUG_LEVEL —
# MSVC C2280-class failure that Linux cannot see, where libstdc++ keeps
# one layout). Pin the probe configure to Release-only and build
# --config Release so every generator lands on the matching DLL; the
# driver receives the probe BUILD DIRECTORY and locates the library
# itself — config-dir-proof on every generator.
add_custom_target(entity_probe
    # The install step ships the SDK shared library, so the target needs
    # the library edge — without it a suite-only build races the install
    # against the SDK link (full-tree builds never saw it).
    DEPENDS cursestone-sdk
    COMMAND ${CMAKE_COMMAND} --install ${CMAKE_BINARY_DIR} --prefix ${CS_SDK_INSTALL_DIR}
    COMMAND ${CMAKE_COMMAND} -S ${CMAKE_CURRENT_SOURCE_DIR}/external/EntityProbe
            -B ${CS_PROBE_BUILD_DIR}
            -G Ninja
            -DCMAKE_PREFIX_PATH=${CS_SDK_INSTALL_DIR}
            -DCMAKE_CONFIGURATION_TYPES=Release
            # F15: the ARM64 job builds the suite as a cross build; the
            # probe must receive this build's toolchain or its external
            # configure would produce a host-architecture library that no
            # guest boot can load. On native builds these values are the
            # host's own — a no-op.
            -DCMAKE_SYSTEM_NAME=${CMAKE_SYSTEM_NAME}
            -DCMAKE_SYSTEM_PROCESSOR=${CMAKE_SYSTEM_PROCESSOR}
            -DCMAKE_C_COMPILER=${CMAKE_C_COMPILER}
            -DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER}
    COMMAND ${CMAKE_COMMAND} --build ${CS_PROBE_BUILD_DIR} --config Release
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
    COMMENT "Building the F10 external EntityProbe against the installed SDK"
    VERBATIM
)

# Windows cannot exec a .py directly — run it through the interpreter.
add_test(
    NAME plugin_api
    COMMAND
        ${Python3_EXECUTABLE}
        ${CMAKE_SOURCE_DIR}/test/plugin_api/run_tests.py
        $<TARGET_FILE:CurseStone>
        $<TARGET_FILE:TestBase>
        $<TARGET_FILE:TestDep>
        $<TARGET_FILE:TestMissingDep>
        $<TARGET_FILE:TestEvents>
        $<TARGET_FILE:TestWrongHash>
        ${CMAKE_SOURCE_DIR}/test/plugin_api/lua
        ${CS_PROBE_BUILD_DIR}
        $<TARGET_FILE:cursestone-legacy-shell>
        $<TARGET_FILE:TestThrow>
        $<TARGET_FILE:TestCrtDebug>
)
set_tests_properties(plugin_api PROPERTIES
    # Two full boots (packet-hooks OFF/ON) with generous marker waits;
    # Windows runners boot far slower than the sandbox, and a kill at
    # the ceiling loses the driver's diagnostics.
    TIMEOUT 900
)
