# Plugin API rewrite — progress

Branch: `refactor-plugin-api` (from `stable` @ e81d1bf).
Goal: PMMP-style plugin API — no artificial limits, real server classes
(Server, Scheduler, CommandMap, EventManager, worlds, players, entities)
exposed to plugins, plus registries where a plugin can ADD things the
software does not ship.

Phases: F1 SDK exportable · F2 cs::Plugin + deps · F3 public Server ·
F4 events · F5 registries · F6 packet hooks · F7 inter-plugin · F8 Lua +
ABI hash · F9 migration. Windows (core lib + minimal exe) is the final,
optional phase.

---

## F1 — SDK exportable — DONE

What was done:

- `include/cursestone/CsExport.h`: the `CS_API` visibility macro.
  `CURSESTONE_SDK_BUILD` (defined by the sdk target only) flips it to
  `__declspec(dllexport)` on Windows; GNU/Clang/Android get
  `__attribute__((visibility("default")))`.
- CMake split: the whole core moved into the new SHARED library target
  `cursestone-sdk` (alias `cursestone::sdk`, soversion 1, `EXPORT_NAME
  sdk`). The `CurseStone` executable is now the thin launcher (main TU,
  signal wiring) linked against it. The pre-existing `ENABLE_EXPORTS ON`
  on the exe is kept; `-fvisibility=hidden` +
  `VISIBILITY_INLINES_HIDDEN` apply to the sdk target, so only
  CS_API-marked declarations leave the library.
  Bundled Lua is linked PRIVATE into the sdk (`POSITION_INDEPENDENT_CODE
  ON` — required for the shared link).
- CS_API marks for the launcher boundary (main() TU calls these across
  the library edge): `Server`, `CrashDump`, `Diagnostics`, `wizard::
  Installer`, `utils::MainLogger`, `mcp_main_logger_async_destroy`,
  `mcp_main_logger_get_instance`. Internal classes (PluginManager,
  ChunkManager, World...) stay hidden — verified with `nm -D`.
- Package: `install(TARGETS cursestone-sdk EXPORT CurseStoneTargets)`,
  `install(DIRECTORY include/cursestone)`, generated
  `CurseStoneConfig.cmake` / `CurseStoneConfigVersion.cmake`
  (SameMajorVersion) into `lib/cmake/CurseStone`; external plugin
  projects consume `find_package(CurseStone)` + `cursestone::sdk`.
- Tests: `test/plugin_api/` registered with CTest (label run:
  `ctest -R plugin_api`). First test `plugin_api_sdk_link` = external
  consumer shape: links `cursestone::sdk`, addresses exported
  singletons; any lost CS_API mark breaks it at link time.

Tests run:

- `ctest -R plugin_api` → `1/1 plugin_api_sdk_link ... Passed` (100%).
- Launcher smoke: `./CurseStone` boots and writes first-run config as
  before the split.

Decisions:

- One shared lib for the whole core (not per-module libs): single
  singleton space for plugins and server, one install target, no
  inter-module export matrix.
- The launcher keeps `ENABLE_EXPORTS` for backtrace symbolization; core
  frames resolve through the sdk's own debug info.
- Verified export surface: 245 exported `T` symbols after F1 (only
  CS_API-marked classes); World/PluginManager/ChunkManager stay hidden.

Risks / notes:

- Windows (core lib + minimal exe) is deferred to the final optional
  phase; MSVC paths are guarded but untested here.

What is next: F2 — `cs::Plugin` base class, `CS_PLUGIN` macro, plugin
descriptor with depend/softdepend/loadBefore and dependency-ordered
loading.

---

## F2 — cs::Plugin + CS_PLUGIN + dependency-ordered loading — DONE

What was done:

- Public headers (include/cursestone/): `Version.h` (guarded
  CURSESTONE_API), `Forward.h` (light forward decls of the REAL server
  classes), `Logger.h` (`cs::Logger`, printf-style, "[Name]" prefix),
  `Config.h` (`cs::Config`, flat config.yml in the data folder, typed
  getters, sorted save), `PluginDescriptor.h` (`cs::PluginDescriptor`:
  name/version/author/api + `depend` / `softdepend` / `loadBefore`
  lists), `Plugin.h` (`cs::Plugin` base class with onLoad/onEnable/
  onDisable, getServer/getLogger/getConfig/getDataFolder/getName/...
  and the `CS_PLUGIN(Class, ...)` / `CS_PLUGIN_DEPENDS(Class, ...,
  {hard}, {soft}, {before})` macros that export
  `cursestone_plugin_desc` / `cursestone_plugin_create`).
