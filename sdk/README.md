# The portable plugin SDK

One folder, one command, zero CMake: everything a native CurseStone
plugin needs to compile. The headers (`include/cursestone/` facades +
the `include/cursestone/core/` real-class mirror) are the whole
dependency; the two builders stamp the descriptor, the ABI hash and
every compiler flag for you. No configure step, no install, no server
build on the plugin side — ever.

## Quick start

1. Copy this folder anywhere (it ships inside every
   `CurseStone-SDK-<platform>` artifact next to the headers).
2. Write a plugin — start from [`examples/Hello.cpp`](examples/Hello.cpp):

   ```cpp
   #include "cursestone/Plugin.h"

   class MyPlugin : public cs::Plugin {
     public:
       bool onEnable() override {
           getLogger().info("hello!");
           return true;
       }
       void onDisable() override {}
   };
   CS_PLUGIN(MyPlugin, "MyPlugin", "1.0.0", "You")
   ```

3. Build:

   | Platform | Command | Output |
   | -------- | ------- | ------ |
   | Linux / macOS / Termux | `sh build.sh MyPlugin.cpp` | `MyPlugin.so` |
   | Windows (MSVC) | `build.bat MyPlugin.cpp` | `MyPlugin.dll` |

4. Drop the binary into the server's `plugins/` folder.

Options: `-o Name` names the output; `--hash` (`-Hash`) prints the ABI
hash this folder computes; `CXX=` overrides the compiler on
Linux/Termux; `-Lib path\cursestone-sdk.lib` overrides the Windows
import lib location.

## What the builders do for you

- C++20 and both SDK include dirs (`include/`,
  `include/cursestone/core/`).
- The `CURSESTONE_ABI_HASH` descriptor stamp: the same MD5 over the
  sorted facade + mirror headers that the CMake build computes (see
  [versioning](../docs/plugin-api/versioning.md)). A folder whose
  headers match the server's SDK hashes identically — the
  `tools/portable_sdk_check.sh` CI gate keeps the two honest.
- Linux: `-fPIC -shared -fvisibility=hidden`, and NEVER a link against
  the server — the monolithic executable (F15) satisfies the CS_API
  references at dlopen time; split distributions load
  `libcursestone-sdk.so.1` globally before any plugin loads. Never pass
  `-Wl,--no-undefined` to a plugin build.
- Windows: `/std:c++20 /EHsc /O2 /MD /LD` — Release, because the W3 CRT
  gate refuses a Debug-built plugin with code 1011 — plus a link
  against the import lib (`lib/cursestone-sdk.lib`, auto-detected,
  `-Lib` overrides). cl.exe is taken from PATH or found through
  vswhere + VsDevCmd, so `build.bat` runs from ANY prompt.

## Getting this folder

- It ships in every `CurseStone-SDK-<platform>` release artifact.
- From a plain checkout: `cmake -B build && cmake --build build
  --target portable-sdk` → `build/portable-sdk/` (split-mode builds
  also place the SDK library in `lib/`).
- Or install: `cmake --install build --prefix MySdk` — the same file
  set lands in the prefix root.

## Notes

- Match platforms: build the `.so` on Linux (or with the Android NDK
  clang++ from Termux: `CXX=$TOOLCHAIN/bin/aarch64-linux-android24-clang++
  sh build.sh ...`), the `.dll` with MSVC. A mismatched pair is refused
  at load with the E1010 (ABI hash) / E1011 (CRT banner) diagnostics
  instead of crashing the process.
- Intermediate object files land next to the sources (`Hello.obj` on
  Windows).
- Inicio rápido (ES): copia esta carpeta a donde quieras, escribe tu
  plugin con `examples/Hello.cpp` de plantilla y ejecuta
  `sh build.sh MiPlugin.cpp` (Linux/Termux) o `build.bat MiPlugin.cpp`
  (Windows). El `.so`/`.dll` resultante va a la carpeta `plugins/` del
  servidor. Sin CMake, sin instalar nada más.
