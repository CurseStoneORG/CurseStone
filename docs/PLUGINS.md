# CurseStone Plugin API

> The PMMP-style plugin API refactor (class-based `cs::Plugin` SDK,
> registries, dependency-ordered loading, trusted Lua) is documented in
> [plugin-api/README.md](plugin-api/README.md). This document remains
> the per-call reference for the Lua surface and the native SDK (C++).

CurseStone plugins come in two load types, distinguished by what an
operator puts into the `plugins/` folder:

| Load type | What is dropped into `plugins/` | Manifest | Runtime |
| --------- | ------------------------------- | -------- | ------- |
| **Folder** | `MyPlugin/` — a folder with a `plugin.yml` | `plugin.yml` | Bundled Lua 5.4 interpreter |
| **File** | `MyPlugin.so` / `MyPlugin.dll` — a bare shared library | none — the binary IS the plugin | Native C++ shared library |

The rules in one line each:

- **Lua plugins are folder plugins**: `plugins/<Name>/plugin.yml` with the
  entry script under `src/`.
- **C++ plugins are file plugins**: drop the compiled `.so` (Linux,
  Android, macOS) or `.dll` (Windows) directly into `plugins/`. No folder,
  no `plugin.yml`, nothing else — the server opens the library, reads the
  descriptor inside it and that is the whole identity.

The plugin API version is `CURSESTONE_API` in `src/CurseStone.h`
(currently `2.0.0`).

## Folder plugins (Lua)

```yaml
# plugins/MyPlugin/plugin.yml
name: MyPlugin          # identity; duplicates (case-insensitive) disable all copies
main: src/main.lua      # entry script inside src/
api: 2.0.0              # required server plugin API
version: 1.0.0
author: YourName
```

Entry `src/main.lua` must return a table with optional `onEnable` /
`onDisable`. The VM is sandboxed: no `io`, `os`, `package` or `debug`,
and per-plugin instruction/time limits trip a circuit breaker.

API surface (globals):

- `log.info/warn/error(msg)`
- `server.broadcast(msg)`, `server.players()`, `server.getPlayer(name)`
- `player.*` — message, tip, popup, kick, teleport, teleportWorld,
  getWorld, isOp, getHealth, setHealth, setPermission, hasPermission,
  giveItem, getHeldItem, setNameTag, getNameTag, setDisplayName,
  getDisplayName, getPosition, getRotation, setRotation, setMotion, kill
- `server.getWorld(name)` / `server.loadWorld(name, gen, [seed])` /
  `server.unloadWorld(name)` / `server.isWorldLoaded(name)` /
  `server.defaultWorld()` — world handles with `name`, `seed`,
  `dimension`, `generator`, `isDefault`, `getTime`, `setTime`, `getBlock`,
  `getBlockMeta`, `setBlock`, `fill`, `setBlocks`, `getBlocks`, `getSpawn`,
  `setSpawn`, `getPlayers`,
  `playerCount`, `isChunkLoaded` (chunk coords), `chunkCount`, `save`,
  `spawnParticle`, `spawnBlockParticles`, `spawnSplashParticles`,
  `playSound` (reference sound catalog), `levelEvent` (Trusted raw
  events), `spawnFloatingText`, `moveFloatingText`, `setFloatingText`,
  `setFloatingTextTitle`, `setFloatingTextBody`, `setFloatingTextVisible`,
  `setFloatingTextFollow`, `setFloatingTextFollowPlayer`,
  `setFloatingTextViewers`, `getFloatingTexts`, `removeFloatingText`,
  `spawnEntity`, `moveEntity`, `removeEntity`, `getEntity`, `getEntities`,
  `entityTypes`, `unload`. World names must be 1..64 letters, digits,
  `_` or `-` (they become directory names); generators are `normal`,
  `flat`, `nether`, `void` or `empty` (case-insensitive). New secondary
  worlds persist in `worlds/worlds.manifest` and reload on the next boot;
  unloading removes the entry.

### Building blocks from plugins

