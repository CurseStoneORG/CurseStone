# Floating Text — the Genisys tag on protocol 84

*How CurseStone renders multi-line floating text (holograms, hub tags,
name labels) on Minecraft PE 0.15.10, why the carrier is an invisible
fake player, and what the two Genisys generations actually put on the
wire — verified from both sources.*

---

## 1. The wire shape

The 0.15.10 client draws nametags only on player entities — there is no
text entity, no hologram packet, no TextDisplay on this protocol. One
floating text is therefore one **invisible fake player**:

1. `AddPlayerPacket` (0x0a): the carrier's UUID, the title as username,
   a real entity id, the position dropped by 1.62 (the era eye height,
   so the nametag anchor lands on the requested y), zero motion and
   rotation, an air hand, and an empty metadata blob (the `0x7f`
   terminator).
2. `SetEntityDataPacket` (0x22) right after, with the metadata face
   every real player of this server spawns with:

| Metadata id | Type | Value | Meaning |
|---|---|---|---|
| 0 `PROP_FLAGS` | byte | `1 << 5` | `FLAG_BIT_INVISIBLE` — the body never paints |
| 2 `PROP_NAMETAG` | string | `title + "\n" + body` | the text the client draws |
| 3 `PROP_SHOW_NAMETAG` | byte | `1` | always show the tag |
| 15 `PROP_NO_AI` | byte | `1` | the carrier never moves on its own |
| 23 `PROP_LEAD_HOLDER` | long | `-1` | no leash (the era default pair) |
| 24 `PROP_LEAD` | byte | `0` | |

No `PlayerListPacket` is ever sent for a carrier: the fake player never
appears in the pause menu, by construction. The client keys the body by
its entity id; the UUID only feeds a skin-cache entry that is never
populated (no list entry = no skin), which is exactly why the body must
hide itself through the INVISIBLE flag instead of relying on a texture.

## 2. The two Genisys references, verified from source

**Genisys 0.15.10** (`iTXTech/Genisys` @ `c6ef55e97d` / re-checked at
`c4632558`, `Info.php CURRENT_PROTOCOL = 84`), `src/pocketmine/level/
particle/FloatingTextParticle.php` — opens with `//TODO: HACK!` and:

- first `encode()` allocates the eid as `0xFF00000000 + mt_rand(0,
  0x7fffffff)` — a random id in a range the era entity counter never
  reaches; later encodes send `RemoveEntityPacket(eid)` first and
  re-add the **same** eid;
- `setInvisible(true)` makes the next encode return only the removal;
- `AddPlayerPacket` with `UUID::fromRandom()` (fresh per encode),
  **empty** username, `y - 1.62`, air hand;
- inline metadata: `DATA_FLAGS=0` (byte, `1 << DATA_FLAG_INVISIBLE`,
  bit 5), `DATA_NAMETAG=2` (title + `"\n"` + text),
  `DATA_SHOW_NAMETAG=3` (byte 1), `DATA_NO_AI=15` (byte 1),
  `DATA_LEAD_HOLDER=23` (long -1), `DATA_LEAD=24` (byte 0);
- `Level::addParticle` queues the packets into the spawn chunk's packet
  buffer (`Level.php:559`), so chunk (re)loads replay them — including
  every `RemoveEntityPacket` + `AddPlayerPacket` pair an update ever
  appended: the chunk-packet history grows with each re-text.

**GenisysPro** (`GenisysPro/GenisysPro` master, `Info.php
CURRENT_PROTOCOL = 113` — MCPE 1.1.x, a different protocol) writes:

- `username = $this->title`, `y - 0.50`;
- `DATA_FLAGS` as **long** with bits `CAN_SHOW_NAMETAG` (14) /
  `ALWAYS_SHOW_NAMETAG` (15) / `IMMOBILE` (16);
- `DATA_NAMETAG = 4`, `DATA_SCALE = 39` (float 0).

**None of those constants exist on protocol 84.** The era Entity.php
has no `DATA_SCALE` at all, its nametag id is 2 (not 4), its flags ride
a byte with INVISIBLE at bit 5, and 84's `AddPlayerPacket` reads one
metadata blob where 1.x reads the extended layout. Porting the
GenisysPro face verbatim would write metadata the 0.15.10 client parses
as garbage. CurseStone implements the **era-84 face** and takes from
GenisysPro only what 84 can express (the title as username).

## 3. Where CurseStone differs (and why)

