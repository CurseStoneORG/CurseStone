# The native SDK (C++)

Include the public headers from `include/cursestone/`, link
`cursestone::sdk`, subclass `cs::Plugin`, stamp the descriptor with
`CS_PLUGIN`:

```cpp
#include "cursestone/Plugin.h"

class Teleport : public cs::Plugin {
  public:
    bool onLoad() override {
        getLogger().info("ready");
        return true;              // false discards the plugin
    }
    bool onEnable() override {
        auto* w = getServer()->getDefaultWorld();   // REAL World*, not a name
        getLogger().info("world: %s", w->name().c_str());
        return true;
    }
    void onDisable() override {}
};
CS_PLUGIN(Teleport, "Teleport", "1.0.0", "YourName")

// with dependencies:
CS_PLUGIN_DEPENDS(Economy, "Economy", "2.1.0", "You",
                  {"Teleport"},      // hard: refuse without it
                  {"ChatChannels"},  // soft: order when present
                  {"Motd"})          // Motd loads after Economy
```

The macro exports the two entry symbols the loader looks up
(`cursestone_plugin_desc` / `cursestone_plugin_create`) and stamps the
descriptor with `CURSESTONE_API` and the ABI hash (see
[versioning.md](versioning.md)). The descriptor IS the manifest: there is
no plugin.yml for native plugins.

## Lifecycle

| Hook | When | Notes |
| ---- | ---- | ----- |
| `onLoad` | after dlopen, context injected | `getServer()`/`getLogger()`/`getConfig()`/`getDataFolder()` are already wired; false discards |
| `onEnable` | after every plugin's `onLoad` ran (dependencies first) | false disables and discards |
| `onDisable` | `/plugins reload`, discard, shutdown | cancel your tasks, undo your changes |

## The `cs::Server` facade

`getServer()` returns the facade (`include/cursestone/Server.h`), a thin
delegation layer over the real singleton:

- Managers: `getPluginManager()`, `getScheduler()`, `getCommandMap()`,
  `getEventManager()` — the real core objects.
- Worlds as objects: `getDefaultWorld()`, `getWorld(name)`,
  `getWorlds()`, `loadWorld(name, generator, seed)`, `unloadWorld(name)`.
- Players as objects: `getPlayer(name)`, `getOnlinePlayers()`.
- Misc: `broadcast`, `dispatchCommand(line)` (as console), `getMotd`,
  `getMaxPlayers`, `getTps`, `getMspt`, `getCurrentTick`, and
  `getPlugin(name)` for inter-plugin contact (see below).

There are NO string-keyed shadow APIs: a `World*` you received is the
world. Deep access beyond the facade is the supported "no limits" path —
include the core header of the class (`src/world/World.h`,
`src/Player.h`, ...) and call the exported members directly.

## Config, logging, data folder

- `getLogger()` — a printf-style `cs::Logger` with a `[Name]` prefix
  (info/warn/error/debug; debug lines need `settings.debug-mode`).
- `getConfig()` — a flat `config.yml` inside the data folder
  (`getDataFolder()` = `data_pl/<plugin>/`): typed getters, sorted save,
  string values only (keep structured files yourself inside the folder).
- The data folder is created at load and jailed to the plugin.

## Inter-plugin contact

- `getServer()->getPlugin(name)` — the live `cs::Plugin` object of a
  class-based plugin (Lua and legacy plugins are reachable through
  `getPluginManager()->find(name)` instead).
- `cs::registries::registerService(plugin, name, std::shared_ptr<void>)`
  + `getService` / `getServiceAs<T>(name)` — type-erased named services;
  they retire automatically when the exporting plugin is disabled.

## Dependency-ordered loading

`depend` entries are hard requirements: a missing dependency refuses the
plugin (diagnostic code 1009) and hard cycles refuse the whole cycle.
`softdepend` and `loadBefore` only order when the named plugin exists.
Ties break alphabetically by path, so the order is reproducible across
boots. Dependencies always finish `onEnable` before the dependent's
`onLoad` runs.
