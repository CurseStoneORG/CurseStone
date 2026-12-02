# Plugin API 2.0.0 — the legacy C ABI v1 is removed

CurseStone plugin API generation 2.0.0 (`CURSESTONE_API` moved from
1.0.3 to 2.0.0: major, breaking).

### Removed
- The legacy C plugin ABI v1: the pure-C header (`NativeAPI.h`, the
  `CsPluginVTable` / `CsPluginApi` pointer tables, `CS_PLUGIN_ENTRY` /
  `CurseStonePlugin_entry`), its loader (`NativePlugin`,
  `NativeCommand`) and the reference plugin (`plugins/HelloNative/`,
  the `cursestone-example-plugin` target) are gone. There is no shim:
  a bare library without the SDK entry symbols is refused at load with
  the actionable diagnostic 1008 ("this .so is not a CurseStone SDK
  plugin; rebuild it against cursestone::sdk").

### Migration
- Port to the class-based SDK: link `cursestone::sdk`, subclass
  `cs::Plugin`, stamp `CS_PLUGIN`. The worked table lives in
  `docs/plugin-api/migration.md`; the ported example is
  `plugins/HelloCpp/`.

### Also in this generation (additive, F1..F10)
- The exported SDK: `cs::Server` facade, events with priorities, the
  register() registries, packet hooks, inter-plugin services, trusted
  Lua, ABI-hash validation, the complete entity/item/block class API
  with entity factories, and the `<cursestone/core/...>` real-class
  header mirror for external plugins.

### Generic entity engine (this branch, breaking)
- The specialized NPC system is removed from the core:
  `entity::NpcHuman`, the `PlayerFace`/`EntityFace` selector
  (`isPlayerFace` / `entityFaceType` / `PLAYER_FACE`),
  `World::spawnHuman()`, `World::spawnHumanEntityFace()`, the `NpcRow`
  storage struct and its `encodeNpcRowBlob()` / `decodeNpcRowBlob()`
  route. There is no renamed replacement: the responsibilities moved to
  the generic layers.
- Plugins build NPCs themselves: an `entity::Human` body (plain or
  subclass) handed to `World::spawnEntityObject(obj, wireType, kind, x,
  y, z, yaw, pitch)` — the ONE generic creation path, with starting
  yaw/pitch (defaults 0.0f, persisted). The registry's
  `EntityWireKind` picks the wire face (`HumanNpc` = the protocol-84
  player-list burst, the only channel that renders a custom skin; `Mob`
  = one plain `AddEntityPacket` whose model is `wireType`).
- Persistence is one generic entity row (`MobChunkCodec::PersistedMob`);
  the NPC-only storage route is gone. Rows carry the object fields as
  optional tags and vanilla rows keep byte-identical output. The
  experimental pre-generic NPC rows (`id="npc"`) are not decoded: the
  specialized NPC system was internal development-team work, never a
  published release feature, so its dev-era rows need no compatibility
  reader — they are dropped at load and the roster rewrites without
  them on the next save.
- FIXED: custom skins turning into `Standard_Custom` after a chunk
  reload or restart. Skin data is binary RGBA with 0x00 bytes, which
  the old `TAG_String` round trip truncated at the first null; the
  codec now writes `SkinData` as a `TAG_BYTE_ARRAY` (exact bytes, exact
  size) and reads the legacy string channel back, letting the restore's
  wire-size check decide its fate.
- NEW: `Player::getPlayerSkin()` — a `PlayerSkinView` (`std::string_view`
  id + data over the player's own storage, zero copies, lifetime
  documented). The legacy `skinId()` / `skinData()` getters stay.
- Lua (BREAKING): `world.spawnHuman` / `world.spawnHumanEntityFace`
  bindings removed; Lua keeps the generic entity surface (`spawnEntity`,
  `entityObject`, `get/setEntitySkin`, `setEntityNameTag`,
  `setEntityNoAi`, `moveEntity`, `removeEntity`). Human NPC
  implementations are an SDK (C++) capability.
- The portable SDK example `NpcEntityFace.cpp` is replaced by
  `PluginNpc.cpp` (both wire shapes on the generic APIs + skin reuse).
- E1010: the ABI hash moved (public headers changed); plugins built
  with the previous SDK rebuild against the new one.