Every block write a plugin makes is visible to clients immediately —
`world.setBlock` refreshes all viewers of the cell with one
UpdateBlockPacket, so there is no "the block only appears after the chunk
re-loads" window. For WorldEdit-style volume work use the bulk write:

```lua
local w = server.defaultWorld()
local n = w.fill(x1, y1, z1, x2, y2, z2, 41, 0)  -- gold box between corners
-- n = cells actually written; -1 = volume above the vanilla cap (32768)
-- no-op cells (same id AND data) cost nothing; corners may be given in
-- any order; y is clamped into the world
```

Heavily modified chunks reach their viewers as one whole-chunk re-send
(one packet per 4096 cells), lightly touched chunks as per-block packets;
the box boundary gets the vanilla neighbor wake so liquids and sand meet
the new walls. `world.getBlockMeta(x, y, z)` reads the meta nibble back
(wood types, wool colors, facing). `player.getHeldItem(name)` returns
`id, meta, count, customName` (customName nil when unnamed) — how a tool
plugin identifies its own custom-named brush item.

Every block-construction coordinate accepts any number: `10`, `10.0` and
`10.5` all land on the FLOORED cell (the cell containing the point), and
the particle helpers anchor their bursts on the block center themselves —
pass plain cell coordinates. Only block/item ids must be whole numbers.

For undo snapshots and arbitrary cell lists (paste, brush stamps) use the
bulk pair — ONE call per op instead of one per cell:

```lua
local flat = w.getBlocks(x1, y1, z1, x2, y2, z2)  -- {id, meta, id, meta, ...}
-- row-major in the same y -> x -> z order fill writes; cold chunks are
-- forced resident first (a snapshot never reads phantom air); nil over cap
local n = w.setBlocks({x, y, z, 35, 14,  x, y + 1, z, 35, 14})
-- 5 numbers per cell; later entries override earlier ones; cells already
-- in the requested state cost reads only; returns cells written, -1 over cap
```
- `commands.register(name, opts, fn)`, `commands.reply(sender, msg)`
- `commands.registerAlias(alias, target)` — a shortcut: typing `/alias`
  dispatches `/target`. `target` is `"command"` or `"command with fixed
  args"`; whatever the sender typed is appended after the fixed ones
  (`commands.registerAlias("gmc", "gamemode 1")` turns `/gmc survival` into
  `/gamemode 1 survival`). Real commands always win — a name taken by a
  command or another alias is rejected (returns `false`), the target
  command's permission still gates the call, and the alias dies with the
  plugin (`/plugins reload` or unload drops it and may re-register it).
  The software itself ships the same kind of shortcuts as native aliases
  (`/ver`, `/about` → `/version`; `/pl` → `/plugins`; `/?` → `/help`;
  `/tp` → `/teleport`; `/gm` → `/gamemode`) — plugins can never
  unregister those, and an alias name that collides with one is rejected.
- `commands.unregisterAlias(alias)` — removes ONE alias THIS plugin
  registered earlier (onDisable-time cleanup, or re-pointing a shortcut).
  Native aliases and other plugins' aliases are out of reach; returns
  `true` only when an owned alias existed and is now gone.
- `events.on(name, fn)` — PlayerJoin, PlayerQuit, PlayerChat, PlayerMove,
  PlayerDropItem, PlayerItemHeld, BlockBreak, BlockPlace, EntityDamage,
  EntityDamageByEntity, EntityDeath, PlayerDeath, PlayerRespawn,
  PlayerBedEnter
  (alias `PlayerSleepInBed`), PlayerBedLeave, DoorToggle, PlayerInteract,
  InventoryOpen, InventoryClick, InventoryClose, WorldLoad (e.world name,
  e.dimension), WorldUnload (cancellable, e.world name)