- Core: `src/plugin/SdkPlugin.{h,cpp}` — the new PluginBase backend for
  class-based native .so plugins (dlopen RTLD_LOCAL, descriptor IS the
  manifest, same api-claim rule as the legacy backend, context injected
  into the cs::Plugin before onLoad, every hook catch-guarded, dtor
  deletes the object and dlclose()s). `src/plugin/PluginApi.cpp` —
  Logger/Config implementation inside the core (plugins never touch the
  logger/YAML internals).
- PluginManager: reads `depend`/`softdepend`/`loadBefore` from
  plugin.yml (string or list form) and peeks native libraries (RTLD_LAZY
  dlopen + descriptor read + dlclose) to learn their backend (class API
  vs legacy vtable) and dependency lists. Kahn topological sort with an
  alphabetical tie-break: hard deps load first, a missing hard dep is
  refused with the new code-1009 diagnostic ("missing required
  dependency"), hard cycles are refused ("circular dependency"),
  softdepend/loadBefore only order when the target exists. Reproducible
  order across boots.
- Tests: `test/plugin_api/` grew the real integration suite:
  `plugins/TestBase.cpp` (config round-trip), `plugins/TestDep.cpp`
  (hard dep on TestBase, sorts alphabetically first — only the graph
  can put TestBase ahead), `plugins/TestMissingDep.cpp` (must be
  refused, hooks must never run), `lua/TestLuaDep/` (plugin.yml
  `depend: [TestBase]`), and `run_tests.py` which boots the REAL server
  against a throwaway data dir, drives the console through stdin and
  asserts ordering/refusal/config markers in server.log. Suite builds
  with `--target plugin_api_suite`.

Tests run:

- `ctest -R plugin_api` → `1/1 plugin_api ... Passed` (100%): dep order
  (native + Lua), config round-trip values, E1009 missing-dep refusal
  with zero hooks run, clean console shutdown.
- Regression: SpawnProtection, FloatingTextDemo, MultiWorldTest (Lua)
  and HelloNative.so (legacy C ABI, auto-routed to the NativePlugin
  backend) all load and enable on a real boot.

Decisions:

- The legacy C vtable ABI stays untouched and is selected per-library
  by symbol lookup (cursestone_plugin_desc present -> SdkPlugin, else
  CurseStonePlugin_entry -> NativePlugin); no existing .so changes hands.
- cs::Config is deliberately FLAT (documented contract); structured
  configs stay the plugin's own file inside getDataFolder().
- Dependency resolution happens on pre-load display names (stems /
  manifest names); the post-load duplicate check still catches
  descriptor renames.

Risks / notes:

- SdkPlugin::peek() executes the plugin's descriptor hook (static data
  return) inside a RTLD_LAZY open before the load decision — same trust
  level as loading the library itself, documented in the header.

What is next: F3 — public `cs::Server` surface (getPluginManager /
getScheduler / getCommandMap / getEventManager, worlds and players as
objects).

---

## F3 — public Server facade, real objects — DONE

What was done:

- Core classes marked CS_API (exported from the hidden-visibility SDK):
  `PluginManager`, `event::EventManager`, `event::HandlerList`,
  `event::Event` (custom event subclasses need the vtable/typeinfo),
  `scheduler::ServerScheduler`, `CommandMap`, `Command`, `world::
  World`, `Player`, `entity::Entity`. The launcher boundary was
  already exported in F1.
- New public header `include/cursestone/Server.h`: the `cs::Server`
  facade — getPluginManager/getScheduler/getCommandMap/
  getEventManager plus worlds and players as REAL objects
  (getDefaultWorld/getWorlds/getWorld returning `World*`,
  getPlayer/getOnlinePlayers returning `Player*`), loadWorld/
  unloadWorld, broadcast, dispatchCommand (as console), motd/
  maxPlayers/tps/mspt/currentTick. Implemented in
  `src/plugin/api/ServerApi.cpp` as one-delegation-per-method over the
  real `cursestone::Server` singleton — nothing cached, nothing
  string-keyed.
- `cs::Plugin::getServer()` now returns the facade (`cs::Server*`);
  SdkPlugin injects one shared, stateless facade instance.
- Design contract (documented in the facade header): the facade hands
  out real core objects; a plugin wanting deeper access includes the
  real class header (supported "no limits" path) — the test plugin
  does exactly that for `World::name()`.
- Test plugin TestBase extended: logs the default world NAME via the
  real `World*`, world count, TPS and tick through the facade.

Tests run:

