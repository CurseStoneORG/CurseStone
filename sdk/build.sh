#!/bin/sh
#
# _____                     _____ _
#/  __ \                   /  ___| |
#| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
# \____/\__,_|_|  |___/\___\____/ \__\___/|_| |_|\___|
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
# SPDX-License-Identifier: LGPL-3.0-or-later
#
# build.sh — the CurseStone portable plugin builder (F16).
#
# One command, no CMake: compile a native CurseStone plugin (.so) from
# nothing but this folder — the headers it sits next to are the whole
# dependency. POSIX sh throughout (dash/busybox/ash/bash), so it runs
# on Linux, macOS and Android/Termux with GCC or Clang; override the
# compiler with CXX=.
#
# Usage:
#   sh build.sh Source.cpp [More.cpp ...] [-o OutputName]
#   sh build.sh --hash          print the ABI hash this folder computes
#
# The builder applies everything the CS_PLUGIN contract needs: C++20,
# both SDK include dirs (facades + the <cursestone/core/...> mirror),
# the CURSESTONE_ABI_HASH stamp (the same MD5 the CMake build computes —
# see tools/portable_sdk_check.sh), hidden visibility and PIC-shared
# linking. The plugin is NEVER linked against the server: a monolithic
# CurseStone executable satisfies every CS_API reference at dlopen time
# (F15), and split distributions load libcursestone-sdk.so.1 globally
# before any plugin loads.
set -e

SDK_ROOT=$(CDPATH= cd -P "$(dirname "$0")" && pwd)

die() {
    printf '[portable-sdk] error: %s\n' "$1" >&2
    exit 1
}

[ -f "$SDK_ROOT/include/cursestone/Plugin.h" ] ||
    die "this is not an SDK folder: include/cursestone/Plugin.h not found next to build.sh"
if [ ! -d "$SDK_ROOT/include/cursestone/core" ]; then
    printf '[portable-sdk] warning: no include/cursestone/core mirror here — plugins using <cursestone/core/...> need an assembled/installed SDK folder (portable-sdk target or cmake --install)\n' >&2
fi

# ---- the ABI hash, computed exactly like the CMake build stamps it ----
# CMakeLists.txt "ABI hash (F8)": MD5 over every public header — the
# include/cursestone/ facades AND the include/cursestone/core/ mirror —
# sorted by relative path, concatenated, MD5'd. Same order, same bytes,
# same hash: a folder copied from an install hashes identically to the
# server's own value, and a folder with edited headers hashes
# differently, which is precisely the E1010 contract.
compute_abi_hash() {
    list=$(mktemp) || die "mktemp failed"
    blob=$(mktemp) || die "mktemp failed"
    (
        CDPATH= cd "$SDK_ROOT" || exit 1
        find include/cursestone -maxdepth 1 -type f -name '*.h' -print
        if [ -d include/cursestone/core ]; then
            find include/cursestone/core -type f \( -name '*.h' -o -name '*.hpp' \) -print
        fi
    ) | LC_ALL=C sort > "$list"
    : > "$blob"
    while IFS= read -r f; do
        cat "$SDK_ROOT/$f" >> "$blob"
    done < "$list"
    rm -f "$list"
    hash=""
    if command -v md5sum >/dev/null 2>&1; then
        hash=$(md5sum "$blob" | awk '{print $1}')
    elif command -v md5 >/dev/null 2>&1; then
        hash=$(md5 -q "$blob")
    elif command -v openssl >/dev/null 2>&1; then
        hash=$(openssl dgst -md5 -r "$blob" | awk '{print $1}')
    elif command -v python3 >/dev/null 2>&1; then
        hash=$(python3 -c 'import sys,hashlib;print(hashlib.md5(open(sys.argv[1],"rb").read()).hexdigest())' "$blob")
    fi
    rm -f "$blob"
    printf '%s' "$hash"
}

ABI_HASH=$(compute_abi_hash)

if [ "${1:-}" = "--hash" ]; then
    [ -n "$ABI_HASH" ] || die "no md5 tool found (install md5sum, openssl or python3)"
    printf '%s\n' "$ABI_HASH"
    exit 0