`PlayerInteract` fires for every tap on a block, before the server acts —
`e.action` is `left_click_block`, `right_click_block`, `left_click_air` or
`right_click_air`; cancelling swallows the vanilla behavior (no break, no
placement, no chest open). The left-hand event covers every break gesture:
the desktop `START_BREAK` action packet fires it whatever face the client
reports, and a creative-mode touch tap — which reaches the server as a bare
`RemoveBlockPacket` with no face at all — fires it too (`e.face` is -1
then), so wand-style tools work identically on phones and desktops. A
removal the client already announced with `START_BREAK` fires it once
(the `START_BREAK` path), never twice.
- `scheduler.later/every/cancel`
- `data.read/write/exists/delete/list/loadYml/saveYml/loadJson/saveJson`
- `plugin.include/import/getResource/saveResource/listResources`

### Particles

Protocol 84 has no arbitrary-particle packet; particles travel inside
`LevelEventPacket` world events. The Lua world handles expose the three
event shapes the 0.15.10 client actually renders, plus floating text:

```lua
local w = server.defaultWorld()

-- one generic particle: evid = 0x4000 | type
w.spawnParticle(x, y, z, "heart", 1)   -- by name (32 names, see below)
w.spawnParticle(x, y, z, 2, 2)         -- or by raw id 1..32

-- block break burst + dig sound in one event (2001)
w.spawnBlockParticles(bx, by, bz, blockId, meta)

-- splash-potion shatter: colored swirl + glass smash sound (2002)
w.spawnSplashParticles(x, y, z, 0xFF0000)   -- 0xRRGGBB

-- one reference SOUND event (LevelEventPacket) to every viewer of the
-- position: the reference level/sound hierarchy (Genisys EVENT_SOUND_*
-- ids; the 0.15.10 client routes them through Level::handleLevelEvent).
-- `sound` is a catalog name ("random.click", "random.explode", ...) or
-- a decimal event id ("1051"); pitch packs on the wire as
-- (int)(pitch*1000), 0 = the client default playback rate.
w.playSound(x, y, z, "random.orb")          -- XP pickup sound
w.playSound(x, y, z, "random.explode", 1.2) -- slightly higher pitch
-- the whole catalog (same names playSound / player.playSound accept):
sounds.list()                               -- { {id=1000,name="random.click"}, ... }
-- a sound for ONE player only (targeted LevelEventPacket):
player.playSound("Steve", x, y, z, "random.levelup")
-- Trusted raw escape hatch: arbitrary reference event id + payload
w.levelEvent(3001, x, y, z, 95000)          -- e.g. the weather rain strength

-- floating text (FloatingTextParticle): ONE invisible fake-player
-- carrier whose nametag is the whole text (this client era draws
-- nametags only on player entities, and protocol 84 has no text
-- particle). The Genisys tag model: the first '\n' line is the TITLE
-- and the rest the BODY, and the client stacks them itself, so a text
-- costs one entity no matter how many lines it carries. Returns the
-- entity id, or nil at the per-world cap (128/world).
local id = w.spawnFloatingText(x, y, z, "Welcome\n§7to the hub", 200)
w.moveFloatingText(id, x, y + 1, z)         -- one MovePlayerPacket
w.setFloatingText(id, "New title\n§anew body") -- one metadata packet resyncs
w.setFloatingTextTitle(id, "Top")           -- Genisys setTitle: one metadata packet
w.setFloatingTextBody(id, "§7lines below")  -- Genisys setText: one metadata packet
w.setFloatingTextVisible(id, false)         -- hide: one Remove per viewer
w.setFloatingTextVisible(id, true)          -- show: the audience re-arms now
w.setFloatingTextFollow(id, entityEid)      -- tag rides above an entity/mob
w.setFloatingTextFollowPlayer(id, "Steve")  -- tag rides above a player
w.setFloatingTextViewers(id, {"Steve"})     -- allow list; nil = everyone
for _, t in ipairs(w.getFloatingTexts()) do -- {id,x,y,z,text,title,body,visible,follow}
end
w.removeFloatingText(id)                    -- one RemoveEntityPacket
```

`spawnFloatingText(x, y, z, text, [ttlTicks])`: `ttlTicks > 0` despawns
automatically after that many ticks, `0` keeps the text until
`removeFloatingText` (entity ids do not survive restarts). The title is
capped at 128 chars and the whole pair at 512; the invisible carrier
hangs 1.62 below the text line so the nametag anchor lands at the
requested spot.

