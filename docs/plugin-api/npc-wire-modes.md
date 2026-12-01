# NPC Wire Modes — protocol 84 analysis and the Genisys reference

*How CurseStone renders human NPCs on Minecraft PE 0.15.10 (protocol 84),
why the player face is the only channel that carries a custom skin, and
the entity face that never touches `PlayerListPacket` or
`AddPlayerPacket`.*

---

## 1. The two wire faces

A CurseStone NPC (`entity::NpcHuman`, the body behind `World::spawnHuman`
and `World::spawnHumanEntityFace`) is one server-side object with one
selectable **wire face**:

| | **Player face** (default) | **Entity face** |
|---|---|---|
| Spawn burst | `PlayerListPacket` ADD → `AddPlayerPacket` → `SetEntityDataPacket` → armor → `PlayerListPacket` REMOVE | one `AddEntityPacket` (inline metadata) → held item (`MobEquipmentPacket`) → armor (`MobArmorEquipmentPacket`) |
| Model | remote player body | the chosen mob's model (villager by default) |
| Custom skin | yes — the player-list ADD entry is the skin channel | no — the client renders its fixed mob texture |
| Pause-menu list | never stays (the burst REMOVE retires the row) | untouched by construction |
| Movement | `MovePlayerPacket` (the client's player mover) | `MoveEntityPacket` |
| NoAI ground settle | skipped (a remote player copy is server-driven) | applied (mob physics state) |
| Despawn | `RemoveEntityPacket` + a final list REMOVE | `RemoveEntityPacket` only |
| Entity id | real eid from the server counter | real eid from the server counter |
| Persistence | chunk roster row (`id="npc"`) | same row, plus a `FaceType` byte |

Both faces share the same object semantics: nametag, NoAI flag, damage
pipeline, `moveEntity`, `setEntityNameTag` / `setEntitySkin` /
`setEntityNoAi`, per-viewer `spawnEntityTo` / `despawnEntityFrom`, chunk
stream re-add with the `knowsMob` dedup, and the per-chunk roster
restore.

## 2. What Genisys actually does (the era reference)

Verified against the Genisys source at its 0.15.10 commit
(`iTXTech/Genisys` @ `c6ef55e97d`, 2016-10-04, `Info.php`
`CURRENT_PROTOCOL = 84`):

**`src/pocketmine/entity/Human.php` — `Human::spawnTo(Player $player)`:**

```php
if(!($this instanceof Player)){
    $this->server->updatePlayerListData($this->getUniqueId(), $this->getId(),
        $this->getName(), $this->skinId, $this->skin, [$player]);
}
$pk = new AddPlayerPacket();          // uuid, username, eid, pos, motion,
...                                   // yaw, yaw (TODO headrot), pitch,
$player->dataPacket($pk);             // held item, metadata blob

$this->sendLinkedData();
$this->inventory->sendArmorContents($player);

if(!($this instanceof Player)){
    $this->server->removePlayerListData($this->getUniqueId(), [$player]);
}
```

`src/pocketmine/Server.php` — `updatePlayerListData` builds a
`PlayerListPacket` TYPE_ADD, `removePlayerListData` a TYPE_REMOVE, and
`sendFullPlayerListData` iterates only `$this->playerList` (real
players). `Human::despawnFrom` sends just a `RemoveEntityPacket`.

**Three conclusions, all load-bearing:**

1. **Genisys uses `AddPlayerPacket` for human NPCs.** It does *not*
   avoid that packet — there is nothing to avoid it *with*. The
   distinction the protocol forces:
   - *hiding the NPC from the player list* is solved with the
     transient ADD → spawn → REMOVE burst (per viewer);
   - *not using the player spawn packet at all* is a different
     requirement, and on protocol 84 it costs you the custom skin (see
     §3).
   CurseStone's player face is the same shape, one burst per viewer:
   ADD → AddPlayer → metadata → armor → REMOVE. That REMOVE is why an
   NPC never appears in the pause-menu player list on this protocol.

2. **No human/player entity network id exists on protocol 84.** Every
   mob class in Genisys 0.15.10 declares a `NETWORK_ID`
   (Zombie 32, Villager 15, ...); `Human` and `Player` declare none, and
   `AddEntityPacket` has no way to reference the player model. The
   humanoid *models* the packet can render are mobs with fixed client
   textures (villager, zombie, stray, ...). A "player model through
   AddEntityPacket" would require an id the era client table does not
   define — inventing one is exactly what this codebase will not do.

3. **The player-list ADD entry is the ONLY skin channel.** Protocol 84
   has no SetSkinPacket; the client caches a skin per UUID from
   `PlayerListPacket` ADD entries (`[uuid, eid, name, skinId, skinData]`
   — `PlayerListPacket::encode`), and `Human::spawnTo` refuses any skin
   under 64·32·4 bytes because an empty or odd-sized blob in that entry
   kills the 0.15.10 client. Genisys's `FloatingTextParticle` proves the
   flip side: an `AddPlayerPacket` for a UUID that was never in the list
   still spawns the body (the client does not crash) — but nobody sees
   its skin, because the particle marks the body INVISIBLE and shows
   only the nametag.

## 3. Why the entity face cannot carry a custom skin

The entity face spawns the NPC through one plain `AddEntityPacket` —
real eid, real type id, inline metadata (nametag, show-nametag, NoAI,
invisible flag, leash pair), held item and armor riding the equipment
packets. Everything a plugin needs from an NPC works. What does not
work is the texture: protocol 84 delivers skins exclusively through the
player-list ADD entry (§2.3), and the entity face never touches that
packet by definition. The client therefore renders the mob model with
its own fixed texture.

That trade is the reason both faces exist and the entity face is
**opt-in**:

- Need a human body with a custom skin (a player look-alike)?
  `spawnHuman` / the player face — the burst REMOVE keeps the pause
  menu players-only, exactly like Genisys.
- Need an NPC that provably never generates player-list traffic or
  player spawn packets, and a mob body is acceptable? `spawnHumanEntityFace`
  / the entity face.

Blank or non-renderable `entityType` values resolve to the villager
(15) — the era NPC body whose renderer every 0.15.10 client proves (it
has its own spawn egg; ids outside the client table never reach the
wire). A garbage argument can never produce an invisible body.

## 4. API

Native (C++, the portable SDK):

```cpp
// Player face — the skinned human (signature unchanged):
int64_t spawnHuman(double x, double y, double z, const std::string& name,
                   const std::string& skinId = "", const std::string& skinData = "",
                   bool noAi = true);

// Entity face — never PlayerListPacket, never AddPlayerPacket:
int64_t spawnHumanEntityFace(double x, double y, double z, const std::string& name,
                             bool noAi = true, int32_t entityType = -1);
```

Lua (both Trusted):

```lua
local eid = w:spawnHumanEntityFace(x, y, z, "Guard", true)      -- villager body
local eid = w:spawnHumanEntityFace(x, y, z, "Brute", true, 32)  -- zombie body
```

The face rides persistence: the chunk roster row carries a `FaceType`
byte for entity faces (written only then, so every pre-entity-face row
keeps its exact bytes), and a body restores through the same face it
died with. Rows written before this feature restore as player faces.
A `FaceType` this build cannot render falls back to the villager at
load — a newer world's body stays visible instead of vanishing.

`entity::NpcHuman` carries the selector
(`entityFaceType()` / `setEntityFaceType()` / `isPlayerFace()`,
`PLAYER_FACE = -1`).

## 5. Header change and ABI

This feature changed public headers (`src/entity/NpcHuman.h`,
`src/world/World.h`, `src/plugin/api/Descriptor.h`,
`src/plugin/api/Bridges.h`) — justified per the API compatibility rules
(section 4 of CONTRIBUTING.md): a new plugin API surface cannot be
added from `.cpp` files alone, the old `spawnHuman` signature is
preserved verbatim, and the new method is purely additive. The E1010
ABI hash moved (the change touches `src/` headers); plugins built
against the previous SDK refuse to load until rebuilt — that is the
documented behavior of the hash gate, not a layout break.

## 6. What is tested automatically

`tools/npc_entity_face_check.py` (36 checks, two boots, a real
protocol-84 RakNet client that records every game packet the server
sends it):

- the entity-face spawn burst is exactly one `AddEntityPacket` (eid +
  type) with **no** `PlayerListPacket` and **no** `AddPlayerPacket` in
  the window;
- the player-face burst still rides ADD → AddPlayer → REMOVE, with the
  REMOVE uuid matching the ADD (the list row retires);
- `moveEntity` on an entity-face body rides `MoveEntityPacket`, and no
  `MovePlayerPacket` ever names its eid;
- removing an entity-face body sends `RemoveEntityPacket` with no list
  traffic; removing the player-face body still retires its list row;
- an explicit zombie face (32) reaches the wire as 32; type 9999
  resolves to the villager (15);
- region rows: entity faces carry `FaceType` 15/32, the player-face row
  keeps the legacy shape;
- after a restart the bodies restore through their own faces, each eid
  exactly once (no duplicates), nametag and NoAI intact, and the only
  list traffic is the viewer's own ADD plus the player-face body's
  ADD→REMOVE pair.

`tools/npc_persistence_check.py` (28 checks) keeps proving the player
face's chunk-roster persistence unchanged.

## 7. What needs a real-client visual check

An automated test proves the wire bytes, never the pixels. With a real
Minecraft PE 0.15.10 client, verify:

1. **Entity face, villager body**: the NPC is visible, humanoid, with
   the nametag above its head; the pause menu shows no NPC row.
2. **Entity face, zombie body** (`entityType = 32`): same, with the
   zombie model; held item and armor render if set.
3. **Player face**: the NPC still renders the custom skin, and the
   pause-menu player list still shows only real players (the burst
   REMOVE behavior — unchanged, but it is the face the pause-menu
   requirement was validated against).
4. **NoAI entity face**: no wing-flap / floating animation (the ground
   settle now applies to the mob-form body — it was skipped only for
   player-form ones).
5. **Chunk reload**: walk away until the chunk evicts, come back — one
   body, no duplicates, no ghost pair.
6. **Client skin-cache hygiene**: spawn and remove player-face NPCs
   repeatedly; no ghost entry stays in any player-derived UI.
