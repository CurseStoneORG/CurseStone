# CurseStone v2.0.2 Release

Changes since v2.0.1.

### Added
- MCPE 1.1.x support: protocols 110, 111, 112 and 113 (network version 1.1.7).
- RakNet layer updated for MCPE 1.1.x clients.
- 76 new packets from the 1.1.x protocol, including play sound and set title.
- 1.1.x resource pack handshake and command registration (`AvailableCommands`).
- Chunk serialization in the 1.1.x subchunk format.
- Resource pack system: loading of the `resource_packs` stack and delivery through the 1.1.x login handshake.
- Sound and level event constant sets from 1.1.x.
- The `/seed` command.
- The vanilla `/title` command.
- Registration of the remaining 1.1.x items (76 new items), registration only: their functions are not implemented yet.
- Registration of the remaining 1.1.x palette blocks, including walls and wooden doors, registration only: their functions are not implemented yet.
- Creative catalog rebuilt with the vanilla 1.1.x order.
- Sync of the primed TNT fuse metadata toward spectators.
- Explosion sound and particle broadcast to clients.
- The `client-debug` trace switch.

### Changed
- The target client moves from Minecraft: Pocket Edition 0.15.x to **1.1.x**.
- Block placing, explosion, bow and chest (open/close) sounds travel through the 1.1.x sound event channel.
- The autosave of player files moves off the main game thread.
- Chunk unloading is deferred through an unload queue.

### Fixed
- Network encoding: NBT as plain little-endian in the varint flavor, full varints for values whose low byte does not carry bit 7, blocks as fixed-int and block coordinates with the era encoding.
- Chunk section arrays are transposed to the client's read order.
- Container special content: the player's entity id is sent.
- Command registration JSON closed into a single document, with announced aliases.
- Command arguments typed by the client now reach the dispatcher.
- Movement speed attribute included in the spawn attribute sync.
- Attribute names and particle ids that resolve against the 1.1.x client registry.
- Auto-jump and breathing flags announced the way the 1.1.x client honors them.
- Sleep: bed window opened at the vanilla night tick, bed metadata and occupancy matching 1.1.x, sleep bit the 1.1.x client honors and the duplicate eid-0 wake-up removed.
- TNT: position sync cadence adjusted to the 1.1.x behavior.
- Chests: double chests paired through the tile announcement route, runtime-linked pairs from the chunk, chest tile appearance behind the block update and tile repair conditioned on a free registry slot.
- Fall distance kept during hover frames at seams.
- The chunk cache kept draining and the chunk pipeline is now bounded when saving falls behind; in-flight chunks count against the memory budget.
- Allocator parameters fixed before threads start.
- Fixed the Nametag metadata and flags for 1.1.x

### Notes
- Compared against v2.0.1.
- The new 1.1.x items and blocks are registered, but their functions are not implemented yet.
- Target client: Minecraft: Pocket Edition 1.1.x.
- Network protocol: 113 (110, 111 and 112 are also accepted; 0.15.x clients, protocol 84, are no longer supported).
- CurseStone is server software and does not implement every vanilla Minecraft mechanic.
- Some features may require additional in-game testing to verify full client compatibility.
