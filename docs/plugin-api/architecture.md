# Architecture

## One library, thin launcher

The whole core compiles into the shared library `libcursestone-sdk.so`
(target `cursestone-sdk`, alias `cursestone::sdk`, soversion 1). The
`CurseStone` executable is the thin launcher (main TU: signal wiring,
crash dumps, boot) linked on top of it. Plugins link the same library, so
a plugin and the server share ONE copy of every singleton
(`Server::getInstance()`, `EventManager::get()`, ...).

The library is compiled with `-fvisibility=hidden` +
`VISIBILITY_INLINES_HIDDEN`: every symbol stays local unless a
declaration carries `CS_API` (see `include/cursestone/CsExport.h`). The
exported surface is exactly the documented API — internals
(`PluginManager` internals, chunk machinery, packets...) stay hidden.
`nm -D` over the shipped library is the contract check.

The launcher keeps `ENABLE_EXPORTS ON` (crash backtraces symbolize), the
bundled Lua is linked PRIVATE into the SDK, and installing the SDK
produces `lib/cmake/CurseStone` with `CurseStoneConfig.cmake` +
`CurseStoneConfigVersion.cmake`:

```cmake
find_package(CurseStone 1.0 REQUIRED)
target_link_libraries(MyPlugin PRIVATE cursestone::sdk)
# stamp the descriptor with this SDK's ABI hash:
target_compile_definitions(MyPlugin PRIVATE CURSESTONE_ABI_HASH="${CurseStone_ABI_HASH}")
```

Windows (core lib + minimal exe) is the final, optional phase; the GNU
paths above are the shipped configuration (Linux/Android first).

## The three plugin backends

`PluginManager` scans `plugins/` in one alphabetically ordered pass and
orders the candidates with Kahn's algorithm over the dependency graph
(see [native-sdk.md](native-sdk.md)). Three backends serve the surviving
candidates:

| Backend | Source | Identity | API surface |
| ------- | ------ | -------- | ----------- |
| `SdkPlugin` (`backends/sdk/`) | bare `.so` exporting `cursestone_plugin_desc` / `cursestone_plugin_create` (the `CS_PLUGIN` macro) | descriptor = manifest | `cs::Plugin` subclass, real classes, registries |
| `SdkPlugin` | bare `.so`/`.dll` exporting the descriptor + create symbols | the `CS_PLUGIN`-stamped descriptor = manifest | the class-based SDK surface (the legacy C ABI v1 was removed; a library without the SDK entry is refused with diagnostic 1008) |
| `LuaPlugin` | folder + `plugin.yml` | manifest | sandboxed Lua 5.4 VM; `trusted: true` removes the sandbox |

Every backend implements `PluginBase` (load / enable / disable, name,
version, author, kind), so the manager treats them uniformly: dependency
ordering, duplicate detection, `/plugins reload`, shutdown.

## Threading contract

- Every plugin callback (lifecycle hook, event handler, task, command)
  runs on the MAIN thread. Never block inside a callback.
- The event bus itself is thread-safe (each `HandlerList` mutexes its
  registrations and dispatch snapshots under the lock, running callbacks
  outside of it) — that is what lets the generator workers fire
  `ChunkPopulateEvent`. Touching `World`/`Player` state from a worker is
  still forbidden (see `docs/THREADING.md`).
- Registry reads are mutex-protected; registrations happen on the main
  thread (plugin lifecycle).

## Error isolation

A plugin hook that throws is caught by its backend and logged — the
server never unwinds. The same doctrine covers commands (the
reload-safe command bridge re-resolves the plugin per execution) and Lua
(the pcall + circuit-breaker layer). A plugin can crash itself, never
the server.