`setFloatingText(id, text)` replaces the content with the same
multi-line model (first line = title, rest = body). Only the nametag
moves on the wire: one SetEntityDataPacket resyncs every viewer — an
animated title costs one packet per step, not a respawn.
`setFloatingTextTitle` / `setFloatingTextBody` replace one half of the
Genisys pair and cost at most the same one metadata packet.

`getFloatingTexts()` returns `{id,x,y,z,text,title,body,visible,follow}`
tables ordered by entity id (`text` is the whole nametag with `\n`
separators; `follow` is the anchored entity id or 0).

#### Tag types (all ride the same one-carrier model)

| Type | Call | Wire cost |
| ---- | ---- | --------- |
| Static | `spawnFloatingText` (default) | one fixed spawn pair |
| Follower | `setFloatingTextFollow(id, eid)` / `...FollowPlayer(id, name)` | one MovePlayerPacket only when the target moves past 0.15 blocks; auto-removed when the target despawns |
| Filtered | `setFloatingTextViewers(id, {"A", "B"})` (nil = everyone) | none — only listed players are ever served |
| Hidden | `setFloatingTextVisible(id, false)` / `true` | one Remove per viewer to hide; the show re-arms immediately |
| Expiring | `spawnFloatingText(..., ttlTicks)` | none — the scheduler despawns it |

Viewer churn reconciles once per second: players that join or walk into
render range receive the text, players that walk out, quit or switch
worlds stop rendering it — the same canSeeBlock audience every other
world broadcast uses. Between syncs the only per-tick cost of a text is
none: spawn, move, re-text and removal are the only packet moments.

#### Why this cannot hurt the FPS

- One text = one entity whose only visible part is its nametag: the
  client cost is a player nametag, and the 128/world cap bounds the
  worst case.
- Every packet is cached per text and shared by every viewer — a
  re-text is ONE metadata packet for everyone, a move ONE move packet.
- Spawn faces rebuild lazily (dirty flag): a stream of moves or re-texts
  never rebuilds what no viewer is reading.
- Follower texts resync past a 0.15-block threshold only; a still target
  costs zero packets per tick.
- The follow pass and the viewer sync touch only their subset: a world
  without floating texts pays nothing, and follow texts cost nothing
  while their target stands still.

`data` payload per particle family (each particle type owns its packing
in its own file under `src/world/particle/`):

- `smoke`, `white_smoke`, `ink`, `critical`, `heart`, `redstone` — scale /
  lifetime integer (`0` is the client default)
- `dust`, `mob_spell`, `mob_spell_ambient`, `mob_spell_instant` — packed
  ARGB (`0xFF______` is sent for splash; for spell types use the plain
  RGB passed in `data`)
- `item_break` — item packing `(itemId << 16) | damage`; the item id must
  be a registered item (stick is 280, so `280 * 65536`). Payloads the
  client cannot render — item id 0 (what the old low-bits packing
  produced) or unregistered ids — return `false`: they crash the
  0.15.10 renderer.
- `terrain` — block packing `(meta << 8) | id`; air (id 0) returns
  `false` for the same reason.
- everything else — `0`

Payloads a client cannot render never reach the wire: `spawnParticle`
returns `false` instead of broadcasting, so a bad `data` can never crash
a player.

Full name list: `bubble critical smoke explode white_smoke flame lava
large_smoke redstone item_break snowball_poof large_explode huge_explode
mob_flame heart terrain town_aura portal water_splash water_wake
drip_water drip_lava dust mob_spell mob_spell_ambient mob_spell_instant
ink slime rain_splash villager_angry villager_happy enchantment_table`.
Unknown names / ids return `false` and never raise.

A folder whose `main` points at a `.so`/`.dll` is **not** loaded: native
plugins are bare files now, and the log explains the migration (move the
library into `plugins/`, delete the manifest).

### Entities (standing mobs)

