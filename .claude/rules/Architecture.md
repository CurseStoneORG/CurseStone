# Architecture (verified against the current tree)

Everything here was read from sources, build files or CI. Items marked **Unverified** were not confirmed; do not treat them as fact. "Grep-based" means found by text search, not by reading every call path.

## 1. Identity and constants
- MCPE 0.15.x server, protocol 84 only (`CURRENT_PROTOCOL = 84` in `network/protocol/Info.h`; `PROTOCOL_VERSION 84` in `src/CurseStone.h`). LGPL-3.0-or-later.
- `src/CurseStone.h` (umbrella header): `CURSESTONE_API "2.0.0"` (the plugin API generation), codename "Obsidian", tick rate 20/s (`CURSESTONE_TICK_MS 50`).
- Version axes are independent (root `AGENTS.md` section 6): the project version is `CMakeLists.txt` `project(... VERSION 1.0.4 ...)` and drives the SDK package version file; `CURSESTONE_API` is the plugin API generation ("2.0.0" — moved from 1.0.3 when the legacy C ABI v1 was removed; see `docs/plugin-api/versioning.md`); the SDK ABI hash is computed from the public headers at build time. Do not bump any of them silently; report drift if you see it.

## 2. Build shape (`CMakeLists.txt`)
- One executable, `CurseStone`. Sources are globbed with `CONFIGURE_DEPENDS`; new files need no CMake edit. All first-party sources are C++ (`.cpp` with `.h`/`.hpp` headers); a legacy `.c` glob remains but matches nothing — do not add new C sources.
- Language level: C++20 (`CMAKE_CXX_STANDARD 20`, `REQUIRED`). Warnings: `-Wall -Wextra` (GNU/Clang), `/W3` (MSVC). Default build type: Release. The C language stays enabled only for the vendored Lua (built as C99).
- Lua 5.4 is vendored (`third_party/lua`) and built as static lib `lua` (`lua.c`/`luac.c` excluded, warnings off, `LUA_USE_POSIX` off-Windows).
- Links: Threads, zlib (required), `dl` on UNIX, `log`+`android` on Android, `ws2_32 wsock32` on Windows. `ENABLE_EXPORTS ON` for symbolized backtraces. The leveldb world backend is self-contained (`world/format/leveldb/DBEngine`, no external library).
- Extra targets: `cursestone-bot` (`test/bot/`, protocol-84 test client) and the opt-in example plugins `cursestone-example-cpp` / `cursestone-example-npc` (`plugins/HelloCpp/`, `plugins/NpcDemo/`; build against the installed-style SDK surface).
- Size under `src/`: 487 `.cpp`, 565 `.h`, 3 `.hpp`. Zero first-party C sources.

## 3. Language and conventions
- Single C++20 codebase in the `cursestone` namespace and sub-namespaces. Headers use `#pragma once` (567 of 568; one stray include-guard file exists — do not copy that pattern).
- Ownership is `std::unique_ptr`/`std::shared_ptr`; raw owning `new` is rare. Exceptions are essentially unused (a handful of `throw` sites): errors are return values plus logging.
- Logging goes through `utils::MainLogger::get().info/warn/error`. Some internal helpers keep legacy snake_case / `mcp_` names (for example `mcp_section_new` in `world/format/ChunkSection.cpp`); keep existing names, do not rename for style.

## 4. Lifecycle
- `src/CurseStone.cpp`: `main`, SIGINT/SIGTERM handler that only sets a `volatile sig_atomic_t` flag (no logging, malloc or thread creation in handlers), crash-dump hookup, first-run wizard check (`wizard/Installer`; "needs setup" means `cursestone.yml` is missing). Platform backtrace: `execinfo.h` (glibc/macOS) or `_Unwind_Backtrace` (Android).
- `Server` (`src/Server.h` and `src/Server.cpp`) is a singleton via `Server::getInstance()`.
- Boot, in order (`Server::start`): data dir -> `initLogger` (`<data>/server.log`) -> `utils::writeDefaultConfigs` (creates/completes missing files) -> `loadConfig` -> `loadOps` -> `registerBlocksAndItems` -> `SimpleCommandMap` + `registerDefaultCommands` -> `CraftingManager::registerBuiltinRecipes` (recipes are code, not a file) -> `AsyncPool(async_workers)` -> `openNetwork` (`Network`, `RakLibInterface::start`) -> `loadDefaultWorld` -> `PluginManager::get().loadAll(<data>/plugins, <data>/data_pl)` -> `startCommandReader`.
- Tick (`Server::tick`, absolute 50 ms schedule): reap players pending removal -> `ServerScheduler::tick` -> world ticks -> block entities (furnaces) -> global GC (`MemoryManager`) -> network pass 1 -> player updates -> batched packet flush -> network pass 2 -> incremental autosave. `WorkbenchManager` times each phase.
- Shutdown: `Server::shutdown()` flips `running_` and starts a detached watchdog that calls `_Exit(1)` if the loop has not exited within 5 s. Cleanup runs after the loop in `runTickLoop`: `PluginManager::disableAll()` -> `saveAll()` -> console reader stop -> `AsyncPool::stop()` -> "Shutdown complete.". Saving is deliberately post-loop because `/stop` comes from the `CommandReader` thread.

