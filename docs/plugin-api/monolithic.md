# Monolithic mode (F15)

One self-contained executable per platform: the whole server core is
linked **inside** the `CurseStone` executable and external plugins still
load as plain `.so` files — they resolve every SDK symbol against the
executable at `dlopen` time. There is no `libcursestone-sdk` in a
monolithic build.

## The option

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCURSESTONE_MONOLITHIC=ON
```

| Platform      | Default | Why                                                    |
| ------------- | ------- | ------------------------------------------------------ |
| Linux x86_64  | **ON**  | single-file deploys on hosting panels                  |
| Linux ARM64   | **ON**  | same                                                   |
| Android ARM64 | **ON**  | one file is much friendlier on Termux                  |
| Windows x86_64 | OFF    | exe + `cursestone-sdk.dll` + import lib is the MSVC plugin story; the DLL search path does the work |

`CURSESTONE_MONOLITHIC=OFF` keeps the F9c split layout (launcher +
shared SDK side by side, `$ORIGIN` RPATH) on every platform and must
keep passing `ctest -R plugin_api` (it does; verified on Windows CI and
locally).

## How the core is linked

- `cursestone-sdk` becomes an **OBJECT** library. Every object file of an
  object library reaches the consumer's link line unconditionally — a
  static archive would let the linker *drop* unreferenced CS_API members
  (and with them the vtables/typeinfo plugins need), and whole-archive
  flags differ per linker. Objects cannot be dropped.
- The executable keeps `ENABLE_EXPORTS ON` and adds
  `-Wl,--export-dynamic`; the core stays `-fvisibility=hidden`, so the
  exported surface is exactly what is marked `CS_API` (functions, public
  class vtables and their typeinfo). The launcher's own globals stay
  exported for crash-backtrace symbolization, as before.
- Verified by `tools/check_monolithic_exports.sh` (CI step on every ELF
  job, cross-architecture via binutils): a representative sample of
  `nm -D` exports plus the assertion that the executable has **no**
  `NEEDED` entry for `libcursestone-sdk`.

## What a plugin project changes: nothing on Linux

Plugin sources, the `CS_PLUGIN` macro and the ABI-hash stamp are
identical in both modes. The only difference is at link time:

- **Monolithic SDK package** (`find_package(CurseStone)` on a
  monolithic install): `cursestone::sdk` is an **INTERFACE** target —
  headers (facades + the `core/` real-class mirror), compile features,
  ABI hash. The plugin links *no* library; its CS_API references stay
  undefined. **Never build plugins with `-Wl,--no-undefined`** — the
  symbols resolve when the server loads the plugin.
- **Split SDK package** (Windows, or `CURSESTONE_MONOLITHIC=OFF`
  builds): `cursestone::sdk` is the imported library target, as before.

At runtime with `RTLD_LOCAL` the plugin's undefined CS_API symbols are
resolved against the *global scope*, whose first object is the
executable — this is why `--export-dynamic` is load-bearing. Exceptions,
RTTI (`dynamic_cast`, cross-DSO `catch`), `std::string` and
`std::function` all cross the boundary; the `TestThrow` plugin in the
`plugin_api` suite exercises the exception and RTTI paths on every
platform.

## Packaging

| Platform | Server archive | SDK zip |
| -------- | -------------- | ------- |
| Linux x86_64 / ARM64, Android ARM64 | `CurseStone-<plat>.tar.gz`: `CurseStone` + `start.sh` + empty `plugins/` + empty `worlds/` | `CurseStone-SDK-<plat>.zip`: `include/cursestone/` (facades + `core/` mirror) + `lib/cmake/CurseStone/` |
| Windows x86_64 | `CurseStone-windows-x86_64.zip`: exe + pdb + dll + import lib + pdb (unchanged) | SDK zip additionally carries `lib/cursestone-sdk.lib` (import lib) |

The default data path is the working directory, so the shipped empty
`plugins/` folder next to the binary is the plugin folder operators
drop `.so` files into. `start.sh` never looks for a library: monolithic
archives have none, and split builds are found by the loader through
`$ORIGIN` on its own.

## Performance (x86_64, Release, sandbox, flat world boot to "stop")

| Metric | Split (OFF) | Monolithic (ON) |
| ------ | ----------- | --------------- |
| Boot (3 runs, median) | 944 ms | 909 ms |
| Files shipped (with debug symbols, repo policy `-g`) | 0.99 MB exe + 128.1 MB lib | 130.7 MB exe (one file) |
| Files shipped (stripped) | 5.72 MB total | 7.33 MB |

Monolithic boots ~4% faster (one fewer DSO load/relocation pass). The
stripped file is ~28% larger than the stripped pair: `--export-dynamic`
keeps the full global symbol table in `.dynsym` and nothing can be
dropped at link time — that is the price of plugin resolution against
the executable, and it buys one-file deploys.

## Android (Termux) — CI status: NOT VERIFIED on bionic

The Android CI job **compiles** the monolithic executable and verifies
its exported surface, but CI cannot run an Android device or emulator.
That an external plugin resolves the executable's symbols under bionic
is therefore **NOT VERIFIED by CI**. Everything else (export gate,
ABI hash, packaging) is verified. Manual verification checklist:

```bash
# 1. Build the server in Termux (same toolchain for the plugin below).
pkg install -y git cmake ninja-build clang zlib python
git clone https://github.com/CurseStoneORG/CurseStone.git
cd CurseStone
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
#    Expect: "[5xx/58x] Linking CXX executable CurseStone", no
#    libcursestone-sdk produced next to it.

# 2. Install the portable SDK (headers + builder + examples) and
#    compile the Hello example as the external plugin.
cmake --install build --prefix sdk-dist/CurseStone-SDK
sh sdk-dist/CurseStone-SDK/build.sh \
   sdk-dist/CurseStone-SDK/examples/Hello.cpp -o Hello

# 3. Stage the packaged layout.
mkdir -p termux-data/plugins
cp Hello.so termux-data/plugins/

# 4. Boot with the plugins folder next to the binary (data path = CWD).
cd termux-data && cp ../build/CurseStone . && printf 'stop\n' | ./CurseStone
```

Expected output (all three are the pass criteria):

- no `dlopen failed` / `cannot locate symbol` line for
  `Hello.so` — bionic resolved the CS_API surface
  against the executable;
- `Plugin enabled: Hello v1.0.0 [native] by CurseStoneORG` — the
  plugin's hooks ran against the server's singletons;
- exit code 0 on `stop` and a clean `Shutdown complete.` line.

If bionic ever refuses, the failure mode is a
`"cannot locate symbol ..."` line naming the missing CS_API symbol —
report it with the Termux clang version.

## Compatibility notes

- The ABI hash did not change for F15 itself (no public header edits):
  plugins built against a previous split-mode SDK of the same commit
  load against the monolithic executable without a rebuild — their
  undefined symbols simply resolve against the executable now.
- Windows behavior is intentionally untouched: same option default, same
  archive, same plugin story. Do not enable monolithic mode there.
- A monolithic executable and the plugins MUST come from the same SDK
  commit (same ABI hash) — the E1010 gate enforces it, exactly as in
  split mode.