World handles expose the mob registry the creative spawn eggs use. A
spawned mob has no AI and no physics: it spawns exactly where the caller
puts it and stays there. Cost is three packets in its whole lifetime —
one AddEntityPacket on spawn, one MoveEntityPacket per move, one
RemoveEntityPacket on removal — with no per-tick entry in the world loop,
and viewers that stream its chunk later (joins, walk-ins) receive it from
the chunk stream, deduplicated per client.

```lua
local w = server.defaultWorld()

local eid = w:spawnEntity("zombie", x, y, z)      -- name or raw id (see below)
w:spawnEntity("cow", x, y, z, 90.0)               -- + yaw
w:moveEntity(eid, x, y + 1, z)                    -- one MoveEntityPacket
local e = w:getEntity(eid)                        -- {id,type,name,x,y,z,yaw,pitch}
for _, m in ipairs(w:getEntities()) do ... end    -- every standing mob
w:removeEntity(eid)                               -- despawn
w:entityTypes()                                   -- name -> protocol-84 id map
```

`type` accepts the canonical lowercase names — `chicken cow pig sheep
wolf villager mooshroom squid rabbit bat ocelot horse donkey mule
skeleton_horse zombie_horse zombie creeper skeleton spider
zombie_pigman slime enderman silverfish ghast lava_slime magma_cube
blaze zombie_villager witch stray husk wither_skeleton` — or their
protocol-84 network id (10..48 range above; on this protocol the spawn
egg aux value IS the id). Common aliases (`mushroom_cow`, `pigman`,
`cat`, `magma`, ...) resolve too. Unknown names/ids, out-of-height
positions and the per-world cap (256) return `false` and never raise.
Every id in the registry has its own egg in the 0.15.10 creative
inventory, which is what makes the client's renderer for it
client-verified — ids outside the registry never reach the wire.

