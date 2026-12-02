#[[
/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
| \__/\ |_| | |  \__ \  __/\__/ / || (_) | | | |  __/
 \____/\__,_|_|  |___/\___\____/ \__\___/|_| |_|\___|

 * CurseStone | Open Source server Software
 *
 * Copyright (C) 2026 CurseStoneORG
 *
 * Developed by CurseStoneORG.
 * Built for an open and extensible Minecraft server ecosystem.
 *
 * Licensed under the GNU Lesser General Public License v3.0 or later.
 * You may study, modify, and redistribute this software under its license.
 *
 * License: https://www.gnu.org/licenses/lgpl-3.0.html
 * Repository: https://github.com/CurseStoneORG/CurseStone
 *
]]

cmake_minimum_required(VERSION 3.20)
project(CurseStone VERSION 1.0.4 LANGUAGES C CXX) # C is kept for third_party/lua

# ---- Language standards ----
# C20/C23 (c2x) for RakLib / NBT / Binary / math / chunk data structs.
# C++20 for game logic.
set(CMAKE_C_STANDARD 23)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ---- Build type defaults ----
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# ---- Warning level + debug symbols ----
# -g stays on in every build type (Release included): the shipped binary
# keeps its debug symbols, so a crash backtrace or core dump symbolizes
# without extra tooling. MSVC equivalent: /Zi + /DEBUG (PDB next to exe).
add_compile_options(
    $<$<C_COMPILER_ID:GNU,Clang,AppleClang>:-Wall>
    $<$<C_COMPILER_ID:GNU,Clang,AppleClang>:-Wextra>
    $<$<C_COMPILER_ID:GNU,Clang,AppleClang>:-g>
    $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wall>
    $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wextra>
    $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-g>
    $<$<CXX_COMPILER_ID:MSVC>:/W3>
    $<$<CXX_COMPILER_ID:MSVC>:/Zi>
)

# ---- Platform detection ----
if(ANDROID)
    include(${CMAKE_SOURCE_DIR}/cmake/Android.cmake)
elseif(WIN32)
    include(${CMAKE_SOURCE_DIR}/cmake/Windows.cmake)
endif()

# ---- F15: monolithic mode ----
# ONE self-contained executable per platform: the whole core is linked
# INSIDE the CurseStone executable and its CS_API surface stays exported
# (ENABLE_EXPORTS + --export-dynamic), so dlopen'd plugins resolve every
# SDK symbol — functions, public-class vtables and typeinfo — against
# the executable itself at load time. No libcursestone-sdk travels with
# the build, and plugins are still plain external .so files.
#
#   Linux x86_64 / Linux ARM64 / Android ARM64: ON by default — single
#     file deploys, plugins load against the executable.
#   Windows: OFF — the exe + cursestone-sdk.dll pair stays the layout;
#     MSVC import libs and the DLL search path are the native plugin
#     story there. Monolithic mode must not activate in the Windows CI.
#
# CURSESTONE_MONOLITHIC=OFF keeps the shared-library layout on every
# platform (the F9c split: launcher + SDK side by side, $ORIGIN RPATH).
if(WIN32)
    set(CS_MONOLITHIC_DEFAULT OFF)
else()
    set(CS_MONOLITHIC_DEFAULT ON)
endif()
option(CURSESTONE_MONOLITHIC
    "F15: link the whole core into the CurseStone executable; plugins resolve SDK symbols against it (ON on Linux/Android, OFF on Windows)"
    ${CS_MONOLITHIC_DEFAULT})

if(ANDROID AND CURSESTONE_MONOLITHIC)
    # The NDK toolchain file bakes -Wl,--no-undefined into the shared
    # linker flags — right for ordinary libraries, wrong for monolithic
    # plugins: their CS_API references MUST stay undefined at link time
    # and bind against the executable when the server dlopens them.
    # Token-exact removal (a plain string replace would also bite the
    # PREFIX of the NDK's -Wl,--no-undefined-version, leaving a stray
    # "-version" that clang rejects).
    foreach(_cs_flagvar CMAKE_SHARED_LINKER_FLAGS CMAKE_MODULE_LINKER_FLAGS)
        string(REPLACE " " ";" _cs_flags "${${_cs_flagvar}}")
        list(FILTER _cs_flags EXCLUDE REGEX "^-Wl,--no-undefined$")
        list(JOIN _cs_flags " " _cs_flags)
        set(${_cs_flagvar} "${_cs_flags}")
        unset(_cs_flags)
    endforeach()