- `ctest -R plugin_api` → Passed (100%): now also asserts
  `f3: defaultWorld=world worlds=1` and `f3: tps=20` — proof the
  facade resolves real objects, not strings.
- Regression: the 4 pre-existing plugins still load (0 errors on boot).

Decisions:

- Facade over the singleton instead of exposing `cursestone::Server*`
  directly from getServer(): the facade is the documented, stable
  entry; the real Server remains reachable through the same exported
  surface for plugin authors who include src/Server.h.
- getOnlinePlayers() uses the thread-safe playersSnapshot() (a hook is
  not guaranteed to sit on the fast path).

Risks / notes:

- Exporting Player/World widens the ABI surface: their headers now
  effectively public (already true for in-tree builds).

What is next: F4 — event registration with priority + ignoreCancelled,
plugin-defined custom events, and the missing event families (entity,
chunk, weather, blocks, inventory, plugin lifecycle).

---

## F4 — events: priority, ignoreCancelled, custom events, missing families — DONE

What was done:

- New event families under src/event/ (23 event classes):
  - entity: EntitySpawnEvent, EntityDespawnEvent, EntityTeleportEvent,
    EntityExplosionEvent, EntityEffectEvent, EntityRegainHealthEvent,
    ProjectileLaunchEvent, ProjectileHitEvent.
  - world: ChunkLoadEvent, ChunkUnloadEvent, ChunkPopulateEvent,
    WeatherChangeEvent.
  - block: BlockSpreadEvent, BlockGrowEvent, BlockBurnEvent,
    BlockFormEvent, LeavesDecayEvent.
  - inventory: InventoryPickupItemEvent, InventoryTransactionEvent,
    FurnaceBurnEvent, FurnaceSmeltEvent.
  - plugin: PluginEnableEvent, PluginDisableEvent.
- Live fire points wired in the engine (cancellable events checked
  BEFORE the mechanic applies): World::spawnMob ("plugin" source),
  World::moveMob, World::removeMob (+ death sweep "death" cause,
  evictMobsForChunk "chunk" cause), the arrow hit damage point,
  World::setWeather, World::onChunkAdded (ChunkLoadEvent),
  the chunk-eviction sweep (ChunkUnloadEvent), ChunkManager populate
  completion (ChunkPopulateEvent, worker thread), Explosion::explode,
  Living::heal (cause "regen"/"potion"/"custom") and
  Living::addEffect, Player::releaseBow (ProjectileLaunchEvent),
  LiquidFlow::trySpreadTo (BlockSpreadEvent), TileFurnace ignite/smelt,
  the player pickup loop and the CONTAINER_SET_SLOT transaction path,
  PluginManager enable/disable.
- No live mechanic exists yet for crop growth, fire spread (deliberately
  disabled in this build), leaves decay and block formation: those four
  event classes ship documented as plugin-fireable custom events until
  the core grows the mechanics (honest wiring, no fake points).
- cs:: plugins use the real EventManager through the F3 facade:
  getServer()->getEventManager()->listen<T>(owner, fn, priority,
  ignoreCancelled) — priority LOWEST..MONITOR and ignoreCancelled are
  the existing core semantics, now reachable from plugins. SdkPlugin
  removes every listener owned by its plugin object on disable.
- Custom events: a plugin subclasses the exported event::Event (and
  Cancellable when needed) and calls/listens through the same bus —
  proven by the test plugin.

Tests run:

- `ctest -R plugin_api` → Passed (100%): new TestEvents plugin drives a
  priority ladder (LOWEST -> HIGH -> MONITOR sees 1 -> 1 -> 11),
  an ignoreCancelled probe (cancelling LOWEST keeps the HIGH listener
  silent), a plugin-defined custom event pair, and observes TestDep's
  PluginEnableEvent (TestEvents declares loadBefore TestDep).
- Regression: 4 pre-existing plugins load, 0 errors.

Decisions:

- EntitySpawnEvent/EntityDespawnEvent carry the world NAME (worlds are
  string-keyed in this engine; ids do not survive restarts).
- EntityTeleportEvent fires on moveMob: standing mobs have no
  self-driven movement, so every reposition IS the teleport moment.
- Inventory events now take the shared_ptr<Inventory> the base always
  required (style parity with the existing InventoryEvent family).

Risks / notes:

- ChunkPopulateEvent fires from generation workers; the event bus is
  documented thread-safe (dispatch snapshots under the lock).

What is next: F5 — registries with register() from plugins (commands,
entity types, items, blocks, recipes, generators, effects) consulted by
the core instead of fixed lists.
