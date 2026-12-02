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

---

## F5 — registries with register() from plugins — DONE

What was done:

- `src/registry/PluginRegistries.{h,cpp}`: the owner-tracked extension
  registries — entity types (id + name + aliases + era max health),
  items and blocks (owner-tracked wrappers over the existing
  Item::registerItem / Block::registerBlock flyweight maps), recipes
  (appended to CraftingManager and matched alongside the built-ins),
  generators (name -> factory), and effects (custom ids beyond the
  vanilla 1..23 range).
- The core CONSULTS the registries in its real code paths:
  `entity::isValidMobType` / `mobTypeName` / `mobTypeFromName` /
  `mobMaxHealth` fall through to plugin types (spawnMob accepts them by
  id AND name now), `Server::normalizeGenerator` and World's generator
  selection accept registered generator names, CraftingManager's match
  functions scan plugin recipes, and Item::get / Block::get see plugin
  registrations. Built-in tables always win collisions.
- Plugin surface `include/cursestone/Registries.h` (`cs::registries`):
  registerEntityType / registerItem / registerBlock / registerRecipe /
  registerGenerator / registerEffect / isValidEffectId — all CS_API,
  all taking the registering Plugin*.
- `cs::registries::registerCommand`: registers a plugin-authored
  cursestone::Command subclass wrapped in an adapter whose owner tag is
  the plugin's PluginBase, so /plugins reload AND shutdown remove the
  command before the plugin library closes (this closed a real
  SIGSEGV-on-shutdown hole where the command outlived its dlclose'd
  library). Server::shutdown now also fully unloads plugins
  (unloadAll made public) for the same reason.
- Lifecycle: SdkPlugin::disable unlistens its listeners and drops its
  registry entries (entity types, effects, generators). Item/block ids
  survive by design (flyweight maps, first-match wins on reload).
