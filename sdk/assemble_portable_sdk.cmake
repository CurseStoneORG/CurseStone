# _____                     _____ _
#/  __ \                   /  ___| |
#| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
# \____/\__,_|_|  |___/\___\____/ \__\___/|_| |_|\___|
#
# * CurseStone | Open Source Server Software
# * Copyright (C) 2026 CurseStoneORG
# * Licensed under the GNU Lesser General Public License v3.0 or later.
# * Repository: https://github.com/CurseStoneORG/CurseStone
#
# SPDX-License-Identifier: LGPL-3.0-or-later
#
# assemble_portable_sdk.cmake — assembles the portable plugin SDK
# folder (F16) in CMake SCRIPT mode: no configure, no compiler probing,
# usable from the portable-sdk target, from CI and straight from any
# shell:
#
#   cmake -DSRC_DIR=<repo root> -DOUT_DIR=<target dir> \
#         [-DLIB_FILE=<built sdk lib>] [-DLINK_FILE=<its linker file>] \
#         [-DZIP_OUT=<file.zip>] -P sdk/assemble_portable_sdk.cmake
#
# The folder layout equals the installed SDK prefix plus the builders:
#
#   <OUT_DIR>/build.sh  build.bat  build.ps1  README.md
#   <OUT_DIR>/examples/Hello.cpp
#   <OUT_DIR>/include/cursestone/*.h            (facades)
#   <OUT_DIR>/include/cursestone/core/...       (the <cursestone/core/...>
#                                                real-class mirror: every
#                                                src/ header, src layout)
#   <OUT_DIR>/lib/...                           (split builds only)
#
# The builders hash this exact file set, so whatever lands here hashes
# like the CMake build that produced it (E1010 parity).

if(NOT DEFINED SRC_DIR OR NOT DEFINED OUT_DIR)
    message(FATAL_ERROR
        "assemble_portable_sdk: pass -DSRC_DIR=<repo root> and -DOUT_DIR=<target dir>")
endif()
if(NOT EXISTS "${SRC_DIR}/include/cursestone/Plugin.h")
    message(FATAL_ERROR
        "assemble_portable_sdk: ${SRC_DIR} does not look like the CurseStone repo (no include/cursestone/Plugin.h)")
endif()

set(SDK_SRC_DIR "${SRC_DIR}/sdk")

# The facade headers, verbatim.
file(COPY "${SRC_DIR}/include/cursestone"
    DESTINATION "${OUT_DIR}/include")

# The real-class mirror (F10): every src/ header at
# <OUT_DIR>/include/cursestone/core/<same relative layout as src/> —
# exactly what install(DIRECTORY src/ ... cursestone/core) ships.
file(COPY "${SRC_DIR}/src/"
    DESTINATION "${OUT_DIR}/include/cursestone/core"
    FILES_MATCHING
    PATTERN "*.h"
    PATTERN "*.hpp")

# The one-command builders + the quick-start README + the example.
file(COPY "${SDK_SRC_DIR}/build.sh"
    "${SDK_SRC_DIR}/build.bat"
    "${SDK_SRC_DIR}/build.ps1"
    "${SDK_SRC_DIR}/README.md"
    DESTINATION "${OUT_DIR}")
file(COPY "${SDK_SRC_DIR}/examples"
    DESTINATION "${OUT_DIR}")

# Split-mode builds carry the SDK library the import/link step needs
# (Windows: cursestone-sdk.lib; Linux: the .so + its soname link).
# Monolithic builds ship nothing — the executable IS the provider.
if(DEFINED LIB_FILE OR DEFINED LINK_FILE)
    file(MAKE_DIRECTORY "${OUT_DIR}/lib")
endif()
if(DEFINED LIB_FILE)
    file(COPY "${LIB_FILE}" DESTINATION "${OUT_DIR}/lib")
endif()
if(DEFINED LINK_FILE AND NOT DEFINED LIB_FILE)
    file(COPY "${LINK_FILE}" DESTINATION "${OUT_DIR}/lib")
endif()
if(DEFINED LINK_FILE AND DEFINED LIB_FILE
        AND NOT LINK_FILE STREQUAL LIB_FILE)
    file(COPY "${LINK_FILE}" DESTINATION "${OUT_DIR}/lib")
endif()

if(DEFINED ZIP_OUT)
    # Call with OUT_DIR (and ZIP_OUT) RELATIVE to the working directory
    # to get a tidy zip whose root is the folder itself.
    file(ARCHIVE_CREATE OUTPUT "${ZIP_OUT}" FORMAT zip PATHS "${OUT_DIR}")
    message(STATUS "portable SDK zip: ${ZIP_OUT}")
endif()

message(STATUS "portable SDK assembled at ${OUT_DIR}")
