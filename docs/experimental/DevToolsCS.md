# DevToolsCS — loading plugins straight from source (EXPERIMENTAL)

Status: **experimental, prototype shipped**. Nothing in this document is
official API documentation. The prototype lives at
`plugins/DevToolsCS/src/DevToolsCS.cpp` (opt-in CMake target
`cursestone-example-devtoolscs`) and carries the
`// EXPERIMENTAL CODE: in full development` marker.

## Purpose

A pmmp-DevTools-style loader for CurseStone: drop a plugin's **source**
into a watched folder, and the server builds and loads it — no manual
`.so`/`.dll` build step for the operator. The target workflow:

```
data_pl/DevToolsCS/src/HelloDev.cpp     <- edit freely
/devtools build                         <- host toolchain compiles it
/plugins reload                         <- the server loads the result
```

## Feasibility answer (short)

**Yes, it works on POSIX hosts, and the prototype proves it end to end.**
CurseStone's native plugins are shared libraries whose SDK references the
server resolves at dlopen time (F15 monolithic layout), so a plugin built
on the machine that runs the server is loadable by construction — the
prototype compiles with the host's clang++/g++ and the result enables
like any native plugin (verified live: a `HelloDev.cpp` compiled by the
prototype enabled after `/plugins reload`).

Two host requirements follow from that design:

1. **A toolchain on the server host.** The prototype probes
   `CS_DEVTOOLS_CXX`, then `clang++`, `g++`, `c++` in PATH. On
   Linux/Termux this is one package; the server never ships a compiler.
   Windows needs MSVC `cl.exe` plus its environment (vcvars), which is
   its own project — the prototype refuses to build there for now.
2. **The SDK headers next to the server.** The compile step needs the
   facades (`include/cursestone/*.h`) and the real-class mirror
   (`include/cursestone/core/**`) — exactly the portable SDK folder.
   Auto-detect order: `./sdk/include` (portable SDK layout), `./include`
   (installed layout), override with `CS_SDK`.

## Current implementation

* `/devtools build` scans `data_pl/DevToolsCS/src/*.cpp` (one file per
  plugin, single-file plugins like the pmmp flow), compiles each into
  `data_pl/DevToolsCS/cache/<Name>.so` with the `sdk/build.sh` flag set
  (`-std=c++20 -O2 -fPIC -shared -fvisibility=hidden`, both include
  roots), and copies fresh libraries into `plugins/`. A mtime cache
  skips sources whose build is current; compiler errors land in
  `cache/<Name>.log` and the server log.
* `/devtools status` reports the detected SDK folder, the toolchain and
  the watched sources.
* The compiled library carries **no ABI-hash claim**, which the loader
  accepts (hash claims are optional by contract). Production should
  stamp the same MD5 the server computes.

## Deliberate limits of the prototype

* **Reload is not automatic — on purpose.** The loader runs inside a
  plugin, so calling `PluginManager::reloadAll()` from its own command
  callback would `dlclose` the calling plugin mid-stack (the scheduled
  task / lambda frames live in the caller's library). The operator runs
  `/plugins reload`. The production design moves the final load into a
  core console command (`PluginManager::loadOne` on the main thread),
  which has no plugin frame on the stack and enables single-plugin
  loading without touching the others.
* One source file per plugin (no multi-TU linking yet); dependencies
  between source plugins follow whatever `reloadAll` already does.
* POSIX only (see above).

## Expected final architecture

1. Core: `PluginManager::loadOne(path)` — builds the candidate, runs the
   same dependency/diagnostic checks as `loadAll`, loads ONE plugin,
   returns a diagnostic on refusal. Console command
   `/devtools load <Name>` calls it (core frame, no plugin code on the
   stack), so reload becomes single-plugin and safe.
2. Loader plugin keeps the source watching, the mtime cache and the
   compiler invocation, then asks the core command to load the result.
3. Optional: watch-mode (recompile on change) driven by the scheduler,
   never from inside the plugin's own frames.

## Design decisions

* **Host toolchain instead of an embedded compiler**: embedding a C++
   compiler stack (LLVM) inside the server costs tens of MB and endless
   platform work for zero benefit where clang++/g++ already exist
   (Termux ships clang in one `pkg install`). The `.cpp -> .so` step is
   a subprocess for exactly the OS the server runs on, which is the
   whole point.
* **Source of truth stays `plugins/`**: the loader installs standard
  native libraries, so every other tool (reload, unload, descriptors,
  data folders) keeps working unchanged.
* **No hot-reload magic**: the era of a `dlopen`-based server makes
  unload/reload of the calling library unsafe from plugin code; the
  design keeps the unsafe frame out of the picture instead of patching
  around it.