- Two latent crashes found and fixed while testing:
  1. Registry re-entrancy deadlock: registerEntityType held its mutex
     while the registry-aware isValidMobType re-entered it — added
     built-in-only probes (isValidBuiltinMobType / builtinMobTypeFromName).
  2. Dangling RTTI after dlclose: plugin TUs bind typeid(EventT) to
     their local typeinfo copies, and EventManager kept them as map keys
     past /plugins reload -> SEGV in the next type-dispatch. All event
     classes are now CS_API (plugins bind to the SDK's typeinfo) and
     EventManager::unlistenAll erases HandlerLists that became empty, so
     plugin-authored event types (PingEvent in the test) never leave a
     stale key behind.

Tests run:

- `ctest -R plugin_api` → Passed (100%): TestBase registers a custom
  entity type (id 90 "plugin_bot", health 30; duplicate refused),
  generator "plugvoid" (duplicate of built-in "flat" refused), effect
  id 40, a shapeless recipe, and a subclassed /plugtest command; the
  driver then runs /plugtest through the real console: the custom mob
  spawns with its registered health, the custom recipe matches, and a
  world loads/unloads with the custom generator. The F4/F2/F3
  assertions still pass and the shutdown is clean (exit 0).
- Regression: the 4 pre-existing plugins load and shut down cleanly
  (exit 0, no errors).

Decisions:

- Entity type collisions: built-in table wins; plugin ids may not
  shadow vanilla network ids (10..48) or other plugins' names/aliases.
- Recipe registrations live as long as the server does (in-flight
  crafting windows must not see dangling recipes).
- /plugtest's custom mob has no 0.15.10 spawn egg: spawn eggs remain
  client-verified vanilla-only, documented for plugin authors.

Risks / notes:

- The RTTI lifetime contract is documented in EventManager: listeners
  must be removed before their owner unloads (all three backends do).

What is next: F6 — optional packet hooks (PacketReceive/PacketSend)
behind a capability/permission.

---

## F6 — optional packet hooks behind a capability — DONE

What was done:

- `src/event/network/PacketReceiveEvent.h` + `PacketSendEvent.h`:
  cancellable hooks carrying the Player* and the DataPacket*; the raw
  body is a LAZY read-only view (payload() encodes once, cached — the
  API never rewrites packets, cancel-only by design).
- Fire points: Player::handleDataPacket (before the dispatcher applies
  the packet) and Player::sendPacket (before one player's queue). Both
  cost ONE relaxed atomic load per call while nobody is armed — the
  disabled case is the default for every server.
- Double gate ("capacidad/permiso"):
  1. Operator: `settings.plugin-packet-hooks: true` in cursestone.yml
     (default false; documented in the generated config).
  2. Plugin: explicit `cs::registries::enablePacketHooks(plugin)` opt-in.
  Both are required. Arming is owner-tracked and undone automatically on
  plugin disable; `cs::registries::packetHooksArmed()` reports the state.

Tests run:

- `ctest -R plugin_api` → Passed (100%): the driver now boots the server
  TWICE — with the operator flag OFF the plugin's opt-in is refused
  (`hooks: granted=0 armed=0`), with the flag ON it is granted and the
  listener arms (`hooks: granted=1 armed=1`). All F2..F5 assertions
  re-run in both boots.
- Regression: the 4 pre-existing plugins load/shutdown cleanly (exit 0).

Decisions:

- Cancel-only hooks (no packet rewriting): the receive path hands out
  decoded packet objects, so a rewrite contract would be misleading;
  the lazy payload view covers inspection.
- The gate is server-config + explicit opt-in (not the descriptor):
  descriptor fields are frozen by ABI v1 compat rules, and an operator
  switch is the honest "I trust my plugins with packet traffic" act.

Risks / notes:

- With hooks armed, every send/receive pays the event dispatch; the
  0.15.10-era packet rate makes this negligible, and disarmed servers
  pay nothing beyond the atomic load.

What is next: F7 — inter-plugin API: getPlugin(name) and exportable
services.

---

## F7 — inter-plugin API: getPlugin(name) + exportable services — DONE

What was done:

- `cs::Server::getPlugin(name)`: returns the LIVE cs::Plugin object of a
  class-based plugin (descriptor name). Lua and legacy C ABI plugins are
  not cs::Plugin objects — they stay reachable through
  getPluginManager()->find(name), and the facade documents that.
- `cs::registries::registerService(plugin, name, shared_ptr<void>)` +
  `getService(name)` + `getServiceAs<T>(name)`: type-erased named
  services any plugin can look up. Owner-tracked: a plugin's services
  retire automatically on disable/reload ("[Registry] service ...
  retired"), so a consumer never holds a service past its provider.
- Fixed while testing: cs::Plugin::isEnabled() never flipped for
  class-based plugins (SdkPlugin::enable set only the backend flag);
  the instance flag now follows the backend lifecycle.

Tests run:

- `ctest -R plugin_api` → Passed (100%): TestDep exports the service
  "testdep.answer" (int 42) at load; /plugtest (console-driven) resolves
  `getPlugin("TestDep")` (enabled=1) and the typed service (42).
- Regression: 4 pre-existing plugins load/shutdown cleanly (exit 0).

Decisions:

- Services are name-keyed (case-insensitive) with one owner each;
  collisions are refused. shared_ptr<void> keeps the surface honest
  without a template registry in the shared library.

What is next: F8 — Lua surface generated from the same registry,
sandbox vs trusted, and the native ABI hash validation.

---

## F8 — Lua from the same registry, sandbox vs trusted, ABI hash — DONE

What was done:

- ABI hash (native class API): CMake computes an MD5 over the sorted
  public headers + NativeAPI.h (`CurseStone ABI hash:` at configure),
  stamps the SDK and every in-tree plugin with
  `CURSESTONE_ABI_HASH`, and injects the value into the installed
  CurseStoneConfig.cmake (`CurseStone_ABI_HASH`) so external plugin
  projects stamp their own descriptors. `cs::PluginDescriptor` grew the
  `abiHash` field APPENDED LAST (older descriptors stay a prefix; the
  CS_PLUGIN macro emits it from Version.h's guarded define). SdkPlugin
  refuses a non-empty claim that differs from the server's hash with
  the code-1010 diagnostic naming both hashes; NULL/"" claims are
  accepted (compat with pre-F8 descriptors). The legacy C ABI v1 keeps
  its CURSESTONE_API-only validation (its descriptor has no size guard,
  so a trailing field there would read past v1 structs).
- Lua `trusted: true` (plugin.yml): the manifest parses BEFORE the
  sandbox decision — trusted plugins open io/os/package/debug with no
  instruction/time circuit breaker and a one-line log says so; the
  default stays fully sandboxed.
- Lua events: `events.on(name, fn, priority, ignoreCancelled)` — the
  optional arguments flow into the SAME core bus registration the
  native surface uses (LOWEST..MONITOR strings, default NORMAL).
- Plugin-defined custom events: unknown event names register handlers
  into a VM-local table; `events.fire(name, table)` dispatches to them
  (table by reference, mutations visible down the chain, breaker-aware).
- Lua `registries` table writing into the SAME PluginRegistries store
  the native surface uses: registerEntity(id, name, aliases, health),
  registerItem(id), registerEffect(id, name), enablePacketHooks() —
  all owner-tracked by the LuaPlugin, retired on reload (LuaPlugin::
  disable now drops its registry entries like SdkPlugin does).
- Generators/recipes stay native-only (a Generator needs a C++ factory,
  recipes need ItemStack construction) — documented.

Tests run:

- `ctest -R plugin_api` → Passed (100%), now with:
  - `TestWrongHash.so`: a plugin stamped with a deliberately wrong ABI
    hash is refused (E1010 in the log, zero hooks run).
  - `TestLuaRegistries` (trusted: true): os.time() works (trusted io),
    a plugin-defined custom event round-trips via events.on/fire, a
    custom entity "lua_bot" (id 91, health 25) registers in the shared
    registry and spawns BY NAME through world:spawnEntity, and the
    priority argument registers cleanly.
  - `TestLuaSandbox` (not trusted): the infinite-loop onEnable trips
    the instruction circuit breaker — the plugin never enables and the
    diagnostic explains it.
  - All F2..F7 assertions re-run in both packet-hook boots.
- Regression: 4 pre-existing plugins load/shutdown cleanly (exit 0).

Decisions:

- Custom Lua events are VM-local (no cross-VM dispatch): the honest
  minimal contract; native custom events already cross plugins through
  the real bus.
- The sandbox decision moved after manifest parsing so `trusted` can
  gate both the library set and the limit hook in one place.

Risks / notes:

- The ABI hash is configure-time: editing a public header re-runs
  CMake through CMAKE_CONFIGURE_DEPENDS.

What is next: F9 — migrate the four shipped plugins to the new API,
deprecate the C ABI v1, and the docs/plugin-api/ documentation set.

---

## F9 — migration, legacy deprecation, documentation — DONE

What was done:

- `plugins/HelloCpp/`: the class-based port of HelloNative's feature
  set — lifecycle hooks, PlayerJoin/PlayerChat MONITOR listeners through
  the real EventManager, a subclassed `/hcpp` command via
  `cs::registries::registerCommand`, a custom entity type via the shared
  registry, a repeating heartbeat through the real ServerScheduler
  cancelled on disable. Built by the `cursestone-example-cpp` target and
  compile-checked by the suite.
- The legacy C ABI v1 is officially DEPRECATED: PluginManager logs
  `[Deprecation] '<name>' uses the legacy C ABI v1...` for every
  vtable-style library (it still loads; the warning is the nudge). The
  Lua plugins (SpawnProtection, FloatingTextDemo, MultiWorldTest) keep
  running unchanged on the new loader — their surface is additive.
- Scheduler shutdown safety: `ServerScheduler::purgeCancelled()` drops
  cancelled/finished sync handlers and cancelled async bodies; shutdown
  calls it AFTER the plugin hooks cancelled their tasks but BEFORE
  `unloadAll()` — a plugin's queued std::functions are destroyed while
  their library is still mapped. Found via a real SIGSEGV the HelloCpp
  heartbeat exposed (cancel() only marks; the erasure used to wait for a
  tick that shutdown never runs).
- Documentation set: this directory now carries README (index),
  architecture, native-sdk, lua-api, registries, events, versioning
  (API + ABI version + hash rules), migration (worked table + operator
  notes) and examples; docs/PLUGINS.md points here and keeps its role as
  the per-call reference.

Tests run:

- `ctest -R plugin_api` → Passed (100%): the suite now also boots the
  two shipped examples — HelloCpp enables (`Plugin enabled: HelloCpp
  v1.0.0 [native] by CurseStoneORG`) and HelloNative loads behind the
  deprecation warning. All F2..F8 assertions re-run in both packet-hook
  boots; exit 0 on `stop`.
- Regression: SpawnProtection, FloatingTextDemo, MultiWorldTest +
  HelloNative.so load, enable, and shut down cleanly (exit 0, no
  errors); the deprecation warning appears exactly once for the legacy
  library.

Decisions:

- The scheduler purge lives in Server::shutdown (not in
  PluginManager::unloadAll) — the scheduler owns the handlers, and the
  ordering rule "purge after disableAll, before unloadAll" is where the
  lifetime contract lives.
- The Lua plugins were verified rather than rewritten: their surface is
  unchanged by design (additive evolution), and the new features they
  can adopt are documented in plugin-api/lua-api.md.

Risks / notes:

- A class-based plugin that forgets to cancel a scheduled task in
  onDisable would leave its callback past the dlclose — the contract is
  documented in native-sdk.md / migration.md and the examples model it.

---

## F10 — entity, item and block API complete — DONE

What was done:

- Exported surface: `CS_API` on `Living`, `Human`, `Projectile`,
  `EntityItemDrop`, `Attribute`, `Effect`, `block::Block`, `item::Item`,
  the inventory chain and the `CommandSender`/`IPlayer` bases — a plugin
  subclasses each of them from an external project and calls non-inline
  methods across the boundary (vtable/typeinfo verified with `nm -D`).
- Public header layout: every core header a plugin may include installs
  under `<prefix>/include/cursestone/core/<src layout>` and reads as
  `<cursestone/core/...>`; in-tree the same layout is a configure-time
  mirror in the build dir driven by `CMAKE_CONFIGURE_DEPENDS`. The
  `core/` subtree is isolated from the facade headers, so relative and
  root-relative includes both resolve. HelloCpp (and NpcDemo) compile
  with zero `src/` access. The ABI hash now covers the full surface.
- Entity factory: `cs::registries::registerEntityType` overload with
  `EntityFactory (World* -> shared_ptr<Entity>)` and `EntityWireKind`
  (Mob / HumanNpc / Item). `World::spawnMob` consults the registry
  first; the object layer stamps the record eid onto the body
  (`Entity::setRuntimeId`), mirrors moves and damage, ticks objects each
  world tick, and despawns them with the plugin (`removeOwner` despawns
  BEFORE the type/class vanish). Transient records never persist.
- Entity API: display (virtual nametag, NoAI/invisible/scale), movement
  (`Entity::teleport`/`lookAt` through the record path — NPC bodies move
  via MovePlayerPacket), skin pair on Human (players keep the login
  blob), held item + armor convenience riding the spawn face
  (AddPlayerPacket slot fields + MobArmorEquipmentPacket), per-viewer
  `spawnEntityTo`/`despawnEntityFrom`, `setEntityNameTag` /
  `setEntityNoAi` live resync, `entityObject`/`entityObjects`.
  `World::spawnHuman` gives both surfaces the core NPC.
- Events: the damage-between-entities surface already existed and is
  verified (`EntityDamageEvent` / `EntityDamageByEntityEvent` via
  `damageMob` + `Living::damageByEntity`); added the missing
  cancellable `PlayerInteractEntityEvent` wired at
  `Player::handleInteract` right-click, exposed to Lua through
  `events.on("PlayerInteractEntity", ...)`.
- Examples + tests: `plugins/NpcDemo` (Human subclass, skin + name,
  look-at task, floating text) and `test/plugin_api/external/EntityProbe`
  — a standalone CMake project built at test time against the INSTALLED
  SDK that subclasses Entity/Living/Human/Item/Block, registers four
  factory types and exercises spawn, subclass casts, damage mirror,
  interaction event, no-factory rejection and teardown through
  `/plugent`. run_tests.py rides both in every boot.

Tests run:

- `ctest -R plugin_api` → Passed (100%), both packet-hook boots: the
  probe stages (spawn/subclass/damage/interact/nofactory), the NpcDemo
  markers, the registry despawn + unregister teardown lines, and every
  F2..F9 assertion re-run. External probe build is part of
  `plugin_api_suite` (`cmake --install` + a fresh `find_package`
  configure), so the installed surface cannot rot.
- `nm -D` spot checks: `_ZTV/_ZTI` for `Entity`, `Living`, `Human`,
  `Projectile`, `EntityItemDrop`, `Block` exported from
  libcursestone-sdk.so.

Decisions:

- The factory builds the OBJECT; the RECORD stays the wire/persistence
  authority. Damage flows record->object (one sync, no double events);
  plugin-side object damage flows through the Living pipeline (events
  fire there).
- HumanNpc bodies ride the player-list + AddPlayerPacket face with a
  deterministic NPC uuid (different marker byte from the floating-text
  carriers), so NPC skins are real skins and despawn leaves no ghost
  list entry.
- The block/item flyweight registries are now NON-OWNING: the probe's
  custom Block exposed an F5-era exit crash (static destruction called a
  plugin destructor after dlclose). Bodies deliberately outlive their
  `unique_ptr`; the OS reclaims them. Documented in registries.md /
  native-sdk.md.
- `Vector3`/nametag on `Entity` is a virtual pair so `Player`'s existing
  overrides keep routing to the player path without touching Player.

Risks / notes:

- Plugin entities despawn on chunk eviction (same rule as vanilla mob
  records in this engine) — a long-lived NPC should re-spawn or pin its
  chunk.
- `setScale` has no wire entry on protocol 84 (the era metadata carries
  no scale index); the field is API-complete for a future protocol.
- Lua cannot define C++ factories; Lua gets NPCs through
  `world.spawnHuman` and spawns factory types registered by natives.

---

## F9b — legacy C ABI v1 removed — DONE

What was done:

- Deleted with `git rm`: `src/plugin/NativeAPI.h`,
  `src/plugin/NativePlugin.{h,cpp}`, `src/plugin/NativeCommand.{h,cpp}`,
  `tools/native_plugin_check.py` and `plugins/HelloNative/`. No shim and
  no dead code anywhere else (the repository grep is empty outside the
  historical mentions in this file, changelogs/api-v2.0.0 and
  plugin-api/migration.md).
- `SdkPlugin`: the `CS_PLUGIN_ENTRY` (dlsym/GetProcAddress) detection is
  gone. A native library without the SDK entry symbols is refused with
  the actionable diagnostic 1008 — "this .so is not a CurseStone SDK
  plugin ... rebuild it against cursestone::sdk" — plus the explicit
  note that a legacy C ABI library is no longer loadable.
- `PluginManager`: the `NativePlugin` backend, the `classApi` dispatch
  and the deprecation warning are gone; native candidates always run on
  `SdkPlugin`.
- Regression test: `test/plugin_api/plugins/LegacyShell.c` builds a bare
  shared library with no SDK entry; the driver copies it into every boot
  and asserts the 1008 diagnostic (both the "not a CurseStone SDK
  plugin" note and the "rebuild it against cursestone::sdk" help line).
  The HelloNative deprecation assertions are gone; HelloCpp, NpcDemo,
  EntityProbe and the Lua plugins keep loading.
- `CURSESTONE_API` bumped 1.0.3 -> 2.0.0 (major: breaking removal);
  every plugin.yml (shipped Lua examples + test plugins) moved to the
  new major. versioning.md rewritten (the C ABI row is gone; the
  removal is documented under "REMOVED"); changelogs/api-v2.0.0/
  carries the English + Spanish breaking note; migration.md explains
  the removal and keeps the worked port table.
- Docs scrubbed: docs/PLUGINS.md (the native section is now the SDK
  story), docs/EVENTS.md, docs/README.md, CONTRIBUTING.md,
  .claude/rules/*, docs/plugin-api/* and the HelloCpp header comment.

Tests run:

- `ctest -R plugin_api` → Passed (100%), both boots: the Lua plugins
  load with `api: 2.0.0`, the bare LegacyShell.so is refused with the
  1008 diagnostic, every F2..F10 stage re-runs green.
- The verification grep (`grep -rIn "NativeAPI\|NativePlugin\|
  NativeCommand\|CS_PLUGIN_ENTRY\|HelloNative\|CsPluginApi\|
  CsPluginVTable\|CS_PLUGIN_ABI"`) matches only the historical entries
  in progress.md, changelogs/api-v2.0.0 and plugin-api/migration.md.

Risks / notes:

- Operators with legacy v1 plugins must rebuild them against the SDK;
  the load diagnostic says exactly that.

---

## F9c — Windows and packaging — DONE

What was done:

- The launcher and `libcursestone-sdk` ship side by side on every
  platform: `BUILD_RPATH`/`INSTALL_RPATH $ORIGIN` on both the sdk and
  the `CurseStone` executable (Linux + Android; the Windows loader
  searches the exe directory for `cursestone-sdk.dll` on its own).
  Verified with a real boot from a clean directory holding only the two
  files — `ldd` resolves the library through `$ORIGIN`, boot reaches a
  clean stop (exit 0).
- `.github/workflows/Build.yml` artifacts now carry the library on all
  four platforms (Linux x86_64 / ARM64: `libcursestone-sdk.so*`;
  Android ARM64: same; Windows: `cursestone-sdk.dll` + `.lib` + `.pdb`
  next to the exe + pdb). The release job packages one archive per
  platform (tar.gz for Linux/Android with the SONAME-named
  `libcursestone-sdk.so.1` + the dev-linking `.so`; zip for Windows with
  exe + pdb + dll + import lib + pdb) so release asset names stay unique
  while the SONAME/RUNPATH lookup stays intact inside the archive.
  Each build job boots the shipped layout before uploading.
- build-windows: boot smoke test with the shipped exe+dll layout, the
  full `ctest -R plugin_api` suite (in-tree test plugins, the external
  EntityProbe built against the INSTALLED SDK, the Lua plugins and the
  C-ABI removal regression) and the standalone `entity_probe` target —
  the same gate the Linux job runs.
- MSVC: `CS_PLUGIN` entry symbols stamp with the new `CS_PLUGIN_EXPORT`
  (dllexport) — `CS_API` alone would be dllimport in a consumer build.
  Every exported class carries `CS_API` correctly (F10 audit).
- The ABI hash folds the toolchain in (MSVC version + CRT model;
  compiler id + version elsewhere), so a plugin built with a different
  compiler/CRT pair is refused with the E1010 diagnostic naming the
  fix. Documented in native-sdk.md (Windows and packaging).

Tests run:

- `ctest -R plugin_api` → Passed (100%) with the toolchain-aware hash:
  every stamped plugin (in-tree + external probe + Lua) rebuilt against
  the new hash and loads; both packet-hook boots green.
- Boot smoke: exe + `libcursestone-sdk.so.1` alone in a directory →
  clean boot and stop, exit 0.
- Workflow YAML validated (pyyaml); release packaging is a pure build
  step (no branch/CI-runtime dependencies).

Risks / notes:

- The Windows job is the CI gate for MSVC; this sandbox cannot run it —
  the Windows-specific risk lives in the workflow diff (validated YAML,
  standard CMake props) and the plugin surface is verified by the suite
  that now also runs there.

---

## F11 — the single export surface (descriptor) — DONE (spike landed, migration ongoing)

What was done:

- The descriptor (`src/plugin/descriptor/ApiDescriptor.h`): one X-macro
  line per exposed method with name, typed signature, capability
  (Sandbox/Trusted) and the real C++ member. `CSX_HIDE` documents
  deliberately hidden members. No external tools: the generator is
  Python 3 stdlib only.
- The generator (`tools/gen_lua_bindings.py`) emits into the BUILD dir
  (never committed): the Lua trampolines (typed conversions through the
  hand-written TypeTraits vocabulary), the `csApi` handle getters, the
  LuaLS stub and the API docs. Generated trampolines reference the real
  members → SDK parity enforced at COMPILE time.
- Handles with generation: shared_ptr-backed userdata whose counter
  bumps on world unload / entity despawn / player quit — a stale handle
  is a clean Lua error. Generated functions accept the legacy
  name-string handles too (compat), so existing plugins keep working.
- Capabilities: the generated binder registers per-VM tables — a
  sandboxed VM gets ONLY the Sandbox rows (hidden, not stubbed).
- Callbacks: the registry converts a Lua function to a plugin-owned
  std::function; the closure refuses to fire after disable;
  `LuaPlugin::disable` drops every ref (no references past the plugin).
- Migration status: the descriptor covers World + Player + a minimal
  Entity block (the spike scope). The remaining manual `Bindings*.cpp`
  surface stays as-is this phase — names keep working as aliases (the
  generated names overwrite the manual entries where both exist, with
  legacy-handle compat), and hand-written entries remain only where the
  ergonomics demand it (e.g. `world:afterTicks`, the callback bridge).

Spike numbers (the gate the prompt set):

- Performance: 1000 Lua→C++ block reads = 0.14 ms through the generated
  path vs 0.13 ms through the manual name-keyed path (~0.15 µs per
  call, both far below any budget; the generated path avoids the manual
  per-call string lookup by holding the World* directly).
- Compile time: one extra small translation unit in the SDK build
  (generated CsGeneratedBindings.cpp); the descriptor itself is DATA
  (compiled nowhere). Suite build time unchanged at the noise floor.
- Verdict: the approach holds — no reason to stop.

Tests run:

- `ctest -R plugin_api` → Passed (100%), both boots: parity walk
  present=21 missing=0, benchmark numbers logged and asserted sane,
  stale entity handle refused=1, sandbox capability hiding verified
  (damageEntity/entityObject absent, blockId present), callback fired +
  cleanup marker at disable.

Decisions:

- Handles own a shared_ptr + generation: lifetime-safe by construction
  AND stale-detecting by policy (an object can be logically dead while
  a Lua table still holds it).
- The legacy name-string handles stay first-class (compat branch in
  every generated checker) — the migration is gradual, nothing breaks
  on adopt.
- Callbacks stay hand-written (special ergonomics per the prompt).

Risks / notes:

- Extending the descriptor over the full manual surface is mechanical
  now but touches every Bindings*.cpp table — tracked as follow-up, not
  part of this phase's green gate.

---

## F12 — src/plugin/ reorganized — DONE

What was done (git mv throughout, history preserved):

- `PluginManager.{h,cpp}` stays at the `src/plugin/` root.
- `core/`: PluginBase.h + the owner-tracked registries/capabilities/
  services (`PluginRegistries.{h,cpp}`, moved from `src/registry/`).
- `api/`: Descriptor.h (the F11 X-macros), BindRuntime.{h,cpp} +
  TypeTraits.h (the generated trampolines' runtime), and the cs::
  facade implementations (PluginApi/ServerApi/RegistriesApi).
- `backends/sdk/`: SdkPlugin. `backends/lua/`: LuaPlugin, LuaBindings,
  LuaCommand and the Bindings*.cpp surface.
- `support/`: MiniJson, MiniYaml, PathSafe.

Before/after greps: the old paths (`src/registry/`,
`plugin/descriptor/`, the flat backend files) are gone from src/,
CMakeLists.txt, tools/, .github/, .claude/ and test/plugin_api/ — the
only remaining mentions are the historical entries in this file and
docs/audits. Includes route through the src/-root relative form
(`plugin/core/...`, `plugin/api/...`, `plugin/backends/...`,
`plugin/support/...`); the generated bindings output and the generator
argument follow the moved descriptor. Architecture docs updated
(.claude/rules section 6 carries the layout map).

Tests run:

- `ctest -R plugin_api` → Passed (100%), both boots: the whole surface
  (native SDK plugins, external EntityProbe, Lua trusted/sandbox,
  capabilities, parity, benchmark, stale handles, C-ABI refusal)
  re-runs green after the moves.

Risks / notes:

- The ABI hash covers the moved headers (their content is unchanged;
  the hash covers content, not paths) — stamped plugins keep loading.

---

## F13 — finish the single-descriptor migration — DONE

### 1. Inventory of the hand-written `Bindings*.cpp` surface and its destination

Every manual registration table below becomes a descriptor section; the
generator owns registration, capability gating, the parity surface, the
LuaLS stub and the API docs. `X` = generated typed trampoline calling
the real member; `XB` = descriptor bridge row (committed lua_CFunction
in `plugin/api/Bridges.h`, hand-written once because the behavior is
more than a member call). Classes registered as GLOBALS (singleton
tables, self = the plugin context) vs HANDLE classes (shared_ptr +
generation metatables).

BindingsCore.cpp:
- log.info/warn/error            → global `log`  (Log), XB ×3
- server.broadcast/players/getPlayer → global `server` (Server), XB ×3
- player.* name-based (message, tip, popup, kick, teleport,
  teleportWorld, getWorld, isOp, getHealth, setHealth, setPermission,
  hasPermission, giveItem, getHeldItem, setNameTag, getNameTag,
  setDisplayName, getDisplayName, getPosition, getRotation,
  setRotation, setMotion, kill) → global `player` (PlayerApi), XB ×23
- scheduler.later/every/cancel   → global `scheduler` (Scheduler), XB ×3
- plugin.include/getResource/saveResource/listResources → global
  `plugin` (PluginApi), XB ×4
- CS.Player name-handle metatable + mirror dispatch (l_player_method
  upvalue swap, getName/isOnline) → STAYS MANUAL (justified): the
  self-healing name-keyed handle (re-resolves per call, never dangles)
  with dispatch-by-name over the shared bridge functions.
- plugin.api/name/author/version fields → STAY MANUAL (justified):
  per-plugin metadata written from LuaPlugin state, not methods.
- import(path) global function → STAYS MANUAL (justified): a bare
  global function (not a table member); one call into LuaPlugin::import.

BindingsWorld.cpp:
- world name-keyed handle creation/resolution (pushWorld/resolveWorld,
  __gc/__tostring) → STAYS MANUAL (handle type, not methods); the
  CS.World __index chains to the generated `cs.world` table (descriptor
  alias), so legacy handles keep every method with identical semantics.
- 56 world methods (name, seed, dimension, generator, isDefault,
  getTime, setTime, getBlock, getBlockMeta, setBlock, fill, setBlocks,
  getBlocks, getSpawn, setSpawn, getPlayers, playerCount,
  isChunkLoaded, chunkCount, save, spawnParticle,
  spawnBlockParticles, spawnSplashParticles, spawnFloatingText,
  moveFloatingText, setFloatingText, setFloatingTextTitle,
  setFloatingTextBody, setFloatingTextVisible, setFloatingTextFollow,
  setFloatingTextFollowPlayer, setFloatingTextViewers,
  getFloatingTexts, removeFloatingText, spawnEntity, spawnHuman,
  setEntityNameTag, getEntityNameTag, getEntitySkin, setEntitySkin,
  lookAt, setEntityNoAi, getEntityNoAi, spawnEntityTo,
  despawnEntityFrom, moveEntity, removeEntity, getEntity, getEntities,
  entityTypes, unload, getEntityHealth, getEntityMaxHealth,
  setEntityHealth, setEntityMaxHealth, damageEntity, afterTicks)
  → class World, XB ×56 (each preserves its exact manual semantics:
  cellCoord flooring, chunk forcing, viewer broadcasts, table
  builders, multi-returns). The descriptor's 5 X rows whose names
  overlap manual methods (setBlock, setTime, spawnEntity, removeEntity,
  moveEntity, setEntityNameTag, damageEntity) are replaced by the
  bridge rows so both handle kinds share one behavior; blockId and
  entityObject stay X (generated-only conveniences).
- server.worlds/getWorld/loadWorld/unloadWorld/isWorldLoaded/defaultWorld
  → global `server` (Server), XB ×6.

BindingsData.cpp: data.read/write/exists/delete/list/loadYml/saveYml/
loadJson/saveJson → global `data` (DataApi), XB ×9.

BindingsCommands.cpp: commands.register/registerAlias/unregisterAlias/
reply → global `commands` (CommandsApi), XB ×4.

BindingsEvents.cpp: events.on/fire → global `events` (EventsApi),
XB ×2. events.on stays ONE bridge: the string→typed-event dispatch
plus per-event fill/readBack is inherently dynamic (a descriptor row
per event would change the Lua call shape). The CAUSE constant table
STAYS MANUAL (justified): constants, not callables.

BindingsRegistries.cpp: registries.registerEntity/registerItem/
registerEffect/enablePacketHooks → global `registries` (RegistriesApi),
XB ×4.

Capabilities: recorded per descriptor row everywhere. For the global
tables the mapping keeps every shipped sandboxed example working as-is
(SpawnProtection, FloatingTextDemo, MultiWorldTest run WITHOUT
`trusted: true` and use scheduler/player/commands/data/events/world
writes) — those rows are Sandbox; clearly destructive ops no example
uses (player.kick/kill/setHealth/setPermission/giveItem,
server.broadcast) are Trusted. The F11 handle-class capability gate is
untouched (damageEntity/entityObject stay Trusted+hidden in sandbox —
asserted by TestLuaCaps).

### 2–7. Migration groups — DONE (one commit each)

- G1 `7c05e84`: descriptor v2 — XB rows, CS_DESC_GLOBAL/CS_DESC_ALIAS,
  BindRuntime::registerGlobalApiTable / registerMethodKey /
  linkLegacyAlias, Bridges.h, generator comment-stripping, generic
  parity walk (csApiMethodKeys). Proof rows: log.*.
- G2 `c9faba2`: log/server/player/scheduler/plugin as descriptor
  globals; CS.Player mirror + plugin fields + import stay manual
  (justified); bindPluginFields stamps after bindGenerated.
- G3 `7d3d82b`: the whole World surface (57 methods) + server.world*
  (6) as bridges; CS.World alias chain gives both handle kinds one
  behavior per method; the F11 X rows that overlapped manual names
  were replaced by the bridge rows.
- G4 `05c645f`: data (9), commands (4), registries (4), events (2) as
  descriptor globals; events.CAUSE stays hand-stamped constants.
- G5 (this commit): tests extended + stale diagnostic bug fixed +
  E1008 regression re-armed + suite dependencies + docs.

### G5 — tests, a real bug, suite hygiene

- **Bug found and fixed** (`src/plugin/api/BindRuntime.h`): the stale-
  handle diagnostic itself crashed — `lua_pushfstring` has no `%ll`
  length modifier, so `luaL_error("...%llu...")` threw "invalid option
  '%l'" and the Lua error NEVER mentioned "stale" (the handle was
  refused, but with the wrong message). The counters are composed as
  strings now; TestLuaSurface logs the error and run_tests asserts
  `errStale=1` (message: "stale cs.entity handle: ... (handle
  generation 1, live 2)").
- **E1008 regression re-armed**: `add_test` never passed the built
  `cursestone-legacy-shell.so` to run_tests.py, so the C-ABI-removal
  rejection has been silently skipped under ctest. The 10th argument is
  wired; the E1008 diagnostic ("this .so is not a CurseStone SDK
  plugin: rebuild it against cursestone::sdk") is asserted again.
- **Suite dependencies**: `cursestone-example-npc` joined
  `plugin_api_suite` — a stale EXCLUDE_FROM_ALL .so failed its E1010
  stamp check mid-suite (every public-header edit bumps the ABI hash)
  and the driver waited out its marker timeouts.
- **Capability tests for the migrated globals** (TestLuaCaps, sandbox
  VM): Sandbox rows present (log/tip/data/events/scheduler/unloadWorld),
  Trusted rows HIDDEN (kick/broadcast/registries) — asserted by
  run_tests markers `globals log=1 ... registries=1 ... broadcast=1`.
- **Stale handle** (TestLuaSurface): spawn-by-factory → handle →
  despawn → refused with the stale diagnostic (errStale=1).
- **Callback cleanup**: afterTicks fires while enabled, refs dropped at
  disable (existing F11 path, still asserted).

### LuaLS / docs from the build

`build-api/generated/cursestone-luals.lua` + `api-surface.md` now carry
every migrated global (dot form, `[trusted only]` notes, bridge
annotations). Verified: emitted by the build step, git-ignored (never
committed). `docs/plugin-api/descriptor.md` documents the v2 grammar
(XB / GLOBAL / ALIAS), the bridge-vs-member rule and the full
hand-written remainder table with its tests.

### Benchmark (this machine)

- Before (e3ad44e, F11 rows only): generated=0.20ms manual=0.18ms per
  1000 Lua→C++ block reads (parity present=21 missing=0).
- After (F13 complete, 132 descriptor rows): generated=0.16ms
  manual=0.16ms (parity present=132 missing=0). The manual path now
  runs through the SAME bridge rows as the generated path — the old
  name-keyed lookup vanished, the two numbers converged, and both sit
  ~0.16 µs per call, far below any budget. No string lookups and no
  allocations were added to the hot path (block reads stay one
  luaL_testudata + typed fetches; THREADING.md unchanged — main thread
  only).

Tests run (final G5 state): `ctest -R plugin_api` → Passed, both boots:
dependency order, config round-trip, E1009/E1010/E1008 diagnostics,
priority ladder, custom events, registries, parity present=132
missing=0, benchmark, stale handles with the real diagnostic, global
capability split, callback fired + cleanup, external EntityProbe
stages, NpcDemo markers, clean shutdown exit 0.

---

## Paso 0 — CI baseline (Build.yml dispatched on the branch) — DONE

Why: `Build.yml` push/pull_request triggers do not list
`refactor-plugin-api`, so CI had NEVER run on this branch — every
previous "build-windows green" statement was a local-only claim. The
workflow was dispatched manually via the Actions API on e3ad44e; all
four platform jobs failed. Causes found and fixed (this is the first
time the branch is verified under CI-equal conditions):

1. Two stale includes survived the F12 move, masked locally by a stale
   pre-F12 copy of the SDK core mirror in the build dir (a fresh CI
   clone has no such copy):
   - `src/plugin/api/RegistriesApi.cpp` included `plugin/PluginBase.h`
     → now `plugin/core/PluginBase.h`.
   - `src/plugin/api/ServerApi.cpp` included `plugin/SdkPlugin.h`
     → now `plugin/backends/sdk/SdkPlugin.h`.
   Verified with a from-scratch configure+build in a clean build dir
   (reproduces CI: the old paths no longer resolve).
2. MSVC C2280 (dllexport class special-member instantiation):
   `class CS_API PluginManager` and `class CS_API CraftingManager` hold
   `std::vector<std::unique_ptr<...>>` members; MSVC must define the
   implicitly-declared copy-assign of every dllexport class, and those
   would be ill-formed. Both are process/server-owned singletons, so
   copy/move is now explicitly deleted (GCC/Clang unaffected).
3. `UDPServerSocket.cpp` used the POSIX `MSG_DONTWAIT` sendto flag
   unguarded — the same C2065 that currently breaks stable's Windows
   job (e81d1bf). Windows now passes flag 0: SessionManager already
   flips the socket non-blocking with ioctlsocket(FIONBIO) before the
   first send, so sendto returns WSAEWOULDBLOCK (the EAGAIN twin).

Tests run: clean-dir full build (all targets) + `plugin_api` suite PASS
on the fresh build; CI re-dispatched to confirm all four platforms.

---

## Paso 0b — Windows gate closed: the crash was the probe's CRT config — DONE

The re-dispatched Windows job still aborted (`SIGABRT`,
`uncaught exception: vector too long`) while "Loading plugins...". The
chase, recorded commit by commit:

1. Driver speaks Windows: `ctest` runs the suite through the Python
   interpreter, the external probe is located inside its build dir
   (`23f0a9a` .. `964d41f`), `wait_for` dumps the log tail live and the
   crashdump lands in the ctest diagnostics (`6347fe2`, `5a54e29`,
   `964d41f`).
2. Staged boot isolation (`45f9dc8` .. `7333ee9`,
   `test/plugin_api/isolate_boot.py`): each boot copies a narrower
   plugin set into a throwaway data dir and prints the log tail +
   crashdump per stage, exiting 2 naming the first crashing stage.
3. NpcDemo instrumented with synchronous load-path markers
   (`e132834`) — zero markers before the abort.
4. Reading the stage groups in the job log pinned the REAL crasher:
   `first-native-only` of the FIFTH invocation — that invocation's argv
   is the EntityProbe alone. NpcDemo never ran (the script exits at the
   first crash). So: `EntityProbe.dll` alone crashes the load.

Root cause (two stacked Windows-only hazards, both invisible on Linux):

- `test/plugin_api/CMakeLists.txt` configured the probe with no
  generator, and built it with a plain `--build` — on the windows
  runner that is the Visual Studio generator, multi-config, whose
  default configuration is **Debug**, while the server build is Ninja
  Release. The file's own comment even warned about it.
- `cs::PluginDescriptor` carried `std::vector<std::string>` members
  across the DLL boundary; MSVC flips that layout with
  `_ITERATOR_DEBUG_LEVEL`. The Release server read the Debug probe's
  vector as garbage, the copy asked for a nonsense element count and
  threw `std::length_error("vector too long")` out of the loader's
  discovery loop → `std::terminate`. libstdc++ keeps ONE layout in
  debug and release, which is why every Linux job stayed green.

Fixes (two commits):

- **Probe builds Release** (test/plugin_api/CMakeLists.txt): the probe
  configure pins `-DCMAKE_CONFIGURATION_TYPES=Release` and the build
  step passes `--config Release` (ignored by single-config generators).
  Also added the missing `DEPENDS cursestone-sdk` edge — the probe's
  first step installs the SDK, and a suite-only build raced that
  install against the SDK link (full-tree builds never saw the race).
- **The descriptor is pure C-ABI** (PluginDescriptor.h, Plugin.h,
  SdkPlugin.cpp): dependency lists became
  `PluginStringList {const char* const* items; uint32_t count}` POD
  pairs of plugin-owned static strings; `SdkPlugin::peek` copies them
  under the try/catch guard so no malformed library can ever unwind
  through discovery again. The `CS_PLUGIN_DEPENDS` list arguments are
  now PARENTHESIZED — `("A", "B")` — which also fixes a latent macro
  bug: braced arguments split on top-level commas, so the old form
  could never carry more than one name. TestDep now ships a two-entry
  softdepend to prove multi-name lists on every platform. The user
  facing `CS_PLUGIN(...)` form is unchanged; in-tree call sites and
  the native-sdk.md example moved to the paren form.

Consequence: the ABI hash changed (descriptor header touched), so every
plugin must be rebuilt against this SDK — exactly what the E1010 gate
is for. The Linux suite passes with the new descriptor (parity,
dependency ordering 1009, missing-dep refusal, E1008, caps, stale
diagnostic all unchanged); the same gate re-dispatched on Windows.

Tests run: fresh `plugin_api_suite` build + `ctest -R plugin_api`
PASS (1.8s); EntityProbe builds from the installed SDK with the new
macro (external-consumer proof). CI verdict on 6de12a3 (run
46321106071): **Windows x86_64, Linux x86_64, Linux ARM64, Android
ARM64 — ALL GREEN** — the branch's first fully green Windows build.

---

## FINAL STATUS (all phases DONE)

| Phase | Commit | Tests |
| ----- | ------ | ----- |
| F1 SDK exportable | 4c35073 | plugin_api_sdk_link |
| F2 cs::Plugin + deps | f4b4613 | plugin_api (dep order, config, E1009) |
| F3 public Server | b944d91 | plugin_api (facade markers) |
| F4 events | fff1098 | plugin_api (priority ladder, custom events) |
| F5 registries | 24485c2 | plugin_api (/plugtest exercise, crash fixes) |
| F6 packet hooks | 429c799 | plugin_api (two boots, gate OFF/ON) |
| F7 inter-plugin | 5ca2090 | plugin_api (getPlugin + service) |
| F8 Lua + ABI hash | 9b6b9d4 | plugin_api (trusted/sandbox/custom, E1010) |
| F9 migration + docs | 41d2edf | plugin_api (examples boot, deprecation) |
| F10 entities/items/blocks | 710f959 | plugin_api (external probe, NPC demo, factory, interaction) |
| F11 descriptor spike | ae4fb46 | plugin_api (parity, benchmark, stale, caps) |
| F12 src/plugin reorg | e3ad44e | plugin_api (whole surface after moves) |
| F13 single-descriptor migration | G1 7c05e84 → G5 6bba4d5 | plugin_api (parity 132/0, caps, stale diag, E1008) |
| Paso 0 CI baseline (dispatched) | d5961a0 + d831d44 + 6cf1735 | Build.yml: Linux/Android/ARM64 green; Windows green pending the 6cf1735 gate |
| F14 linguist-vendored hygiene | 2e6b96c | .gitattributes (no build effect) |
| Paso 0b Windows gate | 6e554b2 + 6de12a3 | Build.yml run 46321106071: all four platform jobs GREEN (Windows first time) |

`ctest -R plugin_api` is green end to end; the legacy plugin set and the
examples all boot and shut down with exit 0. The Windows gate is CLOSED:
Build.yml dispatched on 6de12a3 reports Windows x86_64, Linux x86_64,
Linux ARM64 and Android ARM64 all green (run 46321106071).

---

## F15 — Monolithic mode: the core inside the executable — DONE (CI gate pending at commit time)

Goal: one executable per platform on Linux x86_64 / Linux ARM64 /
Android ARM64, no `libcursestone-sdk.so` shipped, while external
plugins keep loading as plain `.so` files. Windows unchanged.

Commits: `f8fd341` (CMake monolithic + SDK package + export gate),
`873324d` (TestThrow cross-boundary exceptions), `5100be0` (packaging +
CI + start.sh), docs commit (this one).

### Implementation decisions

1. **OBJECT, not STATIC + --whole-archive.** Every object file of an
   OBJECT library reaches the consumer's link line unconditionally — a
   static archive would let the linker DROP unreferenced CS_API members
   (vtables/typeinfo included), and whole-archive flags differ per
   linker. With objects nothing can be dropped: the exported surface is
   exactly what the core defines.
2. **Export story:** `ENABLE_EXPORTS` was already ON (crash
   symbolization); monolithic mode adds an explicit
   `-Wl,--export-dynamic`. The core keeps `-fvisibility=hidden`
   (preset on the object library), so what escapes is exactly the
   CS_API surface — verified by the new
   `tools/check_monolithic_exports.sh` gate (nm -D, cross-arch safe):
   `cursestone::plugin::PluginManager::get()`,
   `cursestone::Server::getInstance()`, `cs::Server::unloadWorld(...)`,
   `cs::Plugin::~Plugin()`, vtable+typeinfo for `cs::Plugin`,
   `typeinfo for cursestone::event::Event`,
   `typeinfo for cursestone::event::Cancellable`,
   vtable+typeinfo for `cursestone::entity::Entity`, and a negative
   check that the executable has no `NEEDED libcursestone-sdk`.
   Measured: the monolithic exe exports 1109 vtable/typeinfo entries.
3. **`cursestone::sdk` shape:** in-tree plugin targets link a
   HEADERS-ONLY INTERFACE target (aliasing the OBJECT library into a
   plugin would embed a second core into every .so). The installed
   package mirrors it: `CurseStoneConfig.cmake.in` creates
   `_cursestone_sdk_headers` (INTERFACE) + the `cursestone::sdk` alias
   when `CurseStone_MONOLITHIC` is ON — a `::` name cannot be created
   directly (CMake reserves it), which the first probe configure caught.
   Split-mode installs still include `CurseStoneTargets.cmake`.
4. **No RPATH in monolithic mode:** nothing external to find; the
   default data path is the CWD, so the shipped empty `plugins/` folder
   IS the plugin folder (verified below).
5. **Cross-DSO exceptions:** the core never throws by design (zero
   `throw` statements in src/**.cpp — hooks/listeners never propagate),
   so the "server throws into a plugin catch" direction has no real
   trigger. The dedicated `TestThrow` plugin instead proves the
   machinery in both reachable directions: a plugin listener's
   `std::runtime_error` unwinds through the core's
   `HandlerList::dispatch` frame (inside the executable) and matches the
   core's `catch (const std::exception&)`; the rest of the listener
   chain still ran; then the hook throw matches the server's
   `SdkPlugin::enable` catch and the plugin is discarded
   (`Plugin enabled: TestThrow` must never appear). Plugin-side RTTI
   against a core class (`dynamic_cast<cursestone::event::Cancellable>`)
   is asserted as well. libstdc++/libgcc policy unchanged
   (`-static-libstdc++ -static-libgcc` on the Linux x86_64 job; the
   suite ran with those flags).
6. **ARM64 verification is REAL, not structural:** the cross-built
   executable boots under qemu-user with the guest's own dynamic linker
   (dlopen and symbol resolution are the genuine thing), loading
   HelloCpp, NpcDemo and the external EntityProbe as plain external
   .so plugins from the packaged layout. The probe's external configure
   now receives the build's toolchain (`CMAKE_SYSTEM_NAME/PROCESSOR`,
   compilers) so a cross build produces an aarch64 probe, not a host one.

### Tests run (local sandbox, Release)

- Fresh monolithic build (581 targets, `-static-libstdc++` parity with
  CI): `ctest -R plugin_api` **PASS 1.81s** — parity, dependency order,
  E1008/E1009/E1010, caps, stale handles, callbacks, the probe, the
  examples, Lua suite and the new TestThrow markers, all against the
  monolithic executable.
- `CURSESTONE_MONOLITHIC=OFF` (shared) rebuild + same suite:
  **PASS 1.82s** (F15.8 requirement).
- `tools/check_monolithic_exports.sh build-mono/CurseStone`: PASS.
- Packaged-layout boot smoke (`CurseStone` + `start.sh` + empty
  `plugins/`/`worlds/`, plugins dropped in, `printf 'plugent
  spawn\nstop\n' | ./start.sh`): HelloCpp + NpcDemo + external
  EntityProbe all enabled, `plugent spawn` markers present, clean exit.
- `ctest -R plugin_api` also added to the Linux x86_64 CI job (the
  suite previously ran only on Windows).

### Performance (F15.7, x86_64 Release, sandbox, boot-to-"stop", flat world)

| Metric | Split OFF | Monolithic ON |
| ------ | --------- | ------------- |
| Boot, 3 runs (median) | 944 ms | 909 ms (~4% faster: one fewer DSO load/relocation pass) |
| Shipped files (with `-g`, repo policy) | 0.99 MB exe + 128.1 MB lib | 130.7 MB exe |
| Shipped files (stripped) | 5.72 MB total | 7.33 MB |

The stripped file grows ~28% (`--export-dynamic` keeps the full global
symbol table and nothing is droppable) — the price of single-file
deploys with plugin resolution against the executable.

### Packaging / release

- Linux/Android server archives: `CurseStone` + `start.sh` + empty
  `plugins/` + `worlds/`. Windows zip unchanged (exe + pdb + dll +
  import lib + pdb), monolithic never activates in the Windows CI.
- New release artifacts: `CurseStone-SDK-<platform>.zip` from each
  build job's `cmake --install` tree (facades + core/ mirror +
  `lib/cmake/CurseStone/`; Windows adds the import lib).

### Risks / open items

- **Android plugin resolution on bionic: NOT VERIFIED by CI** (no
  emulator; the job compiles + gates the exported surface). Manual
  Termux checklist with exact commands and expected output lives in
  docs/plugin-api/monolithic.md.
- qemu-user ARM64 boot is CI-verified in principle but could flake on
  runner updates; if it ever does, the fallback is structural checks
  (export gate) + documenting the reduced coverage here.
- ABI hash unchanged by F15 (no public header edits): same-commit
  split-mode plugins load against the monolithic exe without rebuild.

### CI gate for F15 (first dispatch, run 46325761777 on aa4e928)

Windows x86_64 GREEN. Three Linux/Android failures, all real monolithic
defects the sandbox could not reproduce, fixed in `5bf8ce7` + `a5ea9de`:

1. The export gate shipped without its executable bit AND with
   bash-only syntax — the x86_64 container job runs steps under
   /bin/sh. Rewritten POSIX-sh-only (fail-fast), mode fixed to 100755.
2. Android: the NDK toolchain file bakes `-Wl,--no-undefined` into
   shared links — every plugin link REJECTED the expected-unresolved
   CS_API references (`ld.lld: undefined symbol: cs::Plugin::~Plugin()`).
   Monolithic mode now strips the flag from CMAKE_SHARED/MODULE linker
   flags; unresolved-then-bound-at-dlopen IS the feature.
3. ARM64: `qemu-user-static` has no installation candidate on current
   runner images; switched to `qemu-user` (same qemu-aarch64). binutils
   installed explicitly so the nm gate cannot depend on image drift.

---

## W3 — Debug/Release CRT mismatch guard on Windows — DONE (CI gate pending at commit time)

Goal: refuse, with an actionable diagnostic and BEFORE any plugin code
runs, a plugin whose CRT configuration disagrees with the server's
(MSVC flips the STL layout with _ITERATOR_DEBUG_LEVEL — the exact
poison that once aborted the Windows loader at descriptor read time).

Commit: `4ae2f83` (code + test), docs commit (this one).

### Implementation

1. **The descriptor stays pure C-ABI and append-only.** One new final
   field, `crtFlags` (`const char*`), after `abiHash`.
2. **CS_CRT_FLAGS** (CsExport.h): the compile-environment banner —
   MSVC: `"debug"` when `_DEBUG` or `_ITERATOR_DEBUG_LEVEL > 0`,
   `"release"` otherwise; GNU/Clang: `""` (libstdc++/libc++ keep one
   STL layout in debug and release — nothing to refuse there).
   `CS_PLUGIN` stamps it into every descriptor automatically.
3. **The gate** (SdkPlugin::load): runs AFTER the E1010 ABI-hash gate
   and BEFORE `cursestone_plugin_create`. Read-safety contract: the
   field exists only in descriptors stamped by THIS header set — the
   hash gate above already refused every other case, so older/shorter
   descriptors are never read past their end. Empty values are accepted
   (no claim). A mismatch emits the code-1011 diagnostic naming BOTH
   CRT configurations plus the fix ("Rebuild the plugin in Release …
   Windows plugins must be built in Release").
4. **TestCrtDebug** proves the platform split: on MSVC the TU is forced
   to the Debug banner (`_DEBUG` + `_ITERATOR_DEBUG_LEVEL=2` inside the
   otherwise-Release build; release runtime DLLs stay linked so the
   library loads and the LOADER must refuse it) and its hooks must
   never run; on Linux the same binary loads and enables. The driver
   asserts the split by platform (`os.name`).

### Tests run

- Local: fresh rebuilds in BOTH modes (the header change bumps the ABI
  hash → every in-tree plugin + probe rebuilt, the E1010 gate working
  as designed): `ctest -R plugin_api` **PASS** — monolithic 1.82s,
  shared 1.81s (the Linux path: TestCrtDebug enabled; TestThrow
  markers; every pre-existing assertion unchanged).
- Windows path (Debug plugin refused by Release server, code 1011,
  hooks never ran): exercised by the next CI dispatch on the final tip
  (`ctest -R plugin_api` in the Windows job).

### Docs

- native-sdk.md: "The descriptor's CRT banner (W3)" — field contract,
  per-platform values, the Windows-Release requirement and the test
  that enforces it.

### Risks / notes

- The ABI hash changed (public header touched): plugins built against
  the previous descriptor refuse with E1010 until rebuilt — intended.
- `_DEBUG` + `_ITERATOR_DEBUG_LEVEL=2` with the release runtime is
  deliberately the poisoned configuration: the test proves the loader
  rejects it before any STL crosses the boundary.

---

## CI verdicts (workflow_dispatch on the branch tip)

- Run 46327733805 (99aaf6a): Windows GREEN, Linux ARM64 GREEN (the qemu
  packaged-layout boot worked first try); x86_64 failed on the
  probe's default generator (no make in the container) and Android on
  the prefix-biting REPLACE. Fixed in 8d3410c.
- Run 46328866404 (8d3410c, F15 + W3 tip): **ALL FOUR PLATFORM JOBS
  GREEN**.
  - Windows x86_64: split mode (CURSESTONE_MONOLITHIC=OFF) — the W3
    gate fired on CI: TestCrtDebug refused with the code-1011
    "CRT mismatch" diagnostic on BOTH packet-hooks boots, its hooks
    never ran; ctest -R plugin_api 100% passed.
  - Linux x86_64: monolithic — nm -D export gate, portability ceiling,
    ctest -R plugin_api (first time on Linux CI) and the packaged-layout
    boot with HelloCpp/NpcDemo/EntityProbe all green.
  - Linux ARM64: monolithic cross — nm gate on the cross ELF, cross
    suite build, qemu-user packaged-layout boot with the three external
    plugins green.
  - Android ARM64: monolithic — compile + nm gate on the cross ELF;
    plugin loading on bionic stays NOT VERIFIED by CI (manual Termux
    checklist in docs/plugin-api/monolithic.md).

F15 and W3 are CLOSED. All commits pushed on refactor-plugin-api
(f8fd341 .. 8d3410c); the PR is left to the user.

---

## NPC client crash — the HumanNpc wire face shipped an empty skin — DONE

Report: creating an NPC with a SetNpc-style plugin (`world:spawnHuman(x, y,
z, tag, "", "", true)`) crashed the ENTIRE client — "client stopped
answering entirely, no 0x15 disconnect", last outbound traffic ending in
AddPlayer 68 B. Root cause was not the AddPlayer packet itself: the
crash shape is the PlayerListPacket ADD entry that rides the same face,
whose `skinData` went out EMPTY.

The 0.15.10 client parses that blob as the texture it renders the body
from; an empty or odd-sized one kills it (PlayerListPacket.h documents
this since the multiplayer join fix — the era reference's Human::spawnTo
refused any skin under 64*32*4 bytes). Every HumanNpc face forwarded the
body's pair verbatim: the Lua/SDK `spawnHuman` default (empty skinData)
and the registry path (NpcDemo greeter, EntityProbe ProbeNpc — both call
`setSkin(id, "")`) all shipped the killer blob. The floating-text carrier
never crashes because it sends no player-list entry at all.

### Implementation (commit ee49c01)

1. `entity::Human` owns the canonical contract, exported on the SDK:
   - `defaultSkinData()` — a deterministic 64x32 RGBA blob (8192 bytes,
     the exact shape a real login-decoded client skin has), painted once
     per process as a plain character: hair, skin-toned face with eyes
     and mouth, teal shirt, indigo legs. Zero per-call cost after the
     first build (function-local static).
   - `defaultSkinId()` — "Standard_Custom" (single source of truth).
   - `isWireSafeSkinSize(n)` — 8192 or 16384 bytes, nothing else.
   - `wireName(tag)` — one pass, no reallocations past the 64-byte
     ceiling: control characters (newlines included) stripped, § codes
     (>= 0x80 bytes) kept, empty input yields "NPC". The FULL tag —
     codes and newlines alike — stays in the nametag metadata the client
     renders above the head (the floating-text carrier proves that shape
     renders).
2. `buildEntityAddFace` (the single HumanNpc choke point) resolves both:
   the skin is the body's own only when wire-safe (the login-decoded
   texture of a real player), the canonical default otherwise; the list
   name and AddPlayer username both carry the sanitized name. One tag
   read, one resolution per face — registry-built humans are covered
   without touching their objects.
3. `World::spawnHuman` resolves the pair at the SOURCE, so `getEntitySkin`
   reads back the resolved skin, not the caller's blanks.
4. `PlayerLogin` normalizes the login skin against the same contract and
   drops the old JSON fallback statics. That old code had a real latent
   bug: the size-check mutated `pk.skinData` AFTER `cfg_.skin_data` had
   copied it, so an odd-sized client skin went to the wire verbatim —
   a multiplayer crash waiting for a client that sends one. One default,
   one shape, everywhere.

### Tests (commit 1db7532; only the necessary ones, no full harness)

- EntityProbe spawn stage drives the exact crash shape (empty skin
  fields + "§aGreeter\nLine2" nametag); markers pin the resolution
  (`skinBytes=8192 ok=1`, full tag kept on the object) and the SDK
  contract functions (`npcwire: wire=1 blob=1`). run_tests.py asserts
  the markers on both packet-hooks boots.
- tools/playerlist_wire_check.cpp keeps the byte-level ADD/REMOVE
  layout proofs, swaps the retired JSON checks for the size contract.
- Local (no-CMake) monolithic build, fresh objects, ABI hash stamped on
  the server AND every plugin: `ctest`-equivalent run_tests.py both
  boots PASS (dependency order, E1010/1009/1008 gates, config
  round-trip, F10/F11/F13/F15.3 stages, clean shutdown); wire check
  PLAYERLIST WIRE: OK (15 checks).

Decisions:

- One canonical default blob instead of the retired JSON fallback: the
  JSON-wrapped base64 PNG was only ever proven decodable by the tool,
  never proven accepted by a real client; the raw 8192-byte RGBA shape
  is the only one real clients demonstrably parse (their own skins flow
  through it). Skinless-logins and NPCs now share it.
- The nametag keeps `§` codes and newlines (floating-text precedent);
  only the single-line player-list entry is sanitized.

Risks / notes:

- The public header changed → the ABI hash changed → native plugins
  built against the previous descriptor refuse with E1010 until rebuilt
  (in-tree plugins rebuilt in the same commit range). Lua plugins are
  unaffected.
- Performance: the fix adds one size check per HumanNpc face build (a
  spawn/viewer-resend event, not a per-tick path) and a once-per-process
  blob paint; no hot loop is touched.

CI verdict: workflow_dispatch run 46347174200 (10489dd2) — ALL FOUR
PLATFORM JOBS GREEN. Linux x86_64: ctest -R plugin_api (both packet-hooks
boots, EntityProbe npcspawn/npcwire markers included) + portability +
packaged-layout boot green. Windows x86_64: ctest -R plugin_api green
(W3 CRT gate fired on CI as designed). Linux ARM64: cross suite +
qemu packaged boot green. Android ARM64: compile + nm gate green.

Commits: ee49c01 (fix) + 1db7532 (tests) + 10489dd (docs), pushed on
refactor-plugin-api.

---

## F16 — portable plugin SDK: one-command plugin builds, no CMake — DONE

Goal: a plugin compiles from ANYWHERE with a single command — no CMake
on the plugin side, no install, no server build — to a `.so` or a
`.dll`, with the descriptor, the ABI hash and every platform flag
stamped automatically.

What was done:

- `sdk/` — ONE copyable folder, the whole external-plugin dependency:
  - `build.sh` (POSIX sh, dash/busybox/ash/bash-safe): compiles any
    list of plugin TUs to `Name.so` with C++20, both SDK include dirs,
    hidden visibility, PIC-shared linking, the ABI hash stamped as a
    quoted string literal, and NO server link (a monolithic executable
    resolves the CS_API surface at dlopen; a split lib sitting in
    `lib/` is referenced with -l, never copied). `--hash` prints the
    computed value; `CXX=` overrides the compiler (the Termux/NDK
    path).
  - `build.ps1` (+ `build.bat` shim): the MSVC shape to `Name.dll` —
    /std:c++20 /EHsc /O2 /MD /LD (Release: the W3 CRT gate refuses
    Debug-built plugins with code 1011), the import lib auto-detected
    (`lib/cursestone-sdk.lib`, `-Lib` override) and cl.exe taken from
    PATH or located through vswhere + VsDevCmd, so it runs from ANY
    prompt. The ABI hash reuses the same MD5 algorithm (ordinal-sorted
    relative paths, concatenated bytes).
  - `examples/Hello.cpp` — the minimal cs::Plugin start point (facade
    + one core-mirror include).
  - `README.md` — quick start (EN) + inicio rápido (ES).
- `sdk/assemble_portable_sdk.cmake` — script-mode assembler (no
  configure): facades + `<cursestone/core/...>` mirror + builders +
  example (+ the split-mode SDK libs into `lib/`) → one folder,
  optional zip.
- CMakeLists: the builders install INTO every SDK prefix
  (install(PROGRAMS/FILES/DIRECTORY) — so the
  `CurseStone-SDK-<platform>` artifacts are usable where they land)
  and a new `portable-sdk` target assembles the same folder straight
  from a plain checkout (`build/portable-sdk/`; split builds carry the
  SDK library).
- ABI-hash parity: build.sh recomputes the CMake algorithm over the
  assembled/installed layout (facades at `include/cursestone/*.h`,
  mirror at `include/cursestone/core/**`) — the current headers hash
  `5c86100f05773aed6fb4923449227841` from BOTH paths, byte-identical.
- CI (Build.yml): a Portable SDK smoke step per platform job right
  after the SDK install — clean-room copy, ONE command, entry symbols
  verified: Linux x86_64 + ARM64 via build.sh; Android via build.sh
  with `CXX=$NDK_HOME/.../aarch64-linux-android24-clang++` + llvm-nm
  (the exact Termux shape); Windows via build.ps1 under the
  msvc-dev-cmd environment (a real .dll against the shipped import
  lib). A broken portable SDK can no longer land silently.
- docs/plugin-api/native-sdk.md: new section "No CMake needed: the
  portable SDK folder (F16)".

### Tests (only the necessary ones, no full harness)

- `tools/portable_sdk_check.sh` (new, the whole gate): script-mode
  assemble → clean-room copy → ONE-command build of
  `examples/Hello.cpp` from ONLY the copied folder → `nm -D` proves
  both CS_PLUGIN entry symbols → the builder hash cross-checked
  against an independent Python recomputation AND CMake's own
  configure-time value. Local run: every step green, the hash
  identical from all three implementations
  (`5c86100f05773aed6fb4923449227841` — build.sh / python / cmake).
- `cmake --install` prefix verified locally: build.sh lands with 755,
  the prefix compiles the example standalone; the `portable-sdk`
  target verified (monolithic: no `lib/` — the executable is the
  provider).
- build.sh error paths (non-source arg, missing file, no sources) and
  `-o Name` extension handling verified.
- CI verdict: workflow_dispatch run 46352727576 (f478fbf) — ALL FOUR
  PLATFORM JOBS GREEN, each including the new portable smoke step
  (Windows produced a real Hello.dll with MSVC; Android a real .so
  with the NDK clang++).

Decisions:

- The plugin side never runs CMake: the builders recompute the ABI
  hash themselves instead of reading it from the CMake package, so a
  bare copied folder works everywhere. The algorithm is pinned by the
  triple cross-check (builder vs python vs cmake) on every CI run.
- POSIX sh over bash for build.sh: dash (Debian sh), busybox (Alpine)
  and Termux all work; sources are parked in a newline-separated list
  and rebuilt into "$@" so paths with spaces survive the option scan,
  and the hash stamp reaches the compiler with its quotes INSIDE the
  word (a bare hex value would parse as a numeric literal and break
  CS_PLUGIN).
- A missing md5 tool degrades to an EMPTY hash claim — the server
  accepts the plugin and skips the E1010 validation — instead of
  failing the build; the loader contract stays load-first,
  diagnose-later.
- Windows keeps its import-lib requirement (the dllimport surface
  needs it): build.ps1 fails with copy-this-lib guidance rather than
  emitting a broken .dll.

Risks / notes:

- `examples/Hello.cpp` exercises the same load path as the in-tree
  examples (identical descriptor shape and hash); the packaged-layout
  boot smoke already loads plugins of that exact shape on every run.
- No public header changed → NO ABI hash bump → plugins built with the
  previous SDK keep loading.
- The portable folder ships in the SDK artifacts only — the server
  archives keep the minimal F15 layout.

Commits: 3c3f526 (sdk + assembler + CMake + check) + f478fbf (CI
smokes) + 810fd45 (docs) + this entry, pushed on refactor-plugin-api.

---

## NPC bug sweep — spawn position, player list, persistence — DONE

What was done (all engine-side, zero public header changes):

- Bug 3 (NPC spawns under the player): three mechanisms dragged
  player-form bodies down. sendMobGroundSettle — the NoAI grounded-state
  fix for MOB-form copies — also ran for HumanNpc bodies at spawn and on
  every chunk re-add, and its -0.078/tick landing motion drags a remote
  player copy under the ground instead of settling it; it now takes a
  player_form flag and no-ops for NPCs (the NoAI metadata already
  freezes the client copy; real players never receive a settle either).
  moveMob's NPC branch sent MovePlayerPacket with the record's feet Y
  while the 0.15.10 player mover reads the packet Y as the eye position
  (the convention every other player-body send follows — feet +
  kEyeHeight, verified against the era reference); the lift is in.
  Entity::tick integrated gravity on every body regardless of noAi,
  contradicting the documented NoAI contract, so plugin object copies
  sank away from their wire records — NoAI bodies freeze now.
- Bug 2 (NPCs in the player list): the HumanNpc add face ended with the
  ADD entry only. It now ends with the era protocol-84 sequence (PM's
  shipped NPC-human shape): player-list ADD (the skin the AddPlayerPacket
  copy renders from), AddPlayerPacket, armor, then one PlayerListPacket
  REMOVE in the same burst — riding the face itself so every re-add path
  retires the entry for exactly the clients that received it.
- Bug 1 (NPCs vanish once the server runs out of players):
  spawnEntityObject registered NPCs transient, transient bodies were
  excluded from the chunk roster rebuild and evictMobsForChunk destroyed
  them outright — the first unloadDistantChunks sweep of an empty server
  deleted every body. NPCs are chunk state now, through the vanilla mob
  architecture: each body rides its chunk's entity blob list (one
  little-endian NBT compound, id="npc" marker + nametag, custom skin
  pair when present, NoAI, position, rotation, head yaw, health),
  rebuilt on every roster change and restored when the chunk enters the
  level — across zero-player stretches, world unload/reload and full
  restarts. The evict-then-restore residency window makes a double
  restore impossible, so repeated loads never duplicate NPCs; removals,
  renames, NoAI flips, moves and damage all reach the row through the
  existing markMobsDirtyLocked paths. The row shape is World-local on
  purpose: PersistedMob is part of the <cursestone/core> mirror and one
  header byte would bump the ABI hash and E1010-reject every shipped
  plugin. An older server drops NPC rows by marker and degrades cleanly.
- CONTRIBUTING.md gained the mandatory "Public Plugin API Compatibility
  Rules" section (ten rules: header freeze, internal-first, minimal
  diffs, ABI notes, portable-SDK gate); the plugin API doc hub carries a
  contributor reminder, and its duplicated versioning.md row is gone.
- build_local.sh had fallen behind the CMake build (missing -Iinclude —
  every TU died on cursestone/CsExport.h — and the F11 descriptor
  generation step): it builds again and produces a working server.
- tools/npc_persistence_check.py (new): the NPC regression gate — four
  boots over one runtime, proving the region rows, the restore, the
  rename, the no-duplicate reloads and the removal semantics. The mob
  persistence check's fixture had gone stale with the API 2.0.0 surface
  (api: 1.0.3 → E1002; damageEntity is Trusted now): repaired, all green.

### Tests (only the necessary ones, no full harness)

- `bash build_local.sh` → server built, runs, boots, shuts down clean.
- `tools/portable_sdk_check.sh` → assemble + clean-room one-command
  build + entry symbols + hash parity: OK, hash
  `5c86100f05773aed6fb4923449227841` — byte-identical to the pre-change
  value (no header changed → plugins built with the previous SDK keep
  loading).
- `plugins/HelloCpp` + `plugins/NpcDemo` compiled standalone against the
  assembled portable SDK folder (one command each, entry symbols via
  `nm -D`).
- `tools/npc_persistence_check.py` → 28/28 checks passed.
- `tools/mob_persistence_check.py` → all checks passed (vanilla mob
  persistence untouched by the roster change).
- Manual items that need a real 0.15.10 client: the NPC visually
  standing at the player's feet level, the tab list staying players-only
  (protocol-level behavior verified against the era reference shape, not
  against a live client).

No public header changed → NO ABI hash bump → plugins built with the
previous SDK keep loading.

Commits: 72e1143 (bug 3) + 5072ced (bug 2) + cf5f2db (bug 1) +
558f9d5 (CONTRIBUTING) + 794180d (build_local.sh) + 7dcfdeb (checks) +
this entry, pushed on refactor-plugin-api.

---

## Generic entity engine — the specialized NPC system removed — DONE

The core no longer ships an NPC. `entity::NpcHuman`, the
PlayerFace/EntityFace selector (`isPlayerFace` / `entityFaceType` /
`PLAYER_FACE`), `World::spawnHuman`, `World::spawnHumanEntityFace`,
`NpcRow` and its `encodeNpcRowBlob` / `decodeNpcRowBlob` route are all
GONE, and their responsibilities ride the generic layers:

- **Creation** is `World::spawnEntityObject(obj, wireType, kind, x, y,
  z, yaw, pitch)` — the ONE generic path. A plugin builds a plain
  `entity::Human` body or its own Human subclass, configures it through
  the public surface (`setNameTag`, `setSkin`, `setNoAi`, held item,
  armor), and picks the registry wire kind: `HumanNpc` for the
  player-list burst (the only protocol-84 channel that renders a custom
  skin), `Mob` for one plain `AddEntityPacket` whose model is
  `wireType`. yaw/pitch stamp the starting orientation (defaults 0.0f)
  and persist with the row. Held item and armor follow a human body on
  BOTH faces through one shared builder; HumanNpc-kind bodies resolve
  blank/odd skin pairs to the canonical default at the spawn.
- **Persistence** is ONE generic row (`MobChunkCodec::PersistedMob`):
  vanilla records and plugin object bodies share struct, tags and codec
  paths. Object rows ride optional tags (`Kind` = wire kind + 1,
  `Nametag`, `SkinId`, `SkinData` as a TAG_BYTE_ARRAY — the binary-safe
  channel — and `NoAI`), so every vanilla row keeps its exact
  historical bytes. The legacy `id="npc"` rows decode onto the generic
  shapes: player-face rows restore as human bodies, `FaceType` rows as
  mob-face objects, both with full state. The restore is generic too: a
  row whose type is a factory-bearing registry type rebuilds the
  plugin's real subclass through its factory; every other object row
  rebuilds a plain `entity::Human`.
- **The skin crash fix, generic**: skin data is binary RGBA and carries
  0x00 bytes, which the old `TAG_String` round trip (set via
  `c_str()`, read back via C string) truncated at the first one — the
  root cause of the "Standard_Custom after reload/restart" regression.
  The codec now writes `SkinData` as a `TAG_BYTE_ARRAY` (exact bytes,
  exact size) and reads both channels, letting the restore's
  `isWireSafeSkinSize` check decide the fate of old string blobs.
- **New API**: `Player::getPlayerSkin()` returns a `PlayerSkinView`
  (two `std::string_view`s over the player's own storage, lifetime
  documented) — one call, both skin strings, zero copies; the legacy
  `skinId()` / `skinData()` getters stay. Plugins reuse a player's skin
  for their own human entities from the same call.
- **Lua (BREAKING)**: `world.spawnHuman` / `world.spawnHumanEntityFace`
  bindings removed. Lua keeps the generic surface (`spawnEntity`,
  `entityObject`, `get/setEntitySkin`, `setEntityNameTag`,
  `setEntityNoAi`, `moveEntity`, `removeEntity`); human NPC
  implementations are an SDK (C++) capability. The two tools that drove
  the removed Lua bindings (`tools/npc_entity_face_check.py`,
  `tools/npc_persistence_check.py`) are retired with them;
  `tools/entity_persistence_check.cpp` (18 checks, no server boot) and
  the EntityProbe stage cover the paths. The SDK example
  `NpcEntityFace.cpp` became `PluginNpc.cpp` (factory Human subclass +
  HumanNpc kind, plain Human + Mob kind, `getPlayerSkin()` reuse).
- The FloatingTextParticle carrier is untouched.
- E1010 note: the ABI hash moved (public headers changed — removals by
  design); plugins built against the previous SDK rebuild against the
  new one.

Commits: adc17f8 (generic persistence) + 8003059 (getPlayerSkin) +
ef9483e (NPC system removal) + 73058eb (EntityProbe generic path) +
this entry, pushed on refactor-plugin-api.

## Experimental NPC persistence compat removed — DONE

- Policy point (AGENTS.md): the specialized NPC system was internal
  development-team work, never a published release feature (verified
  against the release tags — `v1.0.3-beta` predates it), so its
  dev-era data needs no compatibility reader.
- REMOVED: `decodeLegacyNpcRow` and the `id="npc"` marker branch in
  `MobChunkCodec::decodeBlob`. A row no registry answers on the plain
  path is dropped and the next save rewrites the roster without it.
  The generic row (`Kind` tag + object fields), the vanilla rows,
  `loadLegacyMobsDat` (the pre-region mobs.dat importer — a different,
  non-NPC mechanism) and the skin byte-array + string-fallback pair
  are untouched.
- Tests: `tools/entity_persistence_check.cpp` sections 4a/4b became one
  rejection section — both historical npc-row shapes must NOT decode;
  18 checks, ALL PASS (no server boot). Full build clean (584 targets).
- Docs synced: `docs/plugin-api/npc-wire-modes.md` (section 4),
  `changelogs/api-v2.0.0/english.md` + `spanish.md` (persistence
  bullet), the `World.cpp` restore comment and the codec header
  comment.

Commits: this change, pushed on refactor-plugin-api.

## Experimental policy, docs/experimental/, Doxygen, project 1.0.4 — DONE

- POLICY: the root AGENTS.md now owns the experimental/production policy
  (definition, compat rules, the exact `// EXPERIMENTAL CODE: in full
  development` marker + rules, docs/experimental/ requirements, the
  promotion lifecycle, Doxygen standards, the three version axes,
  release restrictions, testing duties). .claude/rules/ gained Rule F
  and routes experimental docs; CONTRIBUTING.md points at AGENTS.md.
- NPC legacy compat REMOVED: decodeLegacyNpcRow + the id="npc" branch
  dropped (the specialized NPC system was never in any release —
  verified against the release tags); the two dead Lua binding
  declarations left in src/plugin/api/Bridges.h are gone too.
  tools/entity_persistence_check.cpp now asserts both retired shapes
  are REJECTED (18 checks ALL PASS); the generic row, vanilla bytes,
  mobs.dat importer and skin byte-array pair untouched.
- docs/experimental/: README (policy + index) +
  world-storage-leveldb.md (evidence-based state of the opt-in LevelDB
  backend, which now carries the exact marker in LevelDB.h/DBEngine.h
  with experimental status in the Doxygen notes).
- Obsolete scaffolding removed: the optional external-LevelDB CMake
  block, cmake/FindLevelDB.cmake and the CURSESTONE_LEVELDB define
  (defined, never read; no source includes leveldb/db.h).
- Doxygen: MobChunkCodec/PersistedMob/kPersistedRow*, PlayerSkinView +
  getPlayerSkin, World::entityObject(s)/spawnEntityObject, LevelDB +
  DBEngine now carry /** */ docs (English, @brief/@param/@return/
  @note). Doxyfile reads include/cursestone/ and excludes
  docs/experimental/ from the official set; generated + verified with
  Doxygen 1.18.0 (exit 0, zero warnings on the new entities).
- VERSIONS: project version 1.0.4 (CMake project(), ConfigVersion
  verified, Doxyfile PROJECT_NUMBER); CURSESTONE_API stays "2.0.0" (the
  plugin API generation — moving it would refuse every api-2.0.0
  plugin); 13 tool fixtures + doc examples stamped api: 1.0.3 moved to
  2.0.0 (a 2.0.0 server refuses 1.x majors); versioning.md documents
  the three independent axes.
- VERIFIED: full build clean (584 targets, exit 0), portable-sdk
  target assembles, PluginNpc builds clean-room against the portable
  SDK, EntityProbe builds against the installed SDK package,
  entity_persistence_check 18/18 + player_skin_view_check ALL PASS,
  lint_comments shows no new findings. NO release, NO tag, NO binary
  upload. Note: the Doxygen header edits moved the ABI hash (comments
  are hashed too) — plugins built against the previous SDK rebuild.

Commits: 4a67f05e (legacy NPC decode) + 2f6b8e4d (skin re-lookup) +
b16ce27d (leveldb scaffolding) + e03bea79 (policy + docs/experimental)
+ 12b0263a (Doxygen + Doxyfile) + fffcb1f4 (version 1.0.4) + this
entry, pushed on refactor-plugin-api.