endif()

# ---- Sources ----
# The whole core lives in the cursestone-sdk library — SHARED (the F9c
# split, CURSESTONE_MONOLITHIC=OFF) or OBJECT (F15 monolithic, linked
# into the CurseStone executable); the CurseStone executable is the thin
# launcher (signal wiring + main TU) on top of it. Native class-based
# plugins (include/cursestone/) are built against the SDK headers, so a
# plugin and the server share one copy of every singleton: through the
# shared library in split mode, through the executable in monolithic mode.
file(GLOB_RECURSE SOURCES_C CONFIGURE_DEPENDS
    src/**/*.c
    src/*.c
)

file(GLOB_RECURSE SOURCES_CXX CONFIGURE_DEPENDS
    src/**/*.cpp
    src/*.cpp
)

# The launcher TU stays out of the SDK: it is the only definition of main().
list(REMOVE_ITEM SOURCES_CXX
    ${CMAKE_SOURCE_DIR}/src/CurseStone.cpp
)

find_package(Python3 COMPONENTS Interpreter REQUIRED)

# ---- F11 generated Lua bindings (descriptor -> build dir) ----
# The descriptor X-macros are the single export surface; this build step
# turns them into the Lua trampolines, the LuaLS stub and the API docs.
# Everything generated lands in the build directory (never committed);
# the trampolines reference the real C++ members, so a member that
# disappears breaks the build (SDK parity at compile time).
set(CS_DESCRIPTOR_FILE ${CMAKE_SOURCE_DIR}/src/plugin/api/Descriptor.h)
set(CS_GEN_DIR ${CMAKE_BINARY_DIR}/generated)
add_custom_command(
    OUTPUT ${CS_GEN_DIR}/CsGeneratedBindings.cpp
           ${CS_GEN_DIR}/cursestone-luals.lua
           ${CS_GEN_DIR}/api-surface.md
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/gen_lua_bindings.py
            ${CS_DESCRIPTOR_FILE} ${CS_GEN_DIR}
    DEPENDS ${CS_DESCRIPTOR_FILE} ${CMAKE_SOURCE_DIR}/tools/gen_lua_bindings.py
    COMMENT "F11: generating Lua bindings + LuaLS stubs from the API descriptor"
    VERBATIM
)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CS_DESCRIPTOR_FILE})

if(CURSESTONE_MONOLITHIC)
    # F15: OBJECT, not STATIC. Every object file of an OBJECT library
    # reaches the consumer's link line unconditionally; a static archive
    # would let the linker DROP every unreferenced CS_API member (and
    # with it the vtables/typeinfo plugins need), and whole-archive flag
    # juggling is per-linker. Objects cannot be dropped — the exported
    # surface is exactly what the core defines.
    add_library(cursestone-sdk OBJECT ${SOURCES_C} ${SOURCES_CXX}
        ${CS_GEN_DIR}/CsGeneratedBindings.cpp)
else()
    add_library(cursestone-sdk SHARED ${SOURCES_C} ${SOURCES_CXX}
        ${CS_GEN_DIR}/CsGeneratedBindings.cpp)
endif()

if(CURSESTONE_MONOLITHIC)
    # F15: with no libcursestone-sdk on disk, every in-tree plugin target
    # (test plugins, examples) must consume HEADERS ONLY. Linking the
    # OBJECT library into a plugin would embed a second copy of the whole
    # core into each .so — exactly what monolithic mode removes. The
    # CS_API symbols a plugin references stay undefined at link time (no
    # -Wl,--no-undefined here) and resolve against the CurseStone
    # executable the moment the plugin is dlopen'd. The installed
    # cursestone::sdk package mirrors this shape
    # (cmake/CurseStoneConfig.cmake.in).
    add_library(cursestone-sdk-headers INTERFACE)
    target_include_directories(cursestone-sdk-headers INTERFACE
        $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/include>
        $<BUILD_INTERFACE:${CMAKE_BINARY_DIR}/include>
        $<BUILD_INTERFACE:${CMAKE_BINARY_DIR}/include/cursestone/core>
    )
    target_compile_features(cursestone-sdk-headers INTERFACE cxx_std_20)
    add_library(cursestone::sdk ALIAS cursestone-sdk-headers)
else()
    add_library(cursestone::sdk ALIAS cursestone-sdk)
endif()

# CURSESTONE_SDK_BUILD flips CS_API (include/cursestone/CsExport.h) into
# its exporting form while the core itself is compiled.
target_compile_definitions(cursestone-sdk PRIVATE CURSESTONE_SDK_BUILD=1)

target_include_directories(cursestone-sdk
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_SOURCE_DIR}/src
        ${CMAKE_SOURCE_DIR}/src/world/generator
)

# F10: the real-class mirror. Plugins must never include the source tree,
# but the no-limits API hands out REAL core objects (World*, Player*,
# entity::Entity subclasses...), so every core header a plugin can
# legally include is exposed under the SDK prefix at
#   <cursestone/core/<same relative layout as src/>>
# A plugin writes:
#   #include <cursestone/core/entity/Entity.h>
#   #include <cursestone/core/world/World.h>
#   #include <cursestone/core/Player.h>
# The mirror keeps src/'s own include style, and the core/ subtree is
# isolated from the facade headers, so both include styles resolve:
#   - relative includes ("math/Vector3.h", "Entity.h", "Server.h") inside
#     the mirror subtree (the mirror ships its own copy of every header,
#     including the core Server.h that the cs::Server facade does not
#     shadow), and
#   - root-relative includes ("cursestone/CsExport.h") via the normal
#     include dir — they land on the real facade headers.
# In-tree the mirror is a configure-time copy into the build dir; the
# installed SDK ships the same layout via the install(DIRECTORY) rule in
# the package section below.
file(GLOB_RECURSE CS_SDK_SRC_HEADERS
    ${CMAKE_SOURCE_DIR}/src/*.h
    ${CMAKE_SOURCE_DIR}/src/*.hpp
)
list(SORT CS_SDK_SRC_HEADERS)
file(COPY ${CMAKE_SOURCE_DIR}/src/
    DESTINATION ${CMAKE_BINARY_DIR}/include/cursestone/core
    FILES_MATCHING
    PATTERN "*.h"
    PATTERN "*.hpp"
)
# A src header edit re-runs the configure step so the build-tree mirror
# (and the ABI hash below) can never go stale mid-session.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CS_SDK_SRC_HEADERS})

# In-tree consumers get the mirror through the build dir; external plugin
# projects get the installed copy through the INSTALL_INTERFACE below.
target_include_directories(cursestone-sdk
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_BINARY_DIR}/include>
        $<BUILD_INTERFACE:${CMAKE_BINARY_DIR}/include/cursestone/core>
)
target_include_directories(cursestone-sdk
    INTERFACE $<INSTALL_INTERFACE:include/cursestone/core>
)

# Hidden by default: only CS_API-marked declarations leave the library.
# Keeps the exported surface exactly the documented plugin API.
set_target_properties(cursestone-sdk PROPERTIES
    C_VISIBILITY_PRESET hidden
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
    EXPORT_NAME sdk
)

if(NOT CURSESTONE_MONOLITHIC)
    # SONAME bookkeeping and the side-by-side RPATH only exist for the
    # shared-library layout; an OBJECT library has no file of its own.
    set_target_properties(cursestone-sdk PROPERTIES
        VERSION ${PROJECT_VERSION}
        SOVERSION 1
    )

    # F9c: the launcher and the SDK ship side by side (same directory), so
    # the shared library must be findable WITHOUT an install step. $ORIGIN
    # resolves against the loading binary's directory on Linux and Android;
    # on Windows the loader already searches the executable's directory for
    # cursestone-sdk.dll.
    if(UNIX)
        set_target_properties(cursestone-sdk PROPERTIES
            BUILD_RPATH "$ORIGIN"
            INSTALL_RPATH "$ORIGIN"
            BUILD_WITH_INSTALL_RPATH ON
        )
    endif()
endif()

add_executable(CurseStone src/CurseStone.cpp)

target_include_directories(CurseStone PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/src
)

# F9c: find libcursestone-sdk next to the executable (build tree AND
# install tree) — the packaging ships them together. Monolithic mode
# needs no RPATH: the executable has no external SDK library to find.
if(UNIX AND NOT CURSESTONE_MONOLITHIC)
    set_target_properties(CurseStone PROPERTIES
        BUILD_RPATH "$ORIGIN"
        INSTALL_RPATH "$ORIGIN"
        BUILD_WITH_INSTALL_RPATH ON
    )
endif()

# F15: in monolithic mode the whole core (cursestone-sdk OBJECT) is
# linked into this executable through target_link_libraries below; the
# CS_API-marked surface must survive in the executable's dynamic symbol
# table so dlopen'd plugins resolve it there. ENABLE_EXPORTS (kept ON
# below) plus an explicit --export-dynamic keep every global symbol —
# CS_API functions, the public classes' vtables and their typeinfo —
# visible to plugins. The core stays -fvisibility=hidden (preset on the
# OBJECT library): only what is marked CS_API escapes.
if(CURSESTONE_MONOLITHIC AND UNIX)
    target_link_options(CurseStone PRIVATE -Wl,--export-dynamic)
endif()

# ---- AVX2 noise kernels ----
# Only the kernel TU gets the ISA flag (never a global -march): the rest
# of the build stays on the generic baseline so the scalar fallback and
# the vanilla generator output are unchanged. -mno-fma on GCC/Clang keeps
# the kernels' explicit mul/add sequence free of fused ops, matching the
# scalar path bit for bit.
if(CMAKE_SYSTEM_PROCESSOR MATCHES "(x86)|(X86)|(amd64)|(AMD64)|(i.86)")
    if(MSVC)
        set_source_files_properties(src/world/performance/NoiseOptimizerAVX2.cpp
            PROPERTIES COMPILE_OPTIONS "/arch:AVX2")
    else()
        set_source_files_properties(src/world/performance/NoiseOptimizerAVX2.cpp
            PROPERTIES COMPILE_OPTIONS "-mavx2;-mno-fma")
    endif()
endif()

# ---- Lua 5.4 ----
# Lua is bundled in third_party/lua and compiled as a static library.
# It is linked PRIVATE into the SDK: the Lua runtime is an implementation
# detail of the plugin loader, plugins never link lua directly.
file(GLOB LUA_SOURCES
    ${CMAKE_SOURCE_DIR}/third_party/lua/*.c
)

list(FILTER LUA_SOURCES EXCLUDE REGEX ".*/(lua|luac)\\.c$")

add_library(lua STATIC ${LUA_SOURCES})

# Compiled into the shared SDK: position-independent code is required,
# otherwise the final link of libcursestone-sdk rejects the archive.
set_target_properties(lua PROPERTIES
    C_STANDARD 99
    C_EXTENSIONS ON
    POSITION_INDEPENDENT_CODE ON
)

target_include_directories(lua PUBLIC
    ${CMAKE_SOURCE_DIR}/third_party/lua
)

if(NOT WIN32)
    target_compile_definitions(lua PRIVATE LUA_USE_POSIX)
endif()

target_compile_options(lua PRIVATE
    $<$<C_COMPILER_ID:GNU,Clang,AppleClang>:-w>
    $<$<C_COMPILER_ID:MSVC>:/w>
)

# ---- Threading ----
# POSIX builds need pthreads via Threads::Threads. The Windows/MSVC build
# uses the Win32 backend of src/utils/ThreadPort.c (kernel32, linked by
# default), so no extra thread library is required there.
find_package(Threads REQUIRED)

target_link_libraries(cursestone-sdk PRIVATE
    Threads::Threads
    lua
)

# The launcher links the SDK; Threads stays a direct dependency for the
# console reader plumbing the launcher TU instantiates.
target_link_libraries(CurseStone PRIVATE
    cursestone-sdk
    Threads::Threads
    ${CMAKE_DL_LIBS} # the launcher's dladdr() crash-frame fallback
)

# ---- Backtraces with symbols in crash dumps ----
# Kept exactly as before the SDK split: the launcher exports its own
# symbols so a crash inside main() still symbolizes (the core's frames
# resolve through libcursestone-sdk's debug info). The pre-existing
# ENABLE_EXPORTS stays ON.
set_target_properties(CurseStone PROPERTIES
    ENABLE_EXPORTS ON
)

if(MSVC)
    # Emit the PDB in Release too (default Release links without /DEBUG,
    # which would throw the /Zi compile info away at link time).
    target_link_options(CurseStone PRIVATE /DEBUG)
    target_link_options(cursestone-sdk PRIVATE /DEBUG)
endif()

if(APPLE)
    target_link_options(CurseStone PRIVATE -Wl,-export_dynamic)
endif()

# ---- zlib (packet compression) ----
find_package(ZLIB REQUIRED)

target_link_libraries(cursestone-sdk PRIVATE ZLIB::ZLIB)

# ---- POSIX dl ----
if(UNIX)
    target_link_libraries(cursestone-sdk PRIVATE dl)
endif()

# ---- Android NDK specifics ----
if(ANDROID)
    target_link_libraries(cursestone-sdk PRIVATE log android)
endif()

# ---- ABI hash (F8) ----
# MD5 over the sorted public headers:
# ANY header change (a new function, a re-ordered field) changes the hash,
# and plugins stamped by the CS_PLUGIN macro refuse to load against a
# server whose SDK differs. In-tree targets get the define here; external
# plugin projects read the same value from the installed
# CurseStoneConfig.cmake (CurseStone_ABI_HASH).
#
# F10: the plugin surface is every header a plugin can compile against —
# the public facade headers (include/cursestone/*.h) AND the real core
# headers the <cursestone/core/...> mirror installs (entity, world,
# player, block, item, event, scheduler, command...). Both trees are
# hashed, so a plugin built against one layout refuses to load against a
# server whose layout differs.
file(GLOB_RECURSE CS_ABI_HEADER_FILES
    ${CMAKE_SOURCE_DIR}/include/cursestone/*.h
    ${CMAKE_SOURCE_DIR}/src/*.h
    ${CMAKE_SOURCE_DIR}/src/*.hpp
)
list(SORT CS_ABI_HEADER_FILES)
set(CS_ABI_BLOB "")
foreach(_h IN LISTS CS_ABI_HEADER_FILES)
    if(EXISTS "${_h}")
        file(READ "${_h}" _blob)
        string(APPEND CS_ABI_BLOB "${_blob}")
    endif()
endforeach()
string(MD5 CURSESTONE_ABI_HASH "${CS_ABI_BLOB}")
message(STATUS "CurseStone ABI hash: ${CURSESTONE_ABI_HASH}")

target_compile_definitions(cursestone-sdk PRIVATE
    CURSESTONE_ABI_HASH="${CURSESTONE_ABI_HASH}")
# (the in-tree test plugins stamp themselves from ${CURSESTONE_ABI_HASH}
# inside test/plugin_api/CMakeLists.txt)

# ---- SDK package (find_package(CurseStone)) ----
# Installs libcursestone-sdk plus include/cursestone/ and a CMake package
# so external plugin projects do:
#   find_package(CurseStone 1.0 REQUIRED)
#   target_link_libraries(MyPlugin PRIVATE cursestone::sdk)
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

# F15: the SDK library artifact exists only in split mode. In monolithic
# mode there is no libcursestone-sdk to install — the executable IS the
# SDK — and the installed package defines cursestone::sdk as INTERFACE
# (cmake/CurseStoneConfig.cmake.in).
if(NOT CURSESTONE_MONOLITHIC)
    install(TARGETS cursestone-sdk
        EXPORT CurseStoneTargets
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    )
endif()

install(DIRECTORY include/cursestone
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

# F10 — the real-class mirror. Plugins must never reach into the source
# tree, but the no-limits API hands out REAL core objects (World*,
# Player*, entity::Entity subclasses...), so every core header a plugin
# can legally include is installed under the SDK prefix at
#   <prefix>/include/cursestone/core/<same relative layout as src/>
# A plugin writes:
#   #include <cursestone/core/entity/Entity.h>
#   #include <cursestone/core/world/World.h>
#   #include <cursestone/core/Player.h>
# The mirror keeps src/'s own include style, so the installed tree
# resolves itself two ways:
#   - relative includes ("math/Vector3.h", "Entity.h") via the extra
#     INTERFACE include dir <prefix>/include/cursestone/core below, and
#   - root-relative includes ("cursestone/CsExport.h") via the normal
#     <prefix>/include dir — they land on the real facade headers.
install(DIRECTORY src/
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/cursestone/core
    FILES_MATCHING
    PATTERN "*.h"
    PATTERN "*.hpp"
)

if(NOT CURSESTONE_MONOLITHIC)
    install(EXPORT CurseStoneTargets
        NAMESPACE cursestone::
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/CurseStone
    )
endif()

configure_package_config_file(
    ${CMAKE_SOURCE_DIR}/cmake/CurseStoneConfig.cmake.in
    ${CMAKE_BINARY_DIR}/cmake/CurseStoneConfig.cmake
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/CurseStone
)

# configure_package_config_file does not substitute arbitrary @VAR@:
# post-process the generated config so the installed package carries the
# hash external plugin projects must stamp their descriptors with, and
# the packaging mode this package was generated from (F15: monolithic
# installs ship an INTERFACE cursestone::sdk, split installs an imported
# library target).
file(READ "${CMAKE_BINARY_DIR}/cmake/CurseStoneConfig.cmake" _cfg_text)
string(REPLACE "@CURSESTONE_ABI_HASH@" "${CURSESTONE_ABI_HASH}" _cfg_text "${_cfg_text}")
string(REPLACE "@CURSESTONE_MONOLITHIC@" "${CURSESTONE_MONOLITHIC}" _cfg_text "${_cfg_text}")
file(WRITE "${CMAKE_BINARY_DIR}/cmake/CurseStoneConfig.cmake" "${_cfg_text}")

# Any public header edit must re-run the hash computation.
set_property(DIRECTORY PROPERTY CMAKE_CONFIGURE_DEPENDS ${CS_ABI_HEADER_FILES})

write_basic_package_version_file(
    ${CMAKE_BINARY_DIR}/cmake/CurseStoneConfigVersion.cmake
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)

install(FILES
    ${CMAKE_BINARY_DIR}/cmake/CurseStoneConfig.cmake
    ${CMAKE_BINARY_DIR}/cmake/CurseStoneConfigVersion.cmake
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/CurseStone
)

# ---- F16: the portable plugin SDK — one-command plugin builds ----
# Everything an external plugin needs, assembled into ONE copyable
# folder: the facade headers, the <cursestone/core/...> real-class
# mirror and two no-CMake builders (build.sh for GCC/Clang, build.ps1
# for MSVC behind build.bat). A plugin then compiles with a single
# command from anywhere:
#   sh build.sh MyPlugin.cpp -o MyPlugin.so    (Linux/Android/macOS)
#   build.bat MyPlugin.cpp                     (Windows → MyPlugin.dll)
# The builders recompute the ABI hash themselves (the same MD5 the
# block above stamps — tools/portable_sdk_check.sh keeps the two
# honest), so a folder copied out of this install produces plugins the
# loader accepts like any other. The install rules ship the builders
# inside EVERY SDK prefix (and therefore inside the
# CurseStone-SDK-<platform> artifacts), and the portable-sdk target
# assembles the same folder straight from a plain checkout — the plugin
# side never runs CMake.
install(PROGRAMS sdk/build.sh
    DESTINATION .
)
install(FILES sdk/build.bat sdk/build.ps1 sdk/README.md
    DESTINATION .
)
install(DIRECTORY sdk/examples
    DESTINATION .
)

# Split builds also carry the SDK library into the assembled folder's
# lib/ (the import/soname files the link step references); monolithic
# builds ship nothing there — the executable IS the provider.
if(CURSESTONE_MONOLITHIC)
    add_custom_target(portable-sdk
        COMMAND ${CMAKE_COMMAND}
            -DSRC_DIR=${CMAKE_SOURCE_DIR}
            -DOUT_DIR=portable-sdk
            -P ${CMAKE_SOURCE_DIR}/sdk/assemble_portable_sdk.cmake
        WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
        COMMENT "Assembling the portable plugin SDK (headers + one-command builders)"
        VERBATIM
    )
else()
    add_custom_target(portable-sdk
        COMMAND ${CMAKE_COMMAND}
            -DSRC_DIR=${CMAKE_SOURCE_DIR}
            -DOUT_DIR=portable-sdk
            -DLIB_FILE=$<TARGET_FILE:cursestone-sdk>
            -DLINK_FILE=$<TARGET_LINKER_FILE:cursestone-sdk>
            -P ${CMAKE_SOURCE_DIR}/sdk/assemble_portable_sdk.cmake
        DEPENDS cursestone-sdk
        WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
        COMMENT "Assembling the portable plugin SDK (headers + one-command builders)"
        VERBATIM
    )
endif()

# ---- Test bot harness (standalone protocol-84 client) ----
# A real-shaped 0.15.10 client used to exercise the running server:
# RakNet handshake, login, chunks, movement, chat and malformed traffic.
# Independent from the server sources on purpose — it must build even when
# game code is mid-refactor.
add_executable(cursestone-bot
    test/bot/main.cpp
    test/bot/Bot.cpp
)

target_include_directories(cursestone-bot PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/test/bot
)

target_link_libraries(cursestone-bot PRIVATE
    Threads::Threads
    ZLIB::ZLIB
)

if(WIN32)
    target_link_libraries(cursestone-bot PRIVATE ws2_32)
endif()

# ---- Plugin API test suite (test/plugin_api) ----
# Exercises the class-based SDK the way a real plugin does: the test
# plugins below are real shared libraries built against the same public
# headers, and plugin_api_tests drives them through PluginManager.
# Opt-in targets, registered with CTest under the plugin_api label — run
# them with:  ctest -R plugin_api
enable_testing()
add_subdirectory(test/plugin_api)

# ---- Example class-based plugin (F2 SDK; opt-in build) ----
# The HelloCpp example exercises the PMMP-style surface end to end and is
# compile-checked in CI. Produce it with:
#   cmake --build . --target cursestone-example-cpp
add_library(cursestone-example-cpp SHARED EXCLUDE_FROM_ALL
    plugins/HelloCpp/src/HelloCpp.cpp
)

# F10: the example compiles ONLY against the installed-style SDK surface
# (<cursestone/...> facades + the <cursestone/core/...> real-class mirror
# coming from cursestone::sdk's INTERFACE include dirs) — no src/ access,
# exactly like an external plugin project.

set_target_properties(cursestone-example-cpp PROPERTIES
    PREFIX ""
    CXX_VISIBILITY_PRESET hidden
)
target_compile_definitions(cursestone-example-cpp PRIVATE
    CURSESTONE_ABI_HASH="${CURSESTONE_ABI_HASH}"
)
target_link_libraries(cursestone-example-cpp PRIVATE cursestone::sdk)

# ---- F10 NPC example plugin (opt-in build) ----
# The NpcDemo example exercises the entity factory (a Human subclass with
# skin + nametag riding the HumanNpc wire face), the floating-text API and
# the per-viewer look-at loop — all through <cursestone/...> only.
add_library(cursestone-example-npc SHARED EXCLUDE_FROM_ALL
    plugins/NpcDemo/src/NpcDemo.cpp
)

set_target_properties(cursestone-example-npc PROPERTIES
    PREFIX ""
    OUTPUT_NAME "NpcDemo"
    CXX_VISIBILITY_PRESET hidden
)
target_compile_definitions(cursestone-example-npc PRIVATE
    CURSESTONE_ABI_HASH="${CURSESTONE_ABI_HASH}"
)
target_link_libraries(cursestone-example-npc PRIVATE cursestone::sdk)


# ---- F10+ API probe plugin (opt-in build) ----
# ApiProbe runs the live /apiprobe suite through every exposed family
# (NbtApi roundtrip, packet construction, World spawn, the equipment
# surface, math) and prints one PASS/FAIL line per check — the operator
# verifies the exposed surface on the running server.
add_library(cursestone-example-apiprobe SHARED EXCLUDE_FROM_ALL
    plugins/ApiProbe/src/ApiProbe.cpp
)
set_target_properties(cursestone-example-apiprobe PROPERTIES
    PREFIX ""
    OUTPUT_NAME "ApiProbe"
    CXX_VISIBILITY_PRESET hidden
)
target_compile_definitions(cursestone-example-apiprobe PRIVATE
    CURSESTONE_ABI_HASH="${CURSESTONE_ABI_HASH}"
)
target_link_libraries(cursestone-example-apiprobe PRIVATE cursestone::sdk)

# ---- Touch interaction demo (opt-in build) ----
# TouchMsg answers BOTH buttons on its NPC (right click, left click /
# phone tap) — the regression demo for the swallowed left-click path.
add_library(cursestone-example-touchmsg SHARED EXCLUDE_FROM_ALL
    plugins/TouchMsg/src/TouchMsg.cpp
)
set_target_properties(cursestone-example-touchmsg PROPERTIES
    PREFIX ""
    OUTPUT_NAME "TouchMsg"
    CXX_VISIBILITY_PRESET hidden
)
target_compile_definitions(cursestone-example-touchmsg PRIVATE
    CURSESTONE_ABI_HASH="${CURSESTONE_ABI_HASH}"
)
target_link_libraries(cursestone-example-touchmsg PRIVATE cursestone::sdk)

# ---- Live equipment demo (opt-in build) ----
# EquipDemo swaps an NPC's held stack and armor set at runtime through
# Human::setHeldItem / setArmorAt — the regression demo for the
# no-inventory NPC bug.
add_library(cursestone-example-equipdemo SHARED EXCLUDE_FROM_ALL
    plugins/EquipDemo/src/EquipDemo.cpp
)
set_target_properties(cursestone-example-equipdemo PROPERTIES
    PREFIX ""
    OUTPUT_NAME "EquipDemo"
    CXX_VISIBILITY_PRESET hidden
)
target_compile_definitions(cursestone-example-equipdemo PRIVATE
    CURSESTONE_ABI_HASH="${CURSESTONE_ABI_HASH}"
)
target_link_libraries(cursestone-example-equipdemo PRIVATE cursestone::sdk)

# ---- DevToolsCS source-loader prototype (opt-in build, POSIX only) ----
# Compiles single-file plugins from data_pl/DevToolsCS/src with the host
# toolchain and installs them into plugins/ — see
# docs/experimental/DevToolsCS.md for the design and its limits.
add_library(cursestone-example-devtoolscs SHARED EXCLUDE_FROM_ALL
    plugins/DevToolsCS/src/DevToolsCS.cpp
)
set_target_properties(cursestone-example-devtoolscs PROPERTIES
    PREFIX ""
    OUTPUT_NAME "DevToolsCS"
    CXX_VISIBILITY_PRESET hidden
)
target_compile_definitions(cursestone-example-devtoolscs PRIVATE
    CURSESTONE_ABI_HASH="${CURSESTONE_ABI_HASH}"
)
target_link_libraries(cursestone-example-devtoolscs PRIVATE cursestone::sdk)