fi

# ---- argument parsing ----
# The scan below CONSUMES "$@" (options first), so the sources are
# parked in a newline-separated temp list and rebuilt into "$@" in
# order afterwards; everything that must PRECEDE them is prepended,
# everything that must FOLLOW them is appended — every word stays
# quoted, paths with spaces survive.
out=""
first_src=""
count=0
srclist=$(mktemp) || die "mktemp failed"
while [ $# -gt 0 ]; do
    case "$1" in
        -o|--output)
            [ $# -ge 2 ] || die "-o needs a value"
            out=$2
            shift 2
            ;;
        -h|--help)
            rm -f "$srclist"
            printf 'usage: sh build.sh Source.cpp [More.cpp ...] [-o OutputName]\n       sh build.sh --hash\n'
            exit 0
            ;;
        *)
            case "$1" in
                *.cpp|*.cc|*.cxx) ;;
                *) rm -f "$srclist"; die "not a C++ source: $1 (pass .cpp/.cc/.cxx files; name the output with -o)" ;;
            esac
            [ -f "$1" ] || { rm -f "$srclist"; die "missing source: $1"; }
            [ -n "$first_src" ] || first_src=$1
            printf '%s\n' "$1" >> "$srclist"
            count=$((count + 1))
            shift
            ;;
    esac
done
[ "$count" -gt 0 ] || { rm -f "$srclist"; die "no sources given (usage: sh build.sh Source.cpp [-o Name]; try --hash or --help)"; }
set --
while IFS= read -r f; do
    set -- "$@" "$f"
done < "$srclist"
rm -f "$srclist"

# ---- compiler ----
CXX_BIN=${CXX:-}
if [ -z "$CXX_BIN" ]; then
    for c in g++ clang++ c++; do
        if command -v "$c" >/dev/null 2>&1; then
            CXX_BIN=$c
            break
        fi
    done
fi
[ -n "$CXX_BIN" ] || die "no C++ compiler found (set CXX=/path/to/c++, e.g. the Android NDK clang++)"

# ---- output name: the first source's stem, always .so ----
if [ -z "$out" ]; then
    out=$(basename -- "$first_src")
    out=${out%.*}
fi
case "$out" in
    *.so) ;;
    *) out=$out.so ;;
esac
outdir=$(dirname -- "$out")
[ -d "$outdir" ] || mkdir -p -- "$outdir"

# ---- append what comes after the sources: -o + the split-layout link ----
# (rare): reference the SDK library, never copy it. In monolithic builds
# (the default) no libcursestone-sdk exists and the executable IS the
# provider; never pass -Wl,--no-undefined.
set -- "$@" -o "$out"
if ls "$SDK_ROOT"/lib/libcursestone-sdk.so* >/dev/null 2>&1; then
    set -- "$@" -L"$SDK_ROOT/lib" -lcursestone-sdk
fi

# ---- prepend what comes before the sources: stamp, includes, flags ----
# The hash stamp must REACH the compiler as a quoted C string literal:
# the quote characters live INSIDE the word (shell concatenation), or
# the macro value would parse as a numeric literal and break CS_PLUGIN.
if [ -n "$ABI_HASH" ]; then
    set -- '-DCURSESTONE_ABI_HASH="'"$ABI_HASH"'"' "$@"
else
    printf '[portable-sdk] warning: no md5 tool found — building WITHOUT the ABI hash claim (the server accepts it and skips the E1010 validation)\n' >&2
fi
if [ -d "$SDK_ROOT/include/cursestone/core" ]; then
    set -- -I"$SDK_ROOT/include/cursestone/core" "$@"
fi
set -- "$CXX_BIN" -std=c++20 -O2 -fPIC -shared -fvisibility=hidden \
    -I"$SDK_ROOT/include" "$@"

printf '[portable-sdk] compiler: %s\n' "$CXX_BIN"
printf '[portable-sdk] ABI hash: %s\n' "${ABI_HASH:-(none)}"
printf '[portable-sdk] building: %s\n' "$out"
"$@" || die "compilation failed"
printf "[portable-sdk] done: %s (drop it into the server's plugins/ folder)\n" "$out"