Entity ids do not survive restarts, like floating text ids — but the
mobs themselves do: they are chunk state, stored inside the world's
region files (each chunk's `Entities` NBT list in
`worlds/<world>/region/r.X.Z.mca`). Every full save point (shutdown,
`/save`, world unload, the autosave's level-dat pass) folds the mobs of
every changed chunk back into its entity list, and each chunk restores
its bodies the moment it loads — at the saved position/rotation with
the saved health (a plugin-raised max health survives too). Dying
bodies and dead health values are never saved, so a restart cannot
resurrect a corpse mid-animation. Because the ids are re-allocated
whenever a chunk loads, a plugin must not store an eid across a
restart — re-resolve entities through `getEntities()` / `getEntity()`
instead.

#### Mob combat and health

Mobs carry vanilla-shaped health (each registry id has its era max — a
zombie 20, a rabbit 3) and take damage through one pipeline used by every
source: player melee (InteractPacket), arrows, and the plugin
`damageEntity` call. Each hit fires the cancellable `EntityDamage`
/ `EntityDamageByEntity` events (mob victims surface as `e.entity =
"eid:N"` plus `e.entityName`/`e.entityType`, player victims as their
name), broadcasts the red hurt flash to the chunk viewers, applies era
knockback (a client motion packet plus a server-side AI carry-over) when
an attacker drives the hit, and a lethal blow runs the death sequence:
`EntityDeathEvent`, the vanilla drop table (rotten flesh, beef, feathers,
gunpowder, ...), the death animation for ~1 second, then the record
despawns. Dying bodies take no further damage and reject direct health
writes; death itself is not cancellable — cancel the damage event instead.

```lua
local eid = w:spawnEntity("zombie", x, y, z)
print(w:getEntityHealth(eid), w:getEntityMaxHealth(eid))   -- 20  20
w:setEntityMaxHealth(eid, 40)                              -- raises the ceiling
print(w:damageEntity(eid, 5))                              -- "hurt" | "killed" | "cancelled"
w:setEntityHealth(eid, 1)                                  -- direct write, clamped
w:damageEntity(eid, 999)                                   -- "killed" → drops + death anim

events.on("EntityDamageByEntity", function(e)
  if e.entityName == "zombie" and e.amount > 5 then
    e.cancel()                    -- the hit never lands: no flash, no knockback
  end
end)
events.on("EntityDeath", function(e)
  print(e.entity .. " (" .. e.entityName .. ") died by " .. e.cause)
end)
```

`damageEntity`'s cause argument accepts the lowercase names the damage
events emit (`"fall"`, `"projectile"`, ...), a numeric `events.CAUSE`
constant, or nothing for `"entity_attack"`.

## Native plugins (C++ SDK)

### Structure

A native plugin is a class-based shared library built against the
`cursestone::sdk` CMake package. The descriptor the `CS_PLUGIN` macro
stamps IS the manifest: there is no `plugin.yml` for native plugins.

```cmake
find_package(CurseStone 1.0 REQUIRED)
add_library(MyPlugin SHARED src/MyPlugin.cpp)
target_link_libraries(MyPlugin PRIVATE cursestone::sdk)
set_target_properties(MyPlugin PROPERTIES PREFIX "")   # MyPlugin.so, not libMyPlugin.so
target_compile_definitions(MyPlugin PRIVATE
    CURSESTONE_ABI_HASH="${CurseStone_ABI_HASH}")
```

```cpp
#include "cursestone/Plugin.h"

class MyPluginImpl : public cs::Plugin {
  public:
    bool onLoad() override {
        getServer()->getEventManager()->listen<cursestone::event::player::PlayerJoinEvent>(
            this, [this](cursestone::event::player::PlayerJoinEvent& ev) {
                if (ev.player)
                    ev.player->sendMessage("welcome!");
            });
        return true;
    }
    bool onEnable() override { return true; }
    void onDisable() override {}
};
CS_PLUGIN(MyPluginImpl, "MyPlugin", "1.0.0", "YourName")
```

Drop the produced `MyPlugin.so` (Linux) or `MyPlugin.dll` (Windows) into
`plugins/`. The file stem owns the private data folder
(`data_pl/<stem>/`) and doubles as the fallback display name. The
descriptor `name` must be unique per server.

The full class surface (Server, World, Player, Entity/Living/Human,
events, scheduler, commands, registries) is documented in
[plugin-api/native-sdk.md](plugin-api/native-sdk.md); the worked C-ABI
migration table lives in [plugin-api/migration.md](plugin-api/migration.md).

A library that exports NO SDK entry symbols (for example an old legacy
C ABI v1 build — that ABI was removed) is refused at load with the
actionable diagnostic 1008: "this .so is not a CurseStone SDK plugin;
rebuild it against cursestone::sdk".

### Data folder

Every loaded plugin gets `<server>/data_pl/<stem>/` created at load. The
`data.*` group is jailed to it: relative paths only, no `..`, no
backslashes. The Lua sandbox uses the same root, keyed by folder name.

### Rules and guarantees

- **API + ABI hash**: the descriptor carries the `CURSESTONE_API` the
  plugin was built against and the hash of the SDK headers (both stamped
  by `CS_PLUGIN`). An incompatible API claim or a hash mismatch refuses
  the load with a diagnostic naming both sides (codes 1002 / 1010).
- **Threading**: every hook (events, tasks, commands) runs on the main
  thread. Never block inside a hook.
- **Safety**: the library opens with `RTLD_LOCAL` (symbol-isolated from
  other plugins); hooks are wrapped so an exception is logged, not
  fatal; plugin commands are removed from the CommandMap BEFORE the
  library closes (`/plugins reload` can never call a pointer from a
  `dlclose()`d library).
- **Permissions** mirror the Lua `commands.register` vocabulary.

## Commands

- `/plugins` — lists every plugin; native ones show a `[C++]` tag.
- `/plugins reload` — disables, unloads (dtor runs `onUnload`, library
  closed) and re-scans the folder (folders for Lua, bare files for C++),
  all on the main thread.

## Reference examples

The portable SDK ships minimal plugin sources in `sdk/examples/`
(`Hello.cpp`, `FloatingText.cpp`, `PluginNpc.cpp`): compile one with
`sdk/build.sh` (see `sdk/README.md`), then drop the produced `.so` /
`.dll` directly into `plugins/`.
