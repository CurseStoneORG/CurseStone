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

// with dependencies — the three list arguments are PARENTHESIZED name
// lists (may be ()); parens let one argument carry several names:
CS_PLUGIN_DEPENDS(Economy, "Economy", "2.1.0", "You",
                  ("Teleport"),       // hard: refuse without it
                  ("ChatChannels"),   // soft: order when present
                  ("Motd"))           // Motd loads after Economy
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

## The descriptor's CRT banner (W3)

`cs::PluginDescriptor` is pure C-ABI and append-only. Its LAST field is
`crtFlags`, stamped automatically by `CS_PLUGIN` from the
`CS_CRT_FLAGS` compile-environment banner (`CsExport.h`):

| Platform | Value | Meaning |
| -------- | ----- | ------- |
| MSVC (Windows) | `"release"` / `"debug"` | follows `_DEBUG`/`_ITERATOR_DEBUG_LEVEL` |
| GCC/Clang (Linux, Android) | `""` | libstdc++/libc++ keep one STL layout for debug and release |

**Windows plugins MUST be built in Release.** MSVC flips the C++ STL
layout between `/MD` (Release) and `/MDd` (Debug); a Debug-built
`MyPlugin.dll` inside a Release server reads the server's
`std::string`/`std::vector` as garbage and aborts the process. The
loader compares the banner against the server's own BEFORE any plugin
code runs and refuses a mix with the code-1011 diagnostic (it names
both CRT configurations and the fix). The field is only read from
descriptors whose `abiHash` claim matches the server — older, shorter
descriptors are never read past their end (that is the append-only
contract: new fields go last, gated by the hash).

The `plugin_api` suite proves the gate on every CI run:
`TestCrtDebug` carries the Debug banner inside the otherwise-Release
Windows build and must be refused with no hooks running, while the
same binary loads and enables on Linux/Android.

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
include the core class from the installed mirror (`<cursestone/core/
...>`) and call the exported members directly.

## Header layout: `<cursestone/...>` facades + the `<cursestone/core/...>` mirror

Plugins never include the source tree. Two layers install with the SDK:

- `<cursestone/Plugin.h>`, `<cursestone/Server.h>`, `<cursestone/
  Registries.h>` ... — the facade headers (namespace `cs`).
- `<cursestone/core/...>` — the REAL core classes at their source
  layout: `<cursestone/core/entity/Entity.h>` (`Entity`, `Living`,
  `Human`, `EntityItemDrop`, `Attribute`, `Effect`), `<cursestone/core/
  block/Block.h>`, `<cursestone/core/item/Item.h>` + `ItemStack.h`,
  `<cursestone/core/world/World.h>`, `<cursestone/core/Player.h>`,
  `<cursestone/core/event/...>`, `<cursestone/core/scheduler/...>`,
  `<cursestone/core/command/...>`, `<cursestone/core/inventory/...>`.

The mirror sits in its own subtree so its relative includes resolve
inside itself and its root-relative includes (`cursestone/CsExport.h`)
land on the real facade headers. An external project needs exactly:

```cmake
find_package(CurseStone 1.0 REQUIRED)
target_link_libraries(MyPlugin PRIVATE cursestone::sdk)
```

The `plugin_api` test builds a probe plugin this way on every CI run
(`test/plugin_api/external/EntityProbe`) — a plugin that subclasses
`Entity`, `Living`, `Human`, `EntityItemDrop` and `Block` from the
installed tree cannot silently rot.

## No CMake needed: the portable SDK folder (F16)

Plugin compilation does not require CMake on the plugin side — no
configure, no install, no server build. The `sdk/` folder bundles
everything an external plugin needs and ships inside EVERY SDK prefix
(and therefore inside every `CurseStone-SDK-<platform>` release
artifact, at the folder root):

| File | What it is |
| ---- | ---------- |
| `build.sh` | GCC/Clang builder (Linux, macOS, Termux): `sh build.sh MyPlugin.cpp` → `MyPlugin.so` |
| `build.ps1` / `build.bat` | MSVC builder (Windows): `build.bat MyPlugin.cpp` → `MyPlugin.dll` |
| `examples/Hello.cpp` | the minimal `cs::Plugin` to start from |
| `include/cursestone/` | the facades + the real-class mirror — the whole dependency |

Copy the folder anywhere (or use it where an install left it) and
compile with one command:

```sh
sh build.sh MyPlugin.cpp -o MyPlugin.so   # Linux / macOS / Termux
build.bat MyPlugin.cpp                    # Windows, from any prompt
```

