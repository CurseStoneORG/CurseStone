# AGENTS.md

Development policy for AI coding agents working on CurseStone. It is the
agent-facing counterpart of `CONTRIBUTING.md` (which addresses human
contributors) and is self-contained: every rule an agent must follow is
written here.

## 1. The Project

CurseStone is an open-source server software for Minecraft: Pocket Edition
(MCPE) **0.15.x**, speaking **protocol 84** (the 0.15.10 client). It accepts
RakNet connections, runs the game world (chunks, blocks, items, entities,
inventories, redstone, mob AI, commands, permissions) and exposes an
extension surface for plugins.

- **Languages:** C23 (RakLib, NBT, binary and math helpers, bundled Lua) and
  C++20 (game logic), set in `CMakeLists.txt`. Python 3 (standard library
  only) is required at build time to generate the Lua bindings.
- **Build system:** CMake >= 3.20 (`CMakePresets.json` provides Ninja presets).
  `build_local.sh` compiles the same sources and flags without CMake.
- **Platforms:** Linux x86_64, Linux ARM64 (cross-compiled), Android ARM64
  (NDK, `cmake/Android.cmake`) and Windows (MSVC, `cmake/Windows.cmake`).
- **Dependencies:** zlib, pthreads (and `dl` where needed), bundled Lua 5.4
  in `third_party/lua`. No other runtime dependency may be added casually.
- **Plugins:** Lua plugins (a folder with `plugin.yml`) and native C++
  plugins (class-based SDK shared libraries built against `include/cursestone/`).
- **Link modes:** `CURSESTONE_MONOLITHIC` is ON by default on Linux and
  Android (the whole core is linked into the `CurseStone` executable and its
  `CS_API` surface is exported so plugins resolve symbols against it). On
  Windows it is OFF: `CurseStone.exe` plus `cursestone-sdk.dll`.
- **Experimental code:** parts of the tree (for example the LevelDB world
  format) are marked `EXPERIMENTAL CODE` in their headers. Experimental code
  has no backward-compatibility guarantee; published release behavior does.

## 2. Required Reading

Read these before changing anything. All of them exist in the repository.

- `CMakeLists.txt`, `CMakePresets.json`, `cmake/` (platform files, the
  `CurseStoneConfig.cmake.in` package template, `gen_lua_bindings.py`).
- `CONTRIBUTING.md` (layout, naming, compatibility requirements).
- `.clang-format` (formatting rules; formatting-only changes go in separate commits).
- `src/CurseStone.cpp`, `src/CurseStone.h`, `src/Server.h`, `src/Server.cpp`
  (entry point and server singleton).
- `include/cursestone/` (the public SDK facade: `Plugin.h`,
  `PluginDescriptor.h`, `Server.h`, `Registries.h`, `Logger.h`, `Config.h`,
  `Forward.h`, `CsExport.h`, `Version.h`).
- `src/plugin/api/Descriptor.h` (the single export surface of the Lua API)
  and `src/plugin/PluginManager.h`.
- `src/event/Event.h`, `EventManager.h`, `EventPriority.h`, `Cancellable.h`.
- `src/scheduler/ServerScheduler.h`, `AsyncPool.h`, `Task.h`.
- `src/network/Network.h`, `SourceInterface.h`, `RakLibInterface.h`.
- `src/world/` headers for the subsystem you touch, and `sdk/README.md`
  when touching anything the SDK ships.
- The files you intend to modify, plus their callers.

## 3. Commands

Only the commands below have been verified against this build configuration.

```bash
# Configure (Release is the default build type)
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
# or with a preset: cmake --preset linux-release   (also: linux-debug, android-arm64)

# Build the server executable
cmake --build build --target CurseStone --parallel

# Build everything
cmake --build build --parallel

# Shared-library layout instead of monolithic (Linux/Android)
cmake -S . -B build-split -G Ninja -DCURSESTONE_MONOLITHIC=OFF

# Run (the working directory is the data directory by default; stop with /stop)
./build/CurseStone
./build/CurseStone --data <data-dir>

# Install the SDK package (headers + CMake config) for plugin builds
cmake --install build --prefix <prefix>

# Build a plugin from an installed SDK folder, no CMake
(cd <prefix> && sh build.sh examples/Hello.cpp -o Hello.so)

# Build without CMake
./build_local.sh
```

Verification available in this repository: a warning-free clean build, a boot
smoke test (`printf 'stop\n' | ./build/CurseStone --data <empty-dir>` must
start and exit cleanly), and the clean-room SDK plugin build above. There is
no automated test suite; do not claim one ran.

## 4. Layout

