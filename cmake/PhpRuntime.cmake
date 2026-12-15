#[[
/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
| \__/\ |_| | |  \__ \  __/\__/ / || (_) | | | |  __/
 \____/\__,_|_|  |___/\___\____/ \__\___/|_| |_|\___/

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
# cmake/PhpRuntime.cmake — the bundled PHP 8.3 runtime (plugin backend).
#
# PHP is vendored in third_party/php under the PHP License v3.01 (the
# same bundling model as third_party/lua) and compiled by this project
# into the binary — no external PHP installation, no separate process:
#
#   Linux / macOS / Android: the vendored autotools configure produces a
#     STATIC libphp.a (embed SAPI) linked PRIVATE into the core, exactly
#     like the Lua static library.
#   Windows: the vendored configure.js + nmake build produces php8.dll
#     plus the php8embed.lib import library; the launcher links the
#     import library and php8.dll ships next to the executable (the same
#     layout the SDK shared library already uses on this platform).
#
# Feature set (--disable-all baseline): the Zend engine, the embed SAPI,
# phar (the .phar plugin format) and zlib (compressed phars + gz data).
# Everything else a plugin needs goes through the plugin API.

include(ExternalProject)

set(CS_PHP_SOURCE_DIR ${CMAKE_SOURCE_DIR}/third_party/php)
set(CS_PHP_FLAGS "-fPIC -g0 -O2")

if(ANDROID)
    # php_string.h maps php_mblen() to mblen() unless _REENTRANT, and
    # bionic gates mblen behind API 26 while the server targets 24: the
    # thread-state path (mbrlen, present since API 21) keeps the runtime
    # linkable at the server's API level.
    set(CS_PHP_FLAGS "${CS_PHP_FLAGS} -D_REENTRANT")
endif()

# zlib paths travel to the PHP configure the same way find_package(ZLIB)
# resolved them for the core (the CI cross builds pass ZLIB_ROOT).
set(CS_PHP_ZLIB_CFLAGS "")
set(CS_PHP_ZLIB_LDFLAGS "")
if(ZLIB_INCLUDE_DIRS)
    set(CS_PHP_ZLIB_CFLAGS "-I${ZLIB_INCLUDE_DIRS}")
endif()
list(GET ZLIB_LIBRARIES 0 CS_PHP_ZLIB_LIB)
if(CS_PHP_ZLIB_LIB)
    get_filename_component(CS_PHP_ZLIB_LIBDIR "${CS_PHP_ZLIB_LIB}" DIRECTORY)
    set(CS_PHP_ZLIB_LDFLAGS "-L${CS_PHP_ZLIB_LIBDIR}")
endif()