| Aspect | Genisys 0.15.10 | GenisysPro (1.x) | CurseStone |
|---|---|---|---|
| Metadata face | inline blob, era-84 ids (§2) | 1.x ids, unportable to 84 | era-84 ids, on `SetEntityDataPacket` after an empty-blob `AddPlayerPacket` |
| Update | `RemoveEntityPacket` + re-add (chunk buffer grows) | same | **one** `SetEntityDataPacket`; eid never churns |
| Move | not supported (static particle) | not supported | one `MovePlayerPacket` `MODE_RESET` |
| eid source | `0xFF00000000` + random | `Entity::$entityCount++` | the server's global `allocateEid()` — collision-free by construction, no range trick |
| UUID | `UUID::fromRandom()` per encode | per encode | deterministic, derived from the carrier id (no RNG; no list entry ever, so no cache rows either) |
| Audience | chunk-packet replay (fire once, then chunk loads) | fire once per `addParticle` call | world-held registry + 1 Hz viewer reconciliation: joins, walk-ins and world-returners receive it, walk-outs stop rendering it |
| Extensions | title + text pair | title + text pair | follow (entity/player), viewer allow list, visibility toggle, TTL, 128-per-world cap |

Everything in the first column's *wire bytes* — the two-packet face,
the metadata table, the 1.62 drop, the title-above-body stack — is the
era-84 shape verbatim; the differences are delivery mechanics and the
extended tag shapes, not a different protocol.

## 4. API

Native (C++, the portable SDK):

```cpp
int64_t World::spawnFloatingText(double x, double y, double z,
                                 std::string text, int32_t ttlTicks);
bool World::moveFloatingText(int64_t id, double x, double y, double z);
bool World::setFloatingText(int64_t id, std::string text);        // title\nbody
bool World::setFloatingTextTitle(int64_t id, std::string title);  // Genisys setTitle
bool World::setFloatingTextBody(int64_t id, std::string body);    // Genisys setText
bool World::setFloatingTextVisible(int64_t id, bool visible);     // hide/show
bool World::setFloatingTextFollow(int64_t id, int64_t targetEid);
bool World::setFloatingTextFollowPlayer(int64_t id, const std::string& name);
bool World::setFloatingTextViewers(int64_t id, std::vector<std::string> names);
std::vector<FloatingTextSnapshot> World::floatingTexts() const;
bool World::floatingText(int64_t id, FloatingTextSnapshot& out) const;
bool World::removeFloatingText(int64_t id);
```

Lua (Trusted, same names on the world handle):

```lua
local id = w:spawnFloatingText(8.5, 70.0, 8.5, "Welcome\n§7to the hub")
w:setFloatingText(id, "New top\n§anew body")  -- one metadata packet
w:moveFloatingText(id, 8.5, 71.0, 8.5)        -- one MovePlayerPacket
w:setFloatingTextFollow(id, someEid)          -- tag rides above an entity
w:setFloatingTextVisible(id, false)           -- hide: one Remove per viewer
w:removeFloatingText(id)
```

The text model is the Genisys pair: the first line is the title (the
carrier username on the wire), the `'\n'`-separated rest is the body
the client stacks below it. Ids are runtime handles — they do not
survive a restart, and `removeFloatingText` is the only cleanup a
plugin needs (`ttlTicks > 0` schedules it for you).

Performance contract: every wire packet is cached per text and shared
by every viewer — a re-text emits exactly one metadata packet, a move
one move packet, the spawn face is rebuilt lazily only when a new
viewer needs it, viewer churn reconciles once per second, follow texts
reposition at most once per moved target per tick (0.15-block
threshold), the per-world cap is 128, and a world without floating
texts pays nothing.

## 5. What exercises the surface

The SDK example `sdk/examples/FloatingText.cpp` drives every call shape
(spawn, re-text, follow, viewer allow list, TTL expiry) from a native
plugin; run it against a server and capture the raw wire to see the
one-packet-per-change contract:

- the static tag reaches BOTH viewers as `AddPlayerPacket` (title as
  username, eid) + `SetEntityDataPacket` (INVISIBLE bit 5, nametag =
  title + `'\n'` + body, show-nametag, NoAI) — and **no**
  `PlayerListPacket` anywhere in the capture;
- title-only and body-only re-texts ride exactly one metadata packet;
- follow mode tracks the target's walk with `MovePlayerPacket` RESET;
- hide sends one `RemoveEntityPacket` per viewer, show re-spawns the
  same carrier id with the title back as username;
- the viewer allow list drops a refused viewer with one Remove while
  the allowed player keeps rendering, and re-arms on reset;
- TTL expiry, the 128/world cap (the overflow answers with the cap
  reply) and a full clear despawn every carrier;
- a follow text whose target disconnects auto-removes for the
  survivor.

## 6. What needs a real-client visual check

An automated test proves the wire bytes, never the pixels. With a real
Minecraft PE 0.15.10 client, verify:

1. the tag renders at the requested anchor (the 1.62 drop puts the
   first line on the requested y);
2. the body lines stack below the title (the `'\n'` nametag renders
   multi-line);
3. the carrier body never paints — not even for one frame (the INVISIBLE
   metadata rides the same flush as the spawn packet);
4. no pause-menu row and no skin-loading flicker for carrier UUIDs;
5. follow tags track a walking target without jitter (the 0.15-block
   threshold and RESET mode under real interpolation);
6. TTL/cap churn under a real client leaves no ghost tags.