| Path | Responsibility |
|------|----------------|
| `src/CurseStone.cpp`, `src/Server.*` | Launcher, main tick loop, server singleton |
| `src/Player.*`, `src/player/` | Player state and per-concern implementation files (login, network, chunks, combat, inventory, tick...) |
| `src/network/` | Network manager, RakLib interface, `protocol/` packets, `raklib/`, `query/`, `rcon/` |
| `src/event/` | Event base types, manager, handler lists; events grouped by domain (`block`, `entity`, `inventory`, `network`, `player`, `plugin`, `world`) |
| `src/entity/` | Entities; `mobs/` for mobs, `ai/` for brains and the AI manager |
| `src/block/`, `src/item/`, `src/tile/`, `src/inventory/` | Blocks and registries, items and NBT, tile entities, containers and creative items |
| `src/world/` | World management; `format/` storage, `generator/` terrain generation, `loot/`, `particle/`, `sound/`, `performance/` |
| `src/redstone/`, `src/physics/`, `src/math/`, `src/nbt/` | Redstone logic, physics, math types, NBT |
| `src/plugin/` | Plugin infrastructure: `PluginManager`, `api/` (descriptor and bridges), `backends/lua` and `backends/sdk`, `core/`, `support/` |
| `include/cursestone/` | Public SDK facade headers; plugin-facing and ABI-sensitive |
| `sdk/` | Portable SDK builders (`build.sh`, `build.ps1`, `build.bat`) and `examples/` |
| `src/scheduler/` | `ServerScheduler`, `AsyncPool`/`AsyncWorker`, tasks |
| `src/command/`, `src/permission/` | Commands and permissions |
| `src/utils/`, `src/logger/`, `src/diagnostics/`, `src/workbench/`, `src/wizard/` | Utilities and config defaults, logging, crash/packet diagnostics, performance tooling, first-run wizard |
| `third_party/lua/` | Bundled Lua 5.4 (C); do not modify |
| `cmake/` | Platform toolchain files, SDK package template, binding generator |
| `changelogs/` | Release notes |

Placement rules: new packets go in `src/network/protocol/` and are registered
where existing packets are; new events go under the matching `src/event/<domain>/`;
new blocks/items go beside their siblings and in their registries; anything
exposed to plugins goes through `src/plugin/` and, for native plugins,
`include/cursestone/`. Reuse `src/utils/` before creating a helper.

## 5. Hard Rules

Never violate these.

1. Do not introduce unrelated changes.
2. Do not perform unnecessary refactoring.
3. Do not add production behavior for a specific plugin or test scenario.
4. Do not add development-only dependencies to production code or build.
5. Do not leave temporary code, debugging artifacts or workarounds.
6. Do not change public API or ABI (`include/cursestone/`, the Lua surface,
   `CURSESTONE_ABI_HASH` inputs) unless the task requires it.
7. Do not invent functionality or claim unsupported behavior.
8. Do not mix experimental and stable functionality in one change.
9. Do not edit outside the requested scope without a stated technical reason.
10. Do not create documentation or test directories, and do not add
    documentation-generation workflows. Product documentation lives in other repositories.
11. Do not commit secrets, tokens or credentials, and do not overwrite
    unrelated user changes.

## 6. Architecture

Understand the existing architecture before modifying it.

- **Core vs plugins:** the core owns game rules and protocol correctness.
  Plugins extend behavior only through the published surface. A plugin
  exposing a bug means the generic root cause is fixed in the core; never add
  plugin-specific or test-scenario-specific code to production.
- **SDK boundary:** `include/cursestone/` is the stable facade. Native plugins
  compile against it and resolve `CS_API` symbols against the executable
  (monolithic) or `cursestone-sdk` (split). Changing exported class layouts
  or signatures changes the ABI hash. The Lua surface is generated from
  `src/plugin/api/Descriptor.h`; add exports there, not by hand-written bindings.
- **Events:** state changes that plugins can observe or cancel go through
  `EventManager` with the correct `EventPriority`; cancellable events use `Cancellable`.
- **Networking:** `src/network/` decodes and encodes MCPE protocol 84
  packets and owns RakNet transport. Packets are validated on receipt;
  gameplay decisions are made by player/world code, not by packet classes.
- **Threading:** game state (worlds, entities, players, plugins, the Lua
  runtime) belongs to the main thread. Worker threads (`AsyncPool`,
  compression, file writes, chunk generation) must not touch game state and
  hand results back through the scheduler.
- **Scheduling:** use `ServerScheduler` for deferred and repeating work and
  the async pool for blocking or heavy work. Do not spawn ad-hoc threads.
