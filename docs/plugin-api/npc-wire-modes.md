# NPC Wire Modes — protocol 84 analysis and the Genisys reference

*How plugins render human NPCs on Minecraft PE 0.15.10 (protocol 84) with
the generic entity APIs, why the player face is the only channel that
carries a custom skin, and the mob face that never touches
`PlayerListPacket` or `AddPlayerPacket`. CurseStone ships no NPC class of
its own: a plugin builds an `entity::Human` body (plain or subclassed)
and picks the wire face through the registry's `EntityWireKind`.*

---

## 1. The two wire faces

A plugin NPC is one server-side entity object with one selectable **wire
face**, chosen at creation through `cs::registries::registerEntityType`
(factory + kind) or `World::spawnEntityObject(kind, ...)`:

| | **Player face** (`EntityWireKind::HumanNpc`) | **Mob face** (`EntityWireKind::Mob`) |
|---|---|---|
| Spawn burst | `PlayerListPacket` ADD → `AddPlayerPacket` → `SetEntityDataPacket` → held item + armor → `PlayerListPacket` REMOVE | one `AddEntityPacket` (inline metadata; model = the record's type id) → held item (`MobEquipmentPacket`) → armor (`MobArmorEquipmentPacket`) |
| Model | remote player body | the chosen mob's model (e.g. villager 15, zombie 32) |
| Custom skin | yes — the player-list ADD entry is the skin channel | no — the client renders its fixed mob texture |
| Pause-menu list | never stays (the burst REMOVE retires the row) | untouched by construction |
| Movement | `MovePlayerPacket` (the client's player mover) | `MoveEntityPacket` |
| NoAI ground settle | skipped (a remote player copy is server-driven) | applied (mob physics state) |
| Despawn | `RemoveEntityPacket` + a final list REMOVE | `RemoveEntityPacket` only |
| Entity id | real eid from the server counter | real eid from the server counter |
| Persistence | chunk roster row (`Kind = 2`, human body) | same generic row (`Kind = 1`), the mob id rides `type` |

Both faces share the same object semantics: nametag, NoAI flag, damage
pipeline, `moveEntity`, `setEntityNameTag` / `setEntitySkin` /
`setEntityNoAi`, per-viewer `spawnEntityTo` / `despawnEntityFrom`, chunk
stream re-add with the `knowsMob` dedup, and the per-chunk roster
restore. A human body keeps its held item and armor on BOTH faces
(one shared equipment builder).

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
   ADD → AddPlayer → metadata → equipment → REMOVE. That REMOVE is why
   an NPC never appears in the pause-menu player list on this protocol.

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

### 2.1 The four Genisys mechanisms, answered from the source

Read at `iTXTech/Genisys` `c6ef55e97d` (where protocol 84 landed) and
re-checked at `c4632558`, the last commit of its 0.15.10 era — the two
differ only in moving the skin-size guard to the head of `spawnTo` and
adding `FloatingTextParticle` getters; every wire shape below is
identical in both commits.

1. **How `Human::spawnTo` transmits a custom skin.** The skin never
   rides `AddPlayerPacket` — protocol 84 has no skin field in it. The
   list entry carries it: `updatePlayerListData(...)` (a
   `PlayerListPacket` TYPE_ADD with `[uuid, eid, name, skinId,
   skinData]`) goes out first, then the `AddPlayerPacket` copy renders
   the body from the skin the client just cached for that UUID, then
   armor, then the entry is retired. `spawnTo` also refuses any skin
   under `64*32*4` bytes (at `c4632558`: `logException` + `close()`) —
   an empty blob in that entry is exactly what kills the 0.15.10 client.
2. **How `updatePlayerListData` / `removePlayerListData` hide NPCs.**
   Both are plain `PlayerListPacket` builders on `Server`
   (`Server.php:2583` / `:2590` at `c4632558`): TYPE_ADD writes one
   `[uuid, eid, name, skinId, skinData]` row, TYPE_REMOVE one `[uuid]`
   row, each broadcast only to the players passed in — per-viewer
   bursts, exactly what the NPC flow needs. `sendFullPlayerListData`
   iterates only `$this->playerList` (logged-in players), so an NPC
   whose burst ends with REMOVE can never re-enter the list: the list
   that fills the pause menu stays players-only. `Human::despawnFrom`
   is a bare `RemoveEntityPacket` (protocol 84 defines no
   RemovePlayerPacket).
3. **How `FloatingTextParticle` uses `AddPlayerPacket` without a
   permanent list entry.** It sends NO player-list traffic at all: one
   `AddPlayerPacket` with a `UUID::fromRandom()` identity and metadata
   that marks the body `DATA_FLAG_INVISIBLE`, carries the text in
   `DATA_NAMETAG` (title + `\n` + text), forces `DATA_SHOW_NAMETAG = 1`
   and sets `DATA_NO_AI`. A UUID the list never knew cannot have a
   skin — the body would render with the client's fallback texture,
   which is why the particle hides the body and shows only the floating
   text. Its re-encode pairs a `RemoveEntityPacket` with the follow-up
   `AddPlayerPacket` (same eid), never list packets.
4. **Why the client keeps the model and skin after the list REMOVE.**
   A player-list entry feeds two independent client states: the
   pause-menu/tab list, and the per-UUID skin cache. The spawned body
   is a third state, keyed by entity id, created by `AddPlayerPacket`
   and destroyed only by `RemoveEntityPacket`. The burst REMOVE tears
   down the first state only — the eid-keyed body and the uuid-keyed
   skin cache survive it. That is the entire trick, and it is why
   "visible in the world" and "absent from the player list" are
   independent behaviors on this protocol.

### 2.2 Where CurseStone differs from Genisys (same burst, four choices)

| Aspect | Genisys 0.15.10 | CurseStone | Why |
|---|---|---|---|
| Spawn metadata | inline in the `AddPlayerPacket` metadata blob (`$pk->metadata = $this->dataProperties`) | empty blob (`0x7f`) + a `SetEntityDataPacket` right after | the same wire channel the client applies deterministically; the empty blob keeps the writer exact about the era terminator rule |
| Human-body uuid | the entity's own `UUID::fromData` identity | deterministic 16 bytes stamped from the eid (`makeHumanBodyUuid`, `CN` marker at bytes 8..11) | the ADD/REMOVE pair always re-matches across chunk reloads and restarts, and can never collide with a logged-in viewer |
| Unsafe skin | guard at the `spawnTo` head: `logException` + entity `close()` | blank/odd-sized blobs resolve to the canonical default at the spawn (`spawnEntityObject`, HumanNpc-kind) | a plugin asking for a broken skin still gets a visible body, no exception path |
| List entry name | `$this->getName()` verbatim | single-line sanitized `Human::wireName`; the full tag rides the nametag metadata | the era list row is a single line; a multi-line tag would break the row, not the nametag |

Everything else in the burst — ADD first, `AddPlayerPacket` second,
equipment before the REMOVE, the REMOVE last, despawn via a bare
`RemoveEntityPacket` — is the Genisys shape verbatim. The mob face
(§3), the generic persistence row and the `knowsMob` per-viewer dedup
have no Genisys counterpart: CurseStone additions built on the same
protocol facts.

## 3. Why the mob face cannot carry a custom skin

The mob face spawns the body through one plain `AddEntityPacket` —
real eid, the record's type id as the model, inline metadata (nametag,
show-nametag, NoAI, invisible flag, leash pair), held item and armor
riding the equipment packets. Everything a plugin needs from an NPC
works. What does not work is the texture: protocol 84 delivers skins
exclusively through the player-list ADD entry (§2.3), and the mob face
never touches that packet by definition. The client therefore renders
the mob model with its own fixed texture.

That trade is the reason both faces exist and the choice is the
plugin's, per body:

- Need a human body with a custom skin (a player look-alike)? Register
  or spawn with `EntityWireKind::HumanNpc` — the burst REMOVE keeps the
  pause menu players-only, exactly like Genisys.
- Need an NPC that provably never generates player-list traffic or
  player spawn packets, and a mob body is acceptable? Spawn with
  `EntityWireKind::Mob` and put the mob network id in `wireType`
  (villager 15, zombie 32, ...).

## 4. API

Native (C++, the portable SDK) — the ONE generic creation path:

```cpp
#include "cursestone/core/entity/Human.h"
#include "cursestone/core/world/World.h"

// Player face - the skinned human body (a plugin-owned Human subclass
// or a plain entity::Human):
auto guard = std::make_shared<MyGuard>(0, world->shared_from_this());
guard->setNameTag("Guard");
guard->setSkin("Standard_Custom", ""); // "" = the canonical default blob.
int64_t eid = world->spawnEntityObject(std::move(guard), myTypeId,
                                       cursestone::registry::EntityWireKind::HumanNpc,
                                       x, y, z, /*yaw=*/180.0f, /*pitch=*/0.0f);

// Mob face - never PlayerListPacket, never AddPlayerPacket; the model
// is wireType (32 = the zombie):
auto sentinel = std::make_shared<cursestone::entity::Human>(0, world->shared_from_this());
sentinel->setNameTag("The Sentinel");
sentinel->setNoAi(true);
int64_t eid2 = world->spawnEntityObject(std::move(sentinel), 32,
                                        cursestone::registry::EntityWireKind::Mob,
                                        x + 2.0, y, z);
```

Lua: the specialized spawn bindings are gone (BREAKING). Lua keeps the
generic surface — `spawnEntity` (mob records and registered factory
types), `entityObject`, `get/setEntitySkin`, `setEntityNameTag`,
`setEntityNoAi`, `moveEntity`, `removeEntity` — and human NPC
implementations are an SDK (C++) capability.

The face rides persistence: the generic chunk roster row carries the
row kind (`Kind` byte, human body = 2, mob-face object = 1) plus
nametag, skin pair (a `TAG_BYTE_ARRAY` — binary-safe), NoAI flag,
position, rotation and health. Rows written by the pre-generic builds
(the `id="npc"` marker of the retired specialized NPC storage) are NOT
decoded: that storage was internal development-team work, never a
published release feature, so no compatibility reader is kept. A
retired row is dropped at load and the next save rewrites the roster
without it; everything a plugin stores through the generic row shape
restores with its full state, and a stored model id this build cannot
render falls back to the player-list face at load.

## 5. Header change and ABI

The generic-NPC refactor removed public headers (`src/entity/NpcHuman.h`
is gone) and changed `src/world/World.h` (the `spawnHuman` /
`spawnHumanEntityFace` declarations), `src/world/MobChunkCodec.h` (the
generic row fields) and `src/plugin/api/Descriptor.h` (the Lua
bindings) — justified per the API compatibility rules (section 4 of
CONTRIBUTING.md): the specialized surface was removed by design, its
responsibilities moved to the generic layers, and the break is
documented here and in the changelog. The E1010 ABI hash moved (the
change touches `src/` headers); plugins built against the previous SDK
refuse to load until rebuilt — that is the documented behavior of the
hash gate, not a layout break.

## 6. What is tested automatically

`tools/entity_persistence_check.cpp` (18 checks, no server boot) proves
the persistence half: vanilla rows keep their exact historical bytes, a
human-body row round-trips a custom skin whose bytes carry 0x00
everywhere (size + every byte, through a `TAG_BYTE_ARRAY`), legacy
`npc` rows decode onto the generic shapes (player-face rows and
FaceType rows alike), corrupt rows drop (NaN, world bounds, zero
health, truncated blobs), and the mixed vanilla + human-body roster
write path is byte-stable.

`test/plugin_api/external/EntityProbe` (built against the INSTALLED
SDK, driven by the plugin_api suite) spawns a plain `entity::Human`
with EMPTY skin fields through the generic creation path and pins the
era-client crash shape resolution (`skinBytes=8192 ok=1`), the wire
name sanitizer and the canonical default blob.

`tools/portable_sdk_check.sh` assembles the portable SDK into a clean
room and one-command builds the examples there — `Hello.cpp` and
`PluginNpc.cpp` (the generic creation surface: factory Human subclass
with the HumanNpc kind, plain Human with the Mob kind,
`Player::getPlayerSkin()` reuse), with CS_PLUGIN entry symbols and
ABI-hash parity verified after.

## 7. What needs a real-client visual check

An automated test proves the wire bytes, never the pixels. With a real
Minecraft PE 0.15.10 client, verify:

1. **Mob face, villager body**: the NPC is visible, humanoid, with the
   nametag above its head; the pause menu shows no NPC row.
2. **Mob face, zombie body** (`wireType = 32`): same, with the zombie
   model; held item and armor render if set.
3. **Player face**: the NPC still renders the custom skin, and the
   pause-menu player list still shows only real players (the burst
   REMOVE behavior — unchanged, but it is the face the pause-menu
   requirement was validated against).
4. **NoAI mob face**: no wing-flap / floating animation (the ground
   settle applies to every AddEntityPacket body — it is skipped only
   for player-form ones).
5. **Chunk reload**: walk away until the chunk evicts, come back — one
   body, no duplicates, no ghost pair.
6. **Client skin-cache hygiene**: spawn and remove player-face NPCs
   repeatedly; no ghost entry stays in any player-derived UI.
