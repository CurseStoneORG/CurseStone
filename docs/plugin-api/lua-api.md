# The Lua API

A Lua plugin is a folder: `plugins/<Name>/plugin.yml` with the entry
script under `src/`. The VM is Lua 5.4, opened per plugin.

```yaml
# plugins/MyPlugin/plugin.yml
name: MyPlugin
main: src/main.lua
api: 1.0.3
version: 1.0.0
author: YourName
trusted: true        # OPTIONAL — see the sandbox section
depend: [OtherPlugin]       # hard dependency (same graph as natives)
softdepend: [ChatTools]     # soft ordering
loadBefore: [Motd]          # ordering hint
```

The entry script returns a table with optional `onEnable` / `onDisable`.

## Where the surface comes from (F13)

Every method you call below — the `log`/`server`/`player`/`scheduler`/
`plugin`/`data`/`commands`/`registries`/`events` globals and the world /
player / entity handles — is generated from ONE descriptor
(`src/plugin/api/Descriptor.h`): the build turns each row into the Lua
binding, the LuaLS stub, the API docs and the parity test input.
`Trusted` rows are HIDDEN from sandboxed VMs (absent, not stubbed); see
[descriptor.md](descriptor.md) for the grammar and the short list of
deliberately hand-written pieces.

## Sandbox vs trusted

DEFAULT (sandboxed): only the safe libraries open (`base`, `string`,
`table`, `math`, `utf8`); `io`, `os`, `package` and `debug` never exist,
`dofile`/`loadfile`/`load` are removed, and a per-call instruction/time
circuit breaker trips on runaway code (the plugin is disabled with a
diagnostic).

`trusted: true` in plugin.yml: the operator's explicit opt-out. The VM
opens the FULL standard library and runs WITHOUT the breaker; a warning
line says so once. Trust the file like you trust the operator seat.

## Events

```lua
events.on("PlayerJoin", function(e)
    log.info("join: " .. e.player)
    -- e.cancel()            -- cancellable events only
end)

-- priority + ignoreCancelled (LOWEST / LOW / NORMAL / HIGH / HIGHEST /
-- MONITOR), dispatched through the SAME core bus the natives use:
events.on("EntityDamage", function(e)
    if e.amount > 10 then e.cancel() end
end, "HIGHEST", true)
```

Event names and fields: see [events.md](events.md).

## Plugin-defined custom events

An event name the core does not know becomes a plugin-defined custom
event (VM-local):

```lua
events.on("MyReady", function(e)
    log.info("ready, stage=" .. tostring(e.stage))
end)

events.fire("MyReady", { stage = 1 })   -- table by reference: handlers
                                        -- see each other's mutations
```

## Commands

```lua
commands.register("greet", { description = "Say hi", permission = "" }, function(sender, args)
    commands.reply(sender, "hi " .. sender)
end)
```

Permission vocabulary: `""` public, `"op"` operators + console, any other
string a permission node. Aliases (`commands.registerAlias`) behave like
the native map's.

## The `registries` table (same store the natives write)

```lua
registries.registerEntity(91, "lua_bot", { "lbot" }, 25)  -- id, name, aliases, max health
local ok = registries.registerItem(300)                    -- simple custom item
registries.registerEffect(40, "plugin_glow")               -- custom effect id
registries.enablePacketHooks()                             -- needs the operator flag too
```

Everything registered is consulted by the core: `world:spawnEntity
("lua_bot", ...)` resolves through the same registry the native
`spawnMob` uses. Registrations retire automatically when the plugin is
disabled. Generators and recipes are native-only (a generator needs a
C++ factory; recipes need C++ ItemStack construction).

## Entities and NPCs (F10)

Lua drives the same entity object layer the native SDK uses. The core
NPC is `world.spawnHuman` — a named, skinned Human body with NoAI:

```lua
local w = server.defaultWorld()
local eid = w:spawnHuman(8.5, 64.0, 8.5, "Guard", "Standard_Custom", "", true)
w:setEntityNameTag(eid, "The Guard")
w:lookAt(eid, 0.0, 64.0, 0.0)
local skin = w:getEntitySkin(eid)   -- { id = ..., data = ... }
w:setEntityNoAi(eid, false)         -- live metadata resync
```