- **Compatibility:** protocol 84 client behavior, on-disk world formats and
  published plugin APIs must keep working. Experimental code is exempt, but
  verify what is actually published before removing anything.

## 7. Best Practices

- C++20 and C23 as configured; follow `.clang-format` (4-space indent,
  attached pointers/references, about 100 columns) and mirror the naming of the
  surrounding code. Match the neighboring file rather than imposing a style.
- Prefer RAII, `std::unique_ptr`/`std::shared_ptr` with clear ownership, and
  value types. No raw owning pointers, manual `new`/`delete` pairs or leaks.
- Handle errors explicitly at boundaries (I/O, network, plugin code) and
  log through the existing logger; do not swallow failures silently.
- Keep hot paths (tick loop, packet handling, chunk sending) free of
  needless allocation and string lookups.
- Guard cross-thread data with the existing mechanisms; document any
  threading assumption.
- Design APIs to be minimal and hard to misuse; do not widen public headers
  for internal convenience.
- Reuse existing abstractions (registries, managers, helpers) instead of
  building parallel systems. Keep diffs small and focused.

## 8. Code Comments

All new or modified comments and Doxygen documentation are written in
English only. Never mix English and Spanish.

Comments explain technical facts: non-obvious behavior, design decisions,
invariants, constraints, protocol or compatibility requirements, non-trivial
algorithms, threading assumptions, and the reason for unintuitive code.

Prohibited comments:
- Anything describing the user's request, a bug that was fixed, who or what
  changed the code, commits, or the development process.
- Annotations such as `// fix:`, `// updated:`, `// changed:`, `// modified by AI`.
- Comments that restate obvious code or over-explain straightforward logic.

Doxygen:
- New public API classes, functions, methods and declarations get DocBlocks
  with `@brief`, `@param`, `@return` and `@throws` where applicable, describing the
  real behavior.
- Update DocBlocks when a public declaration changes.
- No empty, redundant or meaningless DocBlocks; do not comment every private detail.

```cpp
/**
 * @brief Changes the active world dimension.
 *
 * @param dimension The target dimension.
 * @return True if the transition was successfully initiated.
 */
```

## 9. Testing

- The repository has no automated test suite or test fixtures. Say so
  plainly when asked what was verified.
- Verify with the commands in section 3: build cleanly, boot the server,
  exercise the affected behavior where possible, and build an SDK plugin when
  public headers changed.
- Never claim that a build, run or check succeeded unless you performed it.
- Never add test-only logic, test-plugin exceptions, fixtures or
  development-only behavior to production code.
- Review the diff for regressions and side effects, especially in shared
  headers, whose changes recompile and affect the whole tree.

## 10. Security

- Treat all network, file and plugin input as untrusted: validate lengths,
  counts, ranges and indices before use; bound allocations and loops driven by input.
- Keep memory safe: no unchecked buffer access, no use-after-free, no
  integer overflow in size computations.
- Release resources on every path (RAII); bound queues, caches and per-player state.
- Check permissions on privileged commands and operations through `src/permission/`.
- Never deserialize untrusted data (NBT, packets, config, plugin
  descriptors) without bounds and type checks.
- Never hardcode credentials, tokens or keys, and never commit them.
- Investigate the security impact before changing authentication, packet
  decoding, plugin loading, the Lua sandbox or file handling.
- Report suspected vulnerabilities to the maintainers privately instead of
  describing exploit details in public commits or issues.

## 11. Working Style

For every task:

1. Understand the request.
2. Inspect the relevant source and architecture.
3. Identify the actual cause of the problem.
4. Plan the smallest complete solution.
5. Implement it using existing project conventions.
6. Add Doxygen documentation when public APIs are introduced or changed.
7. Build and verify the affected functionality where possible.
8. Review the complete diff.
9. Remove temporary debugging code and unnecessary comments.
10. Report exactly what changed and which checks were actually performed.

Do not expand the scope of a task without justification.

### Commit messages

English, concise and technical. Use exactly one prefix:

| Prefix | Purpose |
|--------|---------|
| `feat:` | New stable functionality |
| `fix:` | Stable bug fixes |
| `improved:` | Improvements to existing stable functionality |
| `feat-experimental:` | New experimental functionality |
| `fix-experimental:` | Experimental bug fixes |
| `improved-experimental:` | Improvements to experimental functionality |

Examples: `feat: Add player dimension synchronization`,
`fix: Correct packet delivery during world transitions`,
`improved-experimental: Improve experimental scheduler performance`.
Never use generic messages ("update", "changes", "bug fix") and never
classify experimental work as stable.

### Language

English is the only language for new technical content: source comments,
Doxygen, commit messages and developer-facing text.
