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
# CurseStone server build for Android (arm64-v8a, NDK). The NDK (r26 or
# newer) is picked from ANDROID_NDK_HOME or NDK_HOME, the target API
# from ANDROID_API (default 24). The static zlib the build links against
# is compiled with the NDK's clang into build/ (-fPIC: the archive ends
# up inside the SDK shared library, and lld rejects non-PIC relocations
# there on AArch64). Ninja and CMake >= 3.20 are required.
#
#   scripts/build-android.sh
set -euo pipefail
cd "$(dirname "$0")/.."

NDK="${ANDROID_NDK_HOME:-${NDK_HOME:-}}"
API="${ANDROID_API:-24}"
if [ -z "$NDK" ]; then
    echo "error: set ANDROID_NDK_HOME to an Android NDK (r26 or newer)" >&2
    exit 1
fi
TOOLCHAIN="$NDK/toolchains/llvm/prebuilt/linux-x86_64"
if [ ! -x "$TOOLCHAIN/bin/aarch64-linux-android${API}-clang" ]; then
    echo "error: no aarch64-linux-android${API}-clang under $TOOLCHAIN" >&2
    exit 1
fi
BUILD=build/android-arm64

ZLIB_DIR=build/zlib-android
if [ ! -f "$ZLIB_DIR/lib/libz.a" ]; then
    ZSRC=build/zlib-src-android
    if [ ! -d "$ZSRC" ]; then
        mkdir -p build
        curl -fL https://github.com/madler/zlib/releases/download/v1.3.1/zlib-1.3.1.tar.gz \
            -o build/zlib-1.3.1-android.tar.gz
        tar xf build/zlib-1.3.1-android.tar.gz -C build
        mv build/zlib-1.3.1 "$ZSRC"
    fi
    (
        cd "$ZSRC"
        AR="$TOOLCHAIN/bin/llvm-ar" \
            CC="$TOOLCHAIN/bin/aarch64-linux-android${API}-clang" \
            CFLAGS="-fPIC" \
            ./configure --prefix="$(pwd)/../zlib-android" --static
        make -j"$(nproc)" install
    )
fi

cmake -B "$BUILD" -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" \
    -DANDROID_ABI=arm64-v8a \
    -DANDROID_PLATFORM=android-$API \
    -DCMAKE_BUILD_TYPE=Release \
    -DCURSESTONE_MONOLITHIC=ON \
    -DZLIB_ROOT="$PWD/$ZLIB_DIR" \
    -DZLIB_INCLUDE_DIR="$PWD/$ZLIB_DIR/include" \
    -DZLIB_LIBRARY="$PWD/$ZLIB_DIR/lib/libz.a"

cmake --build "$BUILD" --parallel
echo "Built $BUILD/CurseStone"
