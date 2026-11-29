# Migration guide

## Legacy C ABI v1 (`CurseStonePlugin_entry`) — REMOVED

The legacy C ABI v1 (a pure-C header with pointer tables) was REMOVED
from the codebase: `src/plugin/NativeAPI.h` and its loader
(`NativePlugin` / `NativeCommand`) are gone, and there is no shim. A
library that only exports the old `CurseStonePlugin_entry` is refused at
load with the actionable diagnostic 1008:

```
error[E1008]: Failed to load native plugin '<stem>'
  this .so is not a CurseStone SDK plugin: the entry symbols
  cursestone_plugin_desc / cursestone_plugin_create are missing
  help: This .so is not a plugin of the CurseStone SDK: rebuild it
        against cursestone::sdk (link cursestone::sdk and add the
        CS_PLUGIN(Class, ...) macro to the plugin's translation unit).
```

The class-based SDK (this directory's native-sdk.md) replaces the whole
surface, and the port is mechanical:

1. **Identity**: replace the `CsPluginDesc` vtable entry with the
   `CS_PLUGIN(Class, Name, Version, Author)` macro — the descriptor is
   still the manifest, and the class API adds `depend` / `softdepend` /
   `loadBefore` plus the ABI hash.
2. **Lifecycle**: `onLoad(CsPluginApi*)` returning int becomes
   `bool onLoad()` on your `cs::Plugin` subclass; `onEnable`/`onDisable`
   keep their meaning (`onEnable` now returns bool).
3. **Groups -> facade**: every `api->group->fn(...)` becomes a call on
   the facade or the real object:

   | Legacy | New |
   | ------ | --- |
   | `api->log->info(api, fmt, ...)` | `getLogger().info(fmt, ...)` |
   | `api->scheduler->every(api, ticks, fn, ud)` | `getServer()->getScheduler()->scheduleSync(std::make_shared<CallbackTask>(fn), 0, ticks)` |
   | `api->commands->add(api, ...)` | `cs::registries::registerCommand(this, std::make_unique<MyCommand>())` |
   | `api->events->on(api, "PlayerJoin", fn, ud)` | `getServer()->getEventManager()->listen<PlayerJoinEvent>(this, fn, priority, ignoreCancelled)` |
   | `api->server->worldNameAt(i, buf, cap)` | `getServer()->getWorlds()[i]->name()` |
   | `api->player->setHealth(name, hp)` | `getServer()->getPlayer(name)->setHealth(hp)` (real object) |
   | `api->world->setBlock(world, x, y, z, id, meta)` | `world->setBlock(x, y, z, id, meta)` (real object) |
   | `api->data->writeFile(api, rel, ...)` | keep using the data folder via `getDataFolder()` or the Lua-style `data.*` equivalents |

4. **Build**: link `cursestone::sdk` (the include path, the exported
   classes and the ABI hash all arrive through the installed package);
   stamp `CURSESTONE_ABI_HASH` (the config file carries it). Note the
   class API REQUIRES the hash claim to match when set.
5. **Cleanup contract**: cancel your scheduler tasks in `onDisable`
   (the shutdown purge removes cancelled bodies before libraries close —
   a task you did not cancel would outlive your library).

Worked example: `plugins/HelloCpp` (the port of the legacy HelloNative
feature set — lifecycle, join/chat monitors, a `/hcpp` status command, a
custom entity type, a repeating heartbeat). The legacy library itself is
deleted; its last shipped source remains reachable in the git history
(`plugins/HelloNative/` up to the C ABI removal commit).

## Lua plugins

Existing Lua plugins keep working unchanged. What the new surface adds:

- `plugin.yml` gains `depend` / `softdepend` / `loadBefore` (the same
  graph the natives use) and `trusted: true` (remove the sandbox +
  limits — an operator decision, logged once).
- `events.on` accepts optional `"PRIORITY"` and `ignoreCancelled`
  arguments.
- Unknown event names are now plugin-defined custom events dispatched
  with `events.fire(name, table)` (VM-local).
- The `registries` table writes the shared extension registries
  (`registerEntity` / `registerItem` / `registerEffect` /
  `enablePacketHooks`).
- Data, world, player, scheduler and command surfaces are unchanged.

## Operators

- The data folder layout and `/plugins` / `/plugins reload` behavior
  are unchanged.
- `settings.plugin-packet-hooks` (cursestone.yml, default false) gates
  the packet hooks; a plugin that wants them tells you (its arming is
  refused and logged while the flag is off).
- Legacy C ABI v1 libraries no longer load at all: the loader refuses
  them with the diagnostic 1008 and the rebuild instructions above.