- The skin pair is RESOLVED at the spawn: an empty (or odd-sized)
  `skinData` becomes the server's canonical default texture — an
  8192-byte RGBA blob the 0.15.10 client actually parses. Never ship an
  empty one yourself: the blob rides the player-list ADD entry as the
  texture the client renders the body from, and an empty one crashes
  the whole client the moment the NPC spawns. `getEntitySkin` reads the
  resolved pair back.
- The name the wire carries (player-list entry + AddPlayer username) is
  the nametag with control characters stripped — `{n}`-style newlines
  never ride it. The FULL tag (formatting codes and newlines included)
  stays in the nametag metadata the client renders above the head, so
  `&x` codes and `{n}` behave exactly as SetNpc-style plugins expect.

The second wire face avoids both player packets entirely —
`world.spawnHumanEntityFace(x, y, z, name [, noAi [, entityType]])`
spawns the same NPC through one plain `AddEntityPacket` (a real entity
id, nametag, NoAI, damage, chunk-roster persistence; never a
player-list entry, never an AddPlayerPacket, so the pause menu is
untouched by construction). The model is the `entityType` mob's fixed
client texture (villager 15 by default, any id the 0.15.10 client
renders — `32` for a zombie body); a custom skin has no wire channel on
this face, because protocol 84 delivers skins only through the
player-list ADD entry. The full protocol analysis and the trade-offs
live in [npc-wire-modes.md](npc-wire-modes.md).

```lua
local eid = w:spawnHumanEntityFace(12.5, 64.0, 12.5, "Sentinel", true, 32)
w:setEntityNameTag(eid, "The Sentinel")   -- live metadata resync
```

- `world.spawnEntity(typeOrName, x, y, z)` also spawns FACTORY types a
  native plugin registered — the core constructs their C++ bodies and
  hands them out through the same path.
- Per-viewer control: `world.spawnEntityTo(eid, playerName)` /
  `world.despawnEntityFrom(eid, playerName)`.
- Interaction: `events.on("PlayerInteractEntity", function(e) ... end)`
  fires when a player right-clicks an entity (fields `targetEid`,
  `targetType`, `hasBody`); cancelling it swallows the interaction.
  Melee hits ride the existing `EntityDamage`/`EntityDamageByEntity`
  events.
- The pre-existing per-eid functions (`getEntity`, `getEntities`,
  `getEntityHealth`, `setEntityHealth`, `damageEntity`, `moveEntity`,
  `removeEntity`) are unchanged.

## Floating text (the Genisys tag)

`world.spawnFloatingText(x, y, z, text [, ttlTicks])` plants a
multi-line floating text: one invisible fake-player carrier — an
`AddPlayerPacket` plus a `SetEntityDataPacket` INVISIBLE/nametag face,
never a `PlayerListPacket`, so the pause menu never sees it. The first
line is the title, the `'\n'`-separated rest is the body the client
stacks below it; every mutation costs exactly one packet.

```lua
local id = w:spawnFloatingText(8.5, 70.0, 8.5, "Welcome\n§7to the hub")
w:setFloatingText(id, "New top\n§anew body")  -- one metadata packet
w:setFloatingTextFollowPlayer(id, "Steve")    -- tag rides above a player
w:setFloatingTextVisible(id, false)           -- hide: one Remove per viewer
w:removeFloatingText(id)
```

The full surface (`setFloatingTextTitle` / `setFloatingTextBody` /
`setFloatingTextViewers` / `getFloatingTexts`, TTL, the 128-per-world
cap) and the wire analysis — the era-84 metadata table and why
GenisysPro's 1.x constants are unportable to protocol 84 — live in
[floating-text.md](floating-text.md); the per-call reference is in
`docs/PLUGINS.md`.

## Data, scheduler, worlds, players

`data.*` (jailed to the plugin folder), `scheduler.later/every/cancel`,
`server.*`, `player.*` and the world handles (`world:setBlock`,
`world:spawnEntity`, particles, floating text, ...) keep their
established surface — see `docs/PLUGINS.md` for the full per-call
reference; this document only covers what F8 changed.
