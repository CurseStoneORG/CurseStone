#!/usr/bin/env bash
#
# _____                     _____ _
#/  __ \                   /  ___| |
#| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
#| |   | | | '__/ __|/ _ \`--. \ __/ _ \| '_ \ / _ \
#| \__/\ |_| | |  \__ \  __/\__/ / || (_) | | | |  __/
# \____/\__,_|_|  |___/\___\____/ \__\___/|_| |_|\___/
#
# * CurseStone | Open Source Server Software
# *
# * Copyright (C) 2026 CurseStoneORG
# *
# * Developed by CurseStoneORG.
# * Built for an open and extensible Minecraft server ecosystem.
# *
# * Licensed under the GNU Lesser General Public License v3.0 or later.
# * You may study, modify, and redistribute this software under its license.
# *
# * License: https://www.gnu.org/licenses/lgpl-3.0.html
# * Repository: https://github.com/CurseStoneORG/CurseStone
#
# CurseStone server build for Linux. Both modes drive the same
# CMakeLists.txt the CI build drives; Ninja and CMake >= 3.20 are
# required.
#
#   scripts/build-linux.sh          # native build (x86_64, monolithic)
#   scripts/build-linux.sh arm64    # aarch64 cross build
#
# The native build links the C++ runtime statically so the binary also
# runs on hosts shipping an older libstdc++; glibc stays dynamic. The
# cross build needs gcc-aarch64-linux-gnu and compiles its own static
# zlib into build/ (the cross toolchain ships none).
set -euo pipefail
cd "$(dirname "$0")/.."

MODE="${1:-x64}"
BUILD=build/linux-release

if [ "$MODE" = "arm64" ]; then
    BUILD=build/linux-arm64-release
    ZLIB_DIR=build/zlib-arm64
    if [ ! -f "$ZLIB_DIR/lib/libz.a" ]; then
        ZSRC=build/zlib-src
        if [ ! -d "$ZSRC" ]; then
            mkdir -p build
            curl -fL https://github.com/madler/zlib/releases/download/v1.3.1/zlib-1.3.1.tar.gz \
                -o build/zlib-1.3.1.tar.gz
            tar xf build/zlib-1.3.1.tar.gz -C build
            mv build/zlib-1.3.1 "$ZSRC"
        fi
        (
            cd "$ZSRC"
            CC=aarch64-linux-gnu-gcc AR=aarch64-linux-gnu-ar \
                ./configure --prefix="$(pwd)/../zlib-arm64" --static
            make -j"$(nproc)" install
        )
    fi
    cmake -B "$BUILD" -G Ninja \
        -DCMAKE_BUILD_TYPE=Release \
        -DCURSESTONE_MONOLITHIC=ON \
        -DCMAKE_SYSTEM_NAME=Linux \
        -DCMAKE_SYSTEM_PROCESSOR=aarch64 \
        -DCMAKE_C_COMPILER=aarch64-linux-gnu-gcc \
        -DCMAKE_CXX_COMPILER=aarch64-linux-gnu-g++ \
        -DZLIB_ROOT="$PWD/$ZLIB_DIR" \
        -DZLIB_INCLUDE_DIR="$PWD/$ZLIB_DIR/include" \
        -DZLIB_LIBRARY="$PWD/$ZLIB_DIR/lib/libz.a"
else
    cmake -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DCURSESTONE_MONOLITHIC=ON \
        -DCMAKE_EXE_LINKER_FLAGS="-static-libstdc++ -static-libgcc"
fi

cmake --build "$BUILD" --parallel
echo "Built $BUILD/CurseStone"