if(WIN32)
    # ---- Windows (MSVC): vendored configure.js + nmake ----
    # Runs inside an MSVC developer environment (cl.exe, nmake, INCLUDE
    # and LIB on PATH): the CI job sets one up with msvc-dev-cmd, a
    # local build opens one with vcvarsall. zlib is optional here: when
    # CHECK_LIB cannot find zlib.lib the configure keeps going with a
    # warning and phar keeps loading uncompressed archives.
    # The Windows build is in-tree by nature (nmake Makefile with
    # relative source paths); the artifacts land in the x64/Release
    # build directory next to the sources (git-ignored). The default
    # nmake target covers the embed SAPI target, php8embed.lib: a
    # lib.exe archive of php_embed.c plus the php8 import library, so
    # the SDK DLL links the engine and imports php8.dll at runtime —
    # the engine DLL travels beside it (copied post-build, installed
    # into the SDK bin dir).
    # The Makefile names its tools bare (cl.exe, link.exe, lib.exe) and
    # cmd resolves them through PATH, where the PHP SDK tree this build
    # also needs for bison carries a GNU link.exe. Two generated batch
    # files put the MSVC tools directory first before the configure and
    # the nmake run, with the whole step living inside the batch: an
    # inline set PATH would carry a semicolon, and variable expansions
    # split on semicolons even inside quoted arguments, so the
    # ExternalProject command list would shred it into fragments.
    set(CS_PHP_MSVC_BIN "")
    if(EXISTS "${CMAKE_CXX_COMPILER}")
        get_filename_component(CS_PHP_MSVC_BIN "${CMAKE_CXX_COMPILER}" DIRECTORY)
    elseif(EXISTS "${CMAKE_C_COMPILER}")
        get_filename_component(CS_PHP_MSVC_BIN "${CMAKE_C_COMPILER}" DIRECTORY)
    endif()
    if(CS_PHP_MSVC_BIN)
        file(WRITE "${CMAKE_BINARY_DIR}/php-embed-configure.bat"
            "@echo off\r\n"
            "set \"PATH=${CS_PHP_MSVC_BIN};%PATH%\"\r\n"
            "cd /d \"${CS_PHP_SOURCE_DIR}\"\r\n"
            "call buildconf.bat --force || exit /b 1\r\n"
            "call configure.bat --disable-all --enable-embed --enable-phar --with-zlib --disable-cli --disable-cgi --disable-phpdbg --disable-zts || exit /b 1\r\n"
        )
        file(WRITE "${CMAKE_BINARY_DIR}/php-embed-build.bat"
            "@echo off\r\n"
            "set \"PATH=${CS_PHP_MSVC_BIN};%PATH%\"\r\n"
            "cd /d \"${CS_PHP_SOURCE_DIR}\"\r\n"
            "nmake\r\n"
        )
        file(TO_NATIVE_PATH "${CMAKE_BINARY_DIR}/php-embed-configure.bat" CS_PHP_CONFIGURE_BAT)
        file(TO_NATIVE_PATH "${CMAKE_BINARY_DIR}/php-embed-build.bat" CS_PHP_BUILD_BAT)
        set(CS_PHP_CONFIGURE_CMD cmd /c "${CS_PHP_CONFIGURE_BAT}")
        set(CS_PHP_BUILD_CMD cmd /c "${CS_PHP_BUILD_BAT}")
    else()
        set(CS_PHP_CONFIGURE_CMD cmd /c "cd /d <SOURCE_DIR> && buildconf.bat --force && configure.bat --disable-all --enable-embed --enable-phar --with-zlib --disable-cli --disable-cgi --disable-phpdbg --disable-zts")
        set(CS_PHP_BUILD_CMD cmd /c "cd /d <SOURCE_DIR> && nmake")
    endif()
    ExternalProject_Add(php_embed
        SOURCE_DIR ${CS_PHP_SOURCE_DIR}
        PREFIX ${CMAKE_BINARY_DIR}/php-embed
        CONFIGURE_COMMAND ${CS_PHP_CONFIGURE_CMD}
        BUILD_COMMAND ${CS_PHP_BUILD_CMD}
        INSTALL_COMMAND ""
        BUILD_BYPRODUCTS <SOURCE_DIR>/x64/Release/php8embed.lib
        # The configure/build output streams into the build log directly:
        # the batch chain (buildconf.bat -> configure.bat -> configure.js)
        # and every nmake stage stay visible when one of them misbehaves.
        LOG_CONFIGURE FALSE
        LOG_BUILD FALSE
        LOG_OUTPUT_ON_FAILURE TRUE
    )
    add_library(php-embed STATIC IMPORTED GLOBAL)
    add_dependencies(php-embed php_embed)
    # The engine DLL beside the import archive: the SDK post-build copy
    # and the SDK install both ship it (see CMakeLists.txt).
    set(CS_PHP_RUNTIME_DLL ${CS_PHP_SOURCE_DIR}/x64/Release/php8.dll)
    set_target_properties(php-embed PROPERTIES
        IMPORTED_LOCATION ${CS_PHP_SOURCE_DIR}/x64/Release/php8embed.lib
        IMPORTED_IMPLIB   ${CS_PHP_SOURCE_DIR}/x64/Release/php8embed.lib
        INTERFACE_INCLUDE_DIRECTORIES "${CS_PHP_SOURCE_DIR};${CS_PHP_SOURCE_DIR}/main;${CS_PHP_SOURCE_DIR}/Zend;${CS_PHP_SOURCE_DIR}/TSRM"
        # The PHP headers branch on these two: zend_portability.h pulls
        # zend_config.w32.h (the Windows config header) and php.h picks
        # the dllimport PHPAPI. Without them the SDK compile falls into
        # the unix branch and looks for a zend_config.h that no Windows
        # build produces. No export define is passed: the SDK consumes
        # the engine through the php8 import library. NOMINMAX keeps the
        # windows.h include in that chain from defining the min/max
        # macros that would rewrite the core's own min()/max() methods.
        INTERFACE_COMPILE_DEFINITIONS "ZEND_WIN32=1;PHP_WIN32=1;NOMINMAX"
    )
