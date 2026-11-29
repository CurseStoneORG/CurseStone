# Registries — what a plugin can ADD

The registries are where a plugin adds things the software does not
ship. The core CONSULTS them in its normal code paths instead of asking
fixed lists only; built-in tables always win collisions. Every entry
carries its owner (the plugin), and entries that are safely removable
die with the plugin on disable / `/plugins reload`.

| Registry | Register (native) | Register (Lua) | Consulted by | Lifetime |
| -------- | ----------------- | -------------- | ------------ | -------- |
| Entity types | `cs::registries::registerEntityType(id, name, aliases, maxHealth)` (data-only) or the F10 factory overload with `EntityFactory` + `EntityWireKind` | `registries.registerEntity(...)` | `spawnMob` / `world:spawnEntity` construct through the factory when one is registered | removable — live bodies despawn with the plugin |
| Items | `cs::registries::registerItem(std::unique_ptr<Item>)` | `registries.registerItem(id)` | `Item::get(id)` | survives (flyweight map, first-match wins on reload) |
| Blocks | `cs::registries::registerBlock(std::unique_ptr<Block>)` | — | `Block::get(id)` | survives (flyweight map) |
| Recipes | `cs::registries::registerRecipe(std::unique_ptr<Recipe>)` | — | CraftingManager's match functions | server lifetime |
| Generators | `cs::registries::registerGenerator(name, factory)` | — | `Server::normalizeGenerator` + World's generator selection | removable |
| Effects | `cs::registries::registerEffect(id, name)` | `registries.registerEffect(id, name)` | `isValidEffectId` (vanilla 1..23 built in) | removable |
| Commands | `cs::registries::registerCommand(plugin, unique_ptr<Command>)` | `commands.register(...)` | the CommandMap | removed before the library closes |
| Services | `cs::registries::registerService(plugin, name, shared_ptr<void>)` | — | `getService` / `getServiceAs<T>` | removable (retired with the owner) |
| Packet hooks | `cs::registries::enablePacketHooks(plugin)` | `registries.enablePacketHooks()` | the fire points (one atomic load when disarmed) | armed until the owner disables |

## Entity factories (F10)

The data-only registration above makes the type NAME and HEALTH table
reachable (spawn eggs, Lua `world:spawnEntity` by name, damage rules).
The F10 overload makes the type SPAWNABLE with a plugin-built body:

```cpp
cs::registries::registerEntityType(
    this, 95, "npcdemo_greeter", {}, 30.0f,
    [](cursestone::world::World* w) -> std::shared_ptr<cursestone::entity::Entity> {
        return std::make_shared<MyGreeter>(0, w);
    },
    cs::registries::EntityWireKind::HumanNpc);
```

- The factory is `World* -> shared_ptr<Entity>`; the core calls it on
  EVERY spawn of the id (`world->spawnMob(id, ...)` from the SDK, Lua
  `world.spawnEntity`, egg paths) and stamps the runtime id onto the
  body, so `obj->runtimeId()` is always the wire identity.
- `EntityWireKind` chooses the spawn face: `Mob` rides AddEntityPacket
  with the plugin metadata (nametag, NoAI, invisible), `HumanNpc` rides
  the player-list + AddPlayerPacket face (nametag + skin from the Human,
  held item in the spawn packet, armor after it) and moves through
  MovePlayerPacket, `Item` rides AddItemEntityPacket carrying the
  `EntityItemDrop` payload (`setItem(id, meta, count)`).
- The record that carries the body is transient: it never persists, and
  the object dies with the plugin — `removeOwner` despawns every live
  body of the plugin's factory types BEFORE the type (and its class)
  vanishes.
- The per-viewer surface mirrors PMMP: `world->spawnEntityTo(eid,
  player)` / `world->despawnEntityFrom(eid, player)`,
  `world->setEntityNameTag(eid, tag)` (live wire resync),
  `world->entityObject(eid)` / `world->entityObjects()` for the bodies.

## Collision rules

- Entity types: a plugin id may not shadow a vanilla network id
  (10..48) or another plugin's name/alias. Ids without a 0.15.10 spawn
  egg have no egg — the client renders what the registry accepts, but
  the creative inventory is vanilla-only (documented client-verified
  limit).
- Generators: names colliding with `normal` / `flat` / `nether` /
  `void` / `empty` are refused.
- Effects: ids inside the vanilla 1..23 range are refused for custom
  registrations.
- Services: one owner per name (case-insensitive).

## Command registration details

`cs::registries::registerCommand` wraps the plugin-authored
`cursestone::Command` subclass in an adapter owned by the registering
`PluginBase`. That is what makes `/plugins reload` and shutdown remove
the command BEFORE the plugin library is `dlclose()`d — the dangling
command was a real crash before the adapter existed.

## Packet hooks

Arming requires BOTH gates (see [events.md](events.md)): the operator's
`settings.plugin-packet-hooks: true` and the plugin's explicit
`enablePacketHooks()` call. Refusals log a warning; the armed state is
queryable with `packetHooksArmed()`.
