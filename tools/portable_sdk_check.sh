#!/usr/bin/env bash
#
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
# portable_sdk_check.sh — the F16 gate, deliberately small (no full
# harness, no server build):
#
#  1. assemble the portable SDK folder with the CMake script mode
#     (no configure);
#  2. copy it to a clean room — the build must use ONLY that copy;
#  3. build examples/Hello.cpp with sh build.sh (one command);
#  4. verify both CS_PLUGIN entry symbols exist in the .so;
#  5. cross-check `build.sh --hash` against an independent Python
#     recomputation of the documented MD5 algorithm, and (when a
#     configure succeeds) against the value CMake itself stamps.
set -e

ROOT="$(cd -- "$(dirname -- "$0")/.." && pwd)"
work="$(mktemp -d)"
cleanup() { rm -rf "$work"; }
trap cleanup EXIT

fail() {
    printf 'PORTABLE SDK: FAIL — %s\n' "$1" >&2
    exit 1
}

printf '[1] assembling the portable SDK (cmake -P script mode)\n'
cmake -DSRC_DIR="$ROOT" -DOUT_DIR="$work/portable" \
    -P "$ROOT/sdk/assemble_portable_sdk.cmake" ||
    fail "assemble_portable_sdk.cmake failed"
[ -f "$work/portable/build.sh" ] || fail "build.sh missing from the assembled folder"
[ -f "$work/portable/include/cursestone/Plugin.h" ] || fail "facade headers missing"
[ -f "$work/portable/include/cursestone/core/world/World.h" ] || fail "core mirror missing"

printf '[2] clean room: copying the folder (the build may use ONLY the copy)\n'
cp -r "$work/portable" "$work/room"

printf '[3] one-command build from the clean room\n'
(cd "$work/room" && sh build.sh examples/Hello.cpp -o Hello.so) ||
    fail "build.sh failed to compile examples/Hello.cpp"
[ -f "$work/room/Hello.so" ] || fail "no Hello.so produced"

# The plugin-NPC example rides the generic entity surface (a Human
# subclass through the factory registry plus the generic creation path) —
# the newest public API this SDK ships. Building it here keeps the
# example compiling against every future header change, exactly like
# Hello.so above.
printf '[3b] one-command build of the plugin-NPC example\n'
(cd "$work/room" && sh build.sh examples/PluginNpc.cpp -o PluginNpc.so) ||
    fail "build.sh failed to compile examples/PluginNpc.cpp"
[ -f "$work/room/PluginNpc.so" ] || fail "no PluginNpc.so produced"

# The floating-text example rides the World::spawnFloatingText surface
# (the Genisys tag carrier) — same clean-room guarantee as above.
printf '[3c] one-command build of the floating-text example\n'
(cd "$work/room" && sh build.sh examples/FloatingText.cpp -o FloatingText.so) ||
    fail "build.sh failed to compile examples/FloatingText.cpp"
[ -f "$work/room/FloatingText.so" ] || fail "no FloatingText.so produced"

printf '[4] verifying the CS_PLUGIN entry symbols\n'
nm -D "$work/room/Hello.so" | grep -q ' cursestone_plugin_desc$' ||
    fail "cursestone_plugin_desc not exported"
nm -D "$work/room/Hello.so" | grep -q ' cursestone_plugin_create$' ||
    fail "cursestone_plugin_create not exported"
printf '    entry symbols: cursestone_plugin_desc + cursestone_plugin_create OK\n'

printf '[5] ABI hash parity: build.sh vs an independent Python recomputation\n'
hash_sh="$(sh "$work/room/build.sh" --hash)" ||
    fail "build.sh --hash failed"
[ -n "$hash_sh" ] || fail "build.sh computed an empty ABI hash"
hash_py="$(python3 - "$work/room" <<'PY'
import os, sys, hashlib
root = sys.argv[1]
paths = []
d = os.path.join(root, "include", "cursestone")
for n in os.listdir(d):
    p = "include/cursestone/" + n
    if n.endswith(".h") and os.path.isfile(os.path.join(root, p)):
        paths.append(p)
core = os.path.join(d, "core")
if os.path.isdir(core):
    for dp, _dn, fn in os.walk(core):
        for n in fn:
            if n.endswith(".h") or n.endswith(".hpp"):
                paths.append(os.path.relpath(os.path.join(dp, n), root).replace(os.sep, "/"))
paths.sort()
h = hashlib.md5()
for p in paths:
    h.update(open(os.path.join(root, p), "rb").read())
print(h.hexdigest())
PY
)" || fail "the Python recomputation failed"
[ "$hash_sh" = "$hash_py" ] ||
    fail "ABI hash mismatch: build.sh=$hash_sh python=$hash_py"
printf '    build.sh == python: %s\n' "$hash_sh"

# Optional (CI always passes; a bare sandbox may lack the deps): the
# value CMake itself stamps. A configure-only run is enough.
printf '[6] CMake parity (configure-only, skipped when deps are missing)\n'
cfg="$work/cfg"
if cmake -S "$ROOT" -B "$cfg" > "$work/cfg.log" 2>&1; then
    hash_cmake="$(grep -E 'CurseStone ABI hash: [0-9a-f]{32}' "$work/cfg.log" | awk '{print $5}')"
    if [ -n "$hash_cmake" ]; then
        [ "$hash_sh" = "$hash_cmake" ] ||
            fail "ABI hash mismatch vs CMake: build.sh=$hash_sh cmake=$hash_cmake"
        printf '    build.sh == cmake: %s\n' "$hash_cmake"
    else
        printf '    configure produced no hash line — skipped\n'
    fi
else
    printf '    configure failed locally (missing deps) — CI covers this comparison\n'
fi

echo "PORTABLE SDK: OK (assemble + clean-room one-command build + exports + hash parity)"