The builders apply the whole CS_PLUGIN contract for you: C++20, both
SDK include dirs, hidden visibility, PIC-shared linking (`/LD` with
`/MD` Release on MSVC — the W3 CRT gate refuses Debug-built plugins
with code 1011), and the descriptor's ABI hash, recomputed with the
same MD5 algorithm the CMake build stamps. `sh build.sh --hash` prints
the value; a folder whose headers match the server's SDK hashes
byte-identically with the server's own stamp, and the parity is kept
honest on every CI run — `tools/portable_sdk_check.sh` cross-checks
the builder's hash against an independent recomputation AND CMake's
own, plus a clean-room smoke step per Build.yml platform job compiles
`examples/Hello.cpp` from the shipped folder alone (the Android job
runs it with `CXX` pointed at the NDK clang++, the exact Termux shape).

Plugins built this way are NEVER linked against the server: a
monolithic executable satisfies the CS_API references at dlopen time
(F15), and split distributions load `libcursestone-sdk.so.1` globally
before any plugin loads. On Windows `build.ps1` links the shipped
import lib (`lib/cursestone-sdk.lib`, auto-detected, `-Lib`
overrides); cl.exe comes from PATH or is located through vswhere +
VsDevCmd.

From a plain checkout the same folder assembles without installing:
`cmake --build <build dir> --target portable-sdk` →
`<build dir>/portable-sdk/` (split builds also carry the SDK library
into its `lib/`). Or install it: `cmake --install build --prefix
MySdk` puts the same file set in the prefix root. The assembler lives
at `sdk/assemble_portable_sdk.cmake` and runs in CMake script mode —
no configure needed.

## Windows and packaging

Windows is a supported platform and the plugin story is identical in
shape: the SDK ships as `cursestone-sdk.dll` (+ the `cursestone-sdk.lib`
import library and the `cursestone-sdk.pdb`) NEXT TO `CurseStone.exe`,
and a plugin is a `MyPlugin.dll` linked against the import library.

- The Windows loader finds the SDK dll in the executable's directory
  (no PATH setup); on Linux/Android the same pair resolves through the
  `$ORIGIN` RUNPATH baked into both binaries — drop the two files
  anywhere and run.
- Build a plugin with the same tooling as the server: MSVC + the same
  toolset + the same CRT model (the release archives use the
  `x64-windows-static-md` zlib triplet and the default dynamic CRT).
  The ABI hash folds the compiler, its version and the CRT model in —
  a mismatched pair is refused at load with the E1010 diagnostic that
  names the fix.
- `CS_PLUGIN` stamps the entry symbols with `CS_PLUGIN_EXPORT`
  (dllexport on Windows). The rest of the exported classes carry
  `CS_API`, which expands to dllimport for the plugin — the standard
  consumer shape.