## 5. Subsystems
- **Network** (`network/`): `Network` owns `RakLibInterface` (UDP, own thread), `QueryHandler`, RCON (`rcon/`). `network/raklib` is the RakNet implementation in C++ (Session, SessionManager, UDPServerSocket) with an O(1) endpoint index. `network/protocol` has about 129 files of packets. Incoming: `Network.cpp` -> `PacketPool::create(pid)` (a `switch` over IDs from `Info.h`) -> `Player::handleDataPacket` (`player/PlayerNetwork.cpp`). `CompressBatchedTask` compresses batches via `AsyncPool`.
- **Player** (`Player.h/.cpp` + `player/`): one class split by concern: `PlayerLogin`, `PlayerNetwork`, `PlayerTick` (movement, chat, actions, interact), `PlayerBlocks`, `PlayerCombat`, `PlayerContainers`, `PlayerInventory`, `PlayerChunks`, `PlayerWorld`, `PlayerSleep`, `PlayerStats`, `PlayerIdentity`. `player/PlayerInternal.h` is internal to these files. Position stores the **feet**; wire move packets carry the **eye** (eye height 1.62).
- **World** (`world/`): `World`, `ChunkManager`, `LightEngine`, `Explosion`, `PortalRegistry`, per-chunk tile index (`tiles_by_chunk_`). Formats via `WorldProvider`/`WorldProviderManager`: Anvil (`.mca`, default, has an async writer thread) and LevelDB (self-contained engine, selected by `world.format: leveldb`, experimental — see `docs/experimental/world-storage-leveldb.md`). Generators chosen in `World.cpp` by name: `normal` (default), `flat`, `nether`, `void`/`empty`; Normal uses `biome/`, `carver/`, `noise/`, `object/`, `populator/`, `structure/`, and chunk generation runs as `GenerationTask` on the async pool. Extra subdirs: `particle/`, `sound/`.
- **Blocks/Items/Tiles/Entities**: blocks are flyweight singletons derived from `Block` (virtual `id()` etc.), registered in `block/BlockRegistry.cpp`; items from `Item`, registered in `item/ItemRegistry.cpp` (`Item::registerAll`); block entities (`Tile`: chest, furnace, sign, spawner) built through `tile/TileFactory.cpp::createTileForBlock`; entities: `Entity` -> `Living` -> `Creature` -> `Animal` / `Monster`, `Human`, `Projectile`, plus concrete mobs (Chicken, Cow, Creeper, Pig, Sheep, Skeleton, Wolf, Zombie) and non-living entities (item drop, XP orb, falling sand, primed TNT, arrow). No pathfinding or mob AI per README.
- **Inventory** (`inventory/`): Base/Player/Chest/Furnace inventories, `CraftingManager`, `Recipe`, `CreativeItems.h`.
- **Events** (`event/`): `EventManager` (typed handler lists, priorities, cancellation) and event classes by domain (block, entity, inventory, player, plugin, potion, redstone, server, weather, world). Grep-based: `EventManager` call sites live in `player/*.cpp` and `entity/Living.cpp`; how many of the event classes are actually fired was **not** determined.
- **Commands** (`command/`): `SimpleCommandMap`, `CommandReader` (console thread), built-ins in `command/defaults/` (deop, gamemode, give, help, kick, kill, list, op, plugins, save, say, status, stop, teleport, time, version, weather, workbench), registered in `command/Defaults.cpp`.
- **Permissions** (`permission/`): `Permissible`, `PermissibleBase`, `PermissionAttachment`, ban lists, `DefaultPermissions::registerCorePermissions`. Ops are loaded/saved by `Server` (`loadOps`/`saveOps`).
- **Scheduler** (`scheduler/`): `ServerScheduler` (sync tasks plus async completion callbacks, always ticked), `AsyncPool` (workers; exceptions are caught per task), `FileWriteTask`.
- **Plugins** (`plugin/`): see section 6.
- **Support**: `utils/` (`Config` minimal YAML+INI, `DefaultConfig`, `PlatformCompat.h`, `ThreadPort`, `VersionString`, `BlockIterator`), `diagnostics/`, `workbench/` (`/workbench` profiler with watchdog thread), `CrashDump`, `MemoryManager` (RSS budget + GC interval), `ThreadManager` (joins registered threads), `wizard/` (first-run installer, `InstallerLang`), `physics/`, `redstone/`.

