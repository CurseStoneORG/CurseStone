#!/usr/bin/env bash
# Local build without CMake (the sandbox does not ship it). Same sources and
# flags as CMakeLists.txt: C23 for .c, C++20 for .cpp, -Isrc,
# -Isrc/world/generator (vgen headers include "vgen/..." relative to it),
# -Iinclude (the <cursestone/...> facade headers CMake already adds via
# target_include_directories), -Ithird_party/lua (bundled Lua 5.4 headers),
# -g debug symbols in every build type (crash backtraces symbolize to source
# lines), and link with -lpthread -lz -ldl -rdynamic.
set -euo pipefail
cd "$(dirname "$0")"

OUT="${OUT:-/tmp/cs_build}"
mkdir -p "$OUT/obj"

CFLAGS="-std=c2x -O2 -g -w -Isrc -Iinclude -Isrc/world/generator -Ithird_party/lua"
CXXFLAGS="-std=c++20 -O2 -g -w -Isrc -Iinclude -Isrc/world/generator -Ithird_party/lua -pthread"

rm -f "$OUT/.fail"
pids=()
n=0
# An object is reused only if it is NEWER than its source file AND than ALL
# project headers. Without this, editing a .h left the other .o files with the
# old class layout (broken ODR) and failures showed up as odd runtime behavior
# instead of compile errors.
#
# NOTE: this must NOT be `sort -rn | head -1` — head exits after the first
# line and sort can be SIGPIPE'd mid-write under load, which with pipefail
# aborts the whole build with exit 141 and no diagnostics. awk below reads
# the full stream, so no producer can die of SIGPIPE.
NEWEST_HDR=$(find src include -name '*.h' -printf '%T@ %p\n' \
  | awk 'BEGIN{m=-1} {if ($1+0 > m) {m=$1+0; p=$0}} END{if (p!="") {sub(/^[^ ]* /,"",p); print p}}')

# F11: the Lua trampolines generate from the descriptor X-macros into the
# build directory (never committed) — the same step CMakeLists.txt runs as
# a custom command. The generated TU joins the compile set below.
CS_GEN_DIR="$OUT/generated"
mkdir -p "$CS_GEN_DIR"
python3 cmake/gen_lua_bindings.py src/plugin/api/Descriptor.h "$CS_GEN_DIR"
GEN_SRC="$CS_GEN_DIR/CsGeneratedBindings.cpp"

generated_obj() {
  # The generated TU rebuilds when the descriptor or the generator is newer
  # than its object (the same freshness rule the source loop applies).
  local o="$OUT/obj/CsGeneratedBindings.cpp.o"
  [ "$o" -nt "$GEN_SRC" ] && [ "$o" -nt src/plugin/api/Descriptor.h ] \
    && [ "$o" -nt cmake/gen_lua_bindings.py ]
}
if ! generated_obj; then
  rm -f "$OUT/obj/CsGeneratedBindings.cpp.o"
  g++ $CXXFLAGS -c "$GEN_SRC" -o "$OUT/obj/CsGeneratedBindings.cpp.o"
fi

while IFS= read -r f; do
  o="$OUT/obj/${f//\//_}.o"
  if [ -f "$o" ] && [ "$o" -nt "$f" ] && [ "$o" -nt "$NEWEST_HDR" ]; then continue; fi
  # Delete the old .o BEFORE compiling: if compilation fails, no stale object
  # can remain and let the link pass as if everything was fine (this hid an
  # error once).
  rm -f "$o"
  ( gcc $CFLAGS -c "$f" -o "$o" || touch "$OUT/.fail" ) &
  pids+=($!); n=$((n+1))
  if [ $((n % 4)) -eq 0 ]; then wait; fi
done < <(find src -name '*.c')
wait

n=0
while IFS= read -r f; do
  o="$OUT/obj/${f//\//_}.o"
  if [ -f "$o" ] && [ "$o" -nt "$f" ] && [ "$o" -nt "$NEWEST_HDR" ]; then continue; fi
  rm -f "$o"
  # The AVX2 noise kernels need the ISA enabled for this TU only. The
  # rest of the build keeps the generic x86-64 baseline so the scalar
  # fallback (and every vanilla output) stays byte-identical.
  if [ "$f" = "src/world/performance/NoiseOptimizerAVX2.cpp" ]; then
    ( g++ $CXXFLAGS -mavx2 -mno-fma -c "$f" -o "$o" || touch "$OUT/.fail" ) &
  else
    ( g++ $CXXFLAGS -c "$f" -o "$o" || touch "$OUT/.fail" ) &
  fi
  pids+=($!); n=$((n+1))
  if [ $((n % 4)) -eq 0 ]; then wait; fi
done < <(find src -name '*.cpp')
wait

# Bundled Lua 5.4 — mirrors CMakeLists.txt (static lib linked into the exe;
# lua.c/luac.c excluded because they define main()). Without this the link
# fails with undefined references to lua_*.
n=0
while IFS= read -r f; do
  o="$OUT/obj/${f//\//_}.o"
  if [ -f "$o" ] && [ "$o" -nt "$f" ]; then continue; fi
  rm -f "$o"
  ( gcc $CFLAGS -c "$f" -o "$o" || touch "$OUT/.fail" ) &
  pids+=($!); n=$((n+1))
  if [ $((n % 4)) -eq 0 ]; then wait; fi
done < <(find third_party/lua -maxdepth 1 -name '*.c' ! -name 'lua.c' ! -name 'luac.c')
wait

g++ -rdynamic -pthread -o "$OUT/CurseStone" "$OUT"/obj/*.o -lz -ldl
if [ -f "$OUT/.fail" ]; then
  echo "BUILD FAILED: compilation errors occurred (see above)" >&2
  exit 1
fi
echo "built $OUT/CurseStone ($(ls -la "$OUT/CurseStone" | awk '{print $5}') bytes)"

# Optional chunk-pipeline benchmark harness (tests/workbench). Opt-in via
# WITH_WORKBENCH=1 because it is a development tool: the release build and
# the default script run stay server-only. The harness links the SAME
# objects the server links, so it always benchmarks the exact production
# pipeline; its object lives outside obj/ so the server link never sees it.
if [ "${WITH_WORKBENCH:-0}" = "1" ]; then
  g++ $CXXFLAGS -c tests/workbench/workbench.cpp -o "$OUT/workbench.cpp.o"
  # src/CurseStone.cpp carries the server's main(); the harness provides
  # its own, so that object is excluded from this link only.
  bench_objs=$(ls "$OUT"/obj/*.o | grep -v 'obj/src_CurseStone.cpp.o')
  g++ -rdynamic -pthread -o "$OUT/CurseStoneWorkbench" \
      "$OUT/workbench.cpp.o" $bench_objs -lz -ldl
  echo "built $OUT/CurseStoneWorkbench ($(ls -la "$OUT/CurseStoneWorkbench" | awk '{print $5}') bytes)"
fi