- External plugin projects work the same way:
  `find_package(CurseStone 1.0 REQUIRED)` +
  `target_link_libraries(MyPlugin PRIVATE cursestone::sdk)` produces a
  `.dll` that loads next to the server. The CI Windows job builds the
  external EntityProbe against the installed SDK and runs the full
  `ctest -R plugin_api` suite (in-tree plugins, Lua plugins, the C ABI
  removal regression and the probe's entity drill) — the same gate the
  Linux job runs, so a Windows-only break cannot land silently.
- Release archives (F15): Linux/Android ship ONE binary per platform
  (`CurseStone` + `start.sh` + empty `plugins/`/`worlds/`) in the
  default monolithic mode; `CURSESTONE_MONOLITHIC=OFF` builds keep the
  launcher + `libcursestone-sdk.so.1` pair for custom distributions.
  Windows ships exe + pdb + dll + import lib + pdb unchanged. Every
  release also publishes a `CurseStone-SDK-<platform>.zip` with the
  headers, the CMake package and (Windows only) the import lib.

## Monolithic mode (F15)

On Linux and Android the default build is **monolithic**: the whole core
is linked inside the `CurseStone` executable, no SDK library ships, and
plugins resolve every `CS_API` symbol against the executable at `dlopen`
time. Plugin sources and the `CS_PLUGIN` macro do not change; the
monolithic SDK package hands out `cursestone::sdk` as an INTERFACE
target (headers only — never link plugins with `-Wl,--no-undefined`).
Windows keeps the split layout above and the option stays OFF there.
Details, verification gates, performance numbers and the Termux manual
checklist: [monolithic.md](monolithic.md).

## Entities, items and blocks (F10)

The exported class set a plugin can subclass and call (vtables and
typeinfo ship in the SDK):

| Class | Header | What it is |
| ----- | ------ | ---------- |
| `entity::Entity` | `<cursestone/core/entity/Entity.h>` | runtime id, position/rotation, nametag (`getNameTag`/`setNameTag`), NoAI / invisible / scale, `teleport(x, y, z)` and `lookAt(target)` through the world record path |
| `entity::Living` | `.../Living.h` | health (`health`/`setHealth`/`maxHealth`/`setMaxHealth`), the damage pipeline (`damage`, `damageByEntity`, `heal`) firing the cancellable events, effects |
| `entity::Human` | `.../Human.h` | inventory, food/xp, the skin pair (`skinId`/`skinData`/`setSkin`), held item + armor convenience (`heldItem`, `setHeldItem`, `armorAt`, `setArmorAt`) |
| `entity::EntityItemDrop` | `.../EntityItemDrop.h` | the dropped-item entity (`setItem(id, meta, count)`, pickup delay) |
| `block::Block` | `<cursestone/core/block/Block.h>` | the block flyweight base (register through `registries::registerBlock`) |
| `item::Item` | `<cursestone/core/item/Item.h>` | the item flyweight base (register through `registries::registerItem`) |

Spawn your own subclass through the entity factory (see
[registries.md](registries.md)), or hand a plain body straight to the
ONE generic creation path: `World::spawnEntityObject(obj, wireType,
kind, x, y, z, yaw, pitch)` — the core owns the spawn, move, damage,
despawn and persistence flow; the object carries your game logic. There
is no core NPC class: a plugin NPC is an `entity::Human` body (plain or
subclass) presented with the registry wire kind of your choice —
`EntityWireKind::HumanNpc` for the skinned player-list face,
`EntityWireKind::Mob` for one plain `AddEntityPacket` whose model is
`wireType` (never a `PlayerListPacket` entry, never an
`AddPlayerPacket`; the mob's fixed texture). See
[npc-wire-modes.md](npc-wire-modes.md) for the protocol-84 analysis and
the skin-channel trade, and `sdk/examples/PluginNpc.cpp` for both
shapes end to end. A player's own skin rides
`Player::getPlayerSkin()` (a zero-copy `PlayerSkinView`; copy the
strings before the player leaves).

The HumanNpc wire face is crash-safe by contract (`entity::Human`): the
add face carries the body's skin only when it has the exact size a
0.15.10 client parses (`Human::isWireSafeSkinSize` — 64x32 or 64x64 raw
RGBA), the canonical default texture (`Human::defaultSkinData()`,
exported) otherwise, and the player-list/AddPlayer name is the nametag
minus control characters (`Human::wireName()`). An empty skinData in a
player-list ADD entry kills the client — the spawn resolves blank or
odd-sized pairs to the canonical default at the source, so
`getEntitySkin` reads the resolved pair back; never ship an odd blob
yourself.

Floating text rides the same world handle: `World::spawnFloatingText(x,
y, z, text, ttlTicks)` plants the Genisys tag pair — one invisible
fake-player carrier (an `AddPlayerPacket` with the title as username and
a `SetEntityDataPacket` INVISIBLE/`PROP_NAMETAG` face, never a
`PlayerListPacket`, so the pause menu never sees it) — and every
mutation costs exactly one packet (`setFloatingTextTitle` /
`setFloatingTextBody` one metadata resync, `moveFloatingText` one
`MovePlayerPacket`). The full wire analysis — the era-84 metadata table,
why GenisysPro's 1.x constants (`DATA_SCALE=39`, flags 14/15/16) are
unportable to 84, and the tested/visual split — lives in
[floating-text.md](floating-text.md).

Events: the cancellable `PlayerInteractEntityEvent` (right-click /
use on an entity, wired in `Player::handleInteract`) and the existing
`EntityDamageEvent` / `EntityDamageByEntityEvent` pipelines cover the
interaction surface; the damage events carry the victim record identity
(`victimEid`/`victimType`) and the `EntityDamageByEntityEvent` carries
the damager entity.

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

The descriptor (`cs::PluginDescriptor`) is a pure C-ABI exchange: every
field is a pointer or a `{const char* const* items; uint32_t count}`
pair, so the server reads it identically no matter which compiler or CRT
configuration built the plugin — a mismatched library can never corrupt
the loader's discovery pass. The `CS_PLUGIN` macros assemble the lists —
plugin code never touches `PluginStringList` by hand. On Windows, build
the plugin with the SAME configuration as the server (the shipped SDK is
Release): the SDK's C++ classes carry MSVC-configuration-dependent
layouts, so a Debug-built plugin against a Release server is unsupported
and will misbehave inside its own object code.