## 6. Plugin host
`src/plugin/` layout (F12): `PluginManager.{h,cpp}` at the root; `core/` (PluginBase, the owner-tracked registries/capabilities/services); `api/` (Descriptor.h + BindRuntime/TypeTraits and the cs:: facade implementations); `backends/sdk/` (SdkPlugin) and `backends/lua/` (LuaPlugin, LuaBindings, Bindings*, LuaCommand); `support/` (MiniJson, MiniYaml, PathSafe).
Two load types, both under `<data>/plugins/` (see `docs/PLUGINS.md` for the full reference):
- **Lua folder plugins**: only folders that contain `plugin.yml` are plugins; a lone `main.lua` is ignored with a warning. Manifest fields read in `LuaPlugin.cpp`: `name`, `version`, `author`, `api`, `main`. Entry callbacks: `onEnable`, `onDisable`. Plugins load and enable alphabetically; duplicate names/folders leave all duplicates disabled with a warning.
- **Native SDK plugins**: class-based `.so`/`.dll` libraries built against the installed `cursestone::sdk` package, dropped directly into `plugins/` (no manifest file). The `CS_PLUGIN` macro stamps the descriptor entry symbols; identity (name, version, author, api) comes from the descriptor. The file stem owns the private data folder. A folder whose `main` points at a `.so`/`.dll` is not loaded (the log explains why). A bare library without the SDK entry symbols is refused with the 1008 diagnostic (the legacy C ABI v1 was removed).
- Per-plugin data: `<data>/data_pl/<pluginFolder|fileStem>/` at the server root, reachable only through the `data.*` API (`PathSafe.h` guards relative paths). `resourcesDir_` is `<plugin>/resources` (plugin-owned, unrelated to the repo-root `resources/`).
- Lua globals registered in `plugin/backends/lua/Bindings*.cpp`: `log`, `server` (including `server.worlds`), `player`, `plugin`, `events`, `commands`, `data`, `import`. Native plugins call the same core through the exported `CS_API` classes (`src/plugin/api/` is the facade implementation).
- Execution limits: every Lua call goes through `LuaPlugin::pcall`. A VM count hook (`LuaPlugin::checkLimits`) enforces `settings.plugin-instruction-limit` and `settings.plugin-time-limit-ms` per outermost call. `settings.plugin-max-errors` consecutive failed outermost calls disable the plugin on the next tick. Limits are read once in `Server::loadConfig`; C functions such as `string.rep` are not interruptible by the hook.
- `/plugins` lists every plugin (native ones with a `[C++]` tag); `/plugins reload` disables, unloads and re-scans the folder on the main thread.
- Any change to the plugin API surface is a public API change; document it in `docs/PLUGINS.md`.

## 7. Configuration
- Read from the working directory by `Server::loadConfig()`; defaults live in `utils/DefaultConfig.cpp` and are written when files are missing.
- `server.properties` (INI): `server-ip`, `server-port`, `motd`, `max-players`, `gamemode`, `difficulty`, `white-list`, `online-mode`, `view-distance`, `world-name`, `world-seed`.
- `cursestone.yml` (YAML): sections `settings` (`async-workers`, `autosave-ticks`, `advanced-log`, `plugin-instruction-limit`, `plugin-time-limit-ms`, `plugin-max-errors`), `world` (`format`, `generator`), `memory` (`max-mb`, `gc-interval-ticks`); network/logging keys in the repo-root sample are **not** read by `loadConfig` (grep-based).
- Language strings: `wizard/InstallerLang` holds built-in installer text.

## 8. Threads
RakLib thread; console `CommandReader`; `AsyncPool` workers; Anvil writer; workbench watchdog; shutdown watchdog. Game state is mutated on the main tick thread; hand off work with `ServerScheduler`/`AsyncPool`. `Server::playersSnapshot()` exists so other threads iterate a copy of the roster. Do not include pthread headers where MSVC compiles; use the wrappers in `utils/`.

## 9. Unresolved questions (do not assume)
- Repo-root `resources/` (`cursestone.yml`, `server.properties`, `eng.ini`): no reference found in `CMakeLists.txt` or `src/`; its YAML layout differs from `DefaultConfig.cpp`. Purpose **Unverified**; it looks like a stale sample.
- 50 `registerBlock` calls exist in `BlockRegistry.cpp` while `src/block` holds 62 `Block*.h` headers; the difference is largely base/helper classes, but a block header existing does not mean the block is registered.
- LevelDB provider is a real self-contained engine (`world/format/leveldb/`), but it stays experimental: round-trip behavior against real device worlds is **Unverified**.
- `Server.h` marks a group of accessors that currently delegate to `server.properties` or act as stubs; not audited one by one.
- Blocks, items, entities, generators and individual packets were sampled, not exhaustively read.