else()
    # ---- POSIX: vendored autotools configure -> static libphp.a ----
    # Out-of-tree (php-src VPATH build): the vendored sources stay
    # pristine, every artifact lands in <BINARY_DIR>. -fPIC keeps the
    # archive linkable into the shared SDK layout too
    # (CURSESTONE_MONOLITHIC=OFF); -g0 keeps the CurseStone binary free
    # of third-party debug info (the core keeps its own -g).
    #
    # Cross builds (the CI arm64 job, the NDK) carry the toolchain into
    # configure: --host plus the binutils the autotools checks call.
    # The compiler the autotools build runs; the Android branch below
    # swaps it for the NDK's targeted driver.
    set(CS_PHP_CC "${CMAKE_C_COMPILER}")
    set(CS_PHP_CXX "${CMAKE_CXX_COMPILER}")
    if(CMAKE_CROSSCOMPILING)
        if(ANDROID)
            if(ANDROID_ABI STREQUAL "arm64-v8a")
                set(CS_PHP_HOST_TRIPLE "aarch64-linux-android")
            elseif(ANDROID_ABI STREQUAL "armeabi-v7a")
                set(CS_PHP_HOST_TRIPLE "armv7a-linux-androideabi")
            elseif(ANDROID_ABI STREQUAL "x86_64")
                set(CS_PHP_HOST_TRIPLE "x86_64-linux-android")
            elseif(ANDROID_ABI STREQUAL "x86")
                set(CS_PHP_HOST_TRIPLE "i686-linux-android")
            else()
                set(CS_PHP_HOST_TRIPLE "${ANDROID_ABI}-linux-android")
            endif()
        elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "(aarch64|arm64)")
            set(CS_PHP_HOST_TRIPLE "aarch64-linux-gnu")
        elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "(x86_64|amd64)")
            set(CS_PHP_HOST_TRIPLE "x86_64-linux-gnu")
        elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "arm")
            set(CS_PHP_HOST_TRIPLE "arm-linux-gnueabihf")
        elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "riscv64")
            set(CS_PHP_HOST_TRIPLE "riscv64-linux-gnu")
        else()
            set(CS_PHP_HOST_TRIPLE "")
        endif()
        # The NDK's CMake toolchain drives the generic clang with --target
        # inside the flag set, while the autotools make takes the compiler
        # from CC verbatim: the generic driver defaults to the host triple
        # and mis-assembles the fiber assembly files, so the PHP build runs
        # the targeted driver whose default triple is the Android ABI.
        if(ANDROID AND CS_PHP_HOST_TRIPLE AND ANDROID_PLATFORM)
            # ANDROID_PLATFORM reads android-<api> (or a bare <api>); the
            # driver names carry the bare API level.
            string(REGEX REPLACE "^android-" "" CS_PHP_ANDROID_API "${ANDROID_PLATFORM}")
            get_filename_component(CS_PHP_CC_BIN_DIR "${CMAKE_C_COMPILER}" DIRECTORY)
            if(EXISTS "${CS_PHP_CC_BIN_DIR}/${CS_PHP_HOST_TRIPLE}${CS_PHP_ANDROID_API}-clang")
                set(CS_PHP_CC
                    "${CS_PHP_CC_BIN_DIR}/${CS_PHP_HOST_TRIPLE}${CS_PHP_ANDROID_API}-clang")
                set(CS_PHP_CXX
                    "${CS_PHP_CC_BIN_DIR}/${CS_PHP_HOST_TRIPLE}${CS_PHP_ANDROID_API}-clang++")
            endif()
        endif()
        set(CS_PHP_HOST_ARGS
            "CC=${CS_PHP_CC}"
            "CXX=${CS_PHP_CXX}"
            "AR=${CMAKE_AR}"
            "RANLIB=${CMAKE_RANLIB}"
            "LD=${CMAKE_LINKER}"
            "STRIP=${CMAKE_STRIP}"
        )
        if(CS_PHP_HOST_TRIPLE)
            list(INSERT CS_PHP_HOST_ARGS 0 "--host=${CS_PHP_HOST_TRIPLE}")
        endif()
    else()
        set(CS_PHP_HOST_ARGS "CC=${CMAKE_C_COMPILER}" "CXX=${CMAKE_CXX_COMPILER}")
    endif()

    ExternalProject_Add(php_embed
        SOURCE_DIR ${CS_PHP_SOURCE_DIR}
        BINARY_DIR ${CMAKE_BINARY_DIR}/php-build
        PREFIX ${CMAKE_BINARY_DIR}/php-embed
        CONFIGURE_COMMAND <SOURCE_DIR>/configure
            --enable-embed=static
            --disable-all
            --enable-phar
            --with-zlib
            --without-pear
            --disable-cgi
            --disable-phpdbg
            --disable-cli
            ${CS_PHP_HOST_ARGS}
            "CFLAGS=${CS_PHP_FLAGS} ${CS_PHP_ZLIB_CFLAGS}"
            "LDFLAGS=${CS_PHP_ZLIB_LDFLAGS}"
            # The zlib extension resolves through PKG_CHECK_MODULES, where
            # a missing pkg-config binary is a hard configure error (the
            # focal CI container ships none): feeding the paths
            # find_package(ZLIB) resolved keeps the check off pkg-config.
            "ZLIB_CFLAGS=${CS_PHP_ZLIB_CFLAGS}"
            "ZLIB_LIBS=${CS_PHP_ZLIB_LIB}"
        BUILD_COMMAND make -j4
        INSTALL_COMMAND ""
        BUILD_BYPRODUCTS <BINARY_DIR>/libs/libphp.a
        LOG_CONFIGURE TRUE
        LOG_BUILD TRUE
        # A failed step prints its captured output into the build log, so
        # a CI configure/build failure shows its cause instead of a bare
        # stamp name.
        LOG_OUTPUT_ON_FAILURE TRUE
    )
    add_library(php-embed STATIC IMPORTED GLOBAL)
    add_dependencies(php-embed php_embed)
    # CMake validates imported-target include directories during the
    # generate step, while the generated headers (main/php_config.h,
    # Zend/zend_config.h) only appear once the PHP configure step runs at
    # build time: create the build-tree paths up front so generation
    # passes before the external project has produced anything.
    file(MAKE_DIRECTORY
        "${CMAKE_BINARY_DIR}/php-build"
        "${CMAKE_BINARY_DIR}/php-build/main"
        "${CMAKE_BINARY_DIR}/php-build/Zend"
    )
    set_target_properties(php-embed PROPERTIES
        IMPORTED_LOCATION ${CMAKE_BINARY_DIR}/php-build/libs/libphp.a
        INTERFACE_INCLUDE_DIRECTORIES "${CS_PHP_SOURCE_DIR};${CS_PHP_SOURCE_DIR}/main;${CS_PHP_SOURCE_DIR}/Zend;${CS_PHP_SOURCE_DIR}/TSRM;${CMAKE_BINARY_DIR}/php-build;${CMAKE_BINARY_DIR}/php-build/main;${CMAKE_BINARY_DIR}/php-build/Zend"
    )
endif()
