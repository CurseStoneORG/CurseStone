/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
| |   | | | | '__/ __|/ _ \`--. \ __/ _ \| '_ \ / _ \
| \__/\ |_| | |  \__ \  __/\__/ / || (_) | | | |  __/
 \____/\__,_|_|  |___/\___\____/ \__\___/|_| |_|\___|

 * CurseStone | Open Source Server Software
 *
 * Copyright (C) 2026 CurseStoneORG
 *
 * Developed by CurseStoneORG.
 * Built for an open and extensible Minecraft server ecosystem.
 *
 * Licensed under the GNU Lesser General Public License v3.0 or later.
 * You may study, modify, and redistribute this software under its license.
 *
 * License: https://www.gnu.org/licenses/lgpl-3.0.html
 * Repository: https://github.com/CurseStoneORG/CurseStone
 *
 */
// Tile — block entity base. Tiles live in chunks as CompoundTag
// entries on disk and are synced to clients via BlockEntityDataPacket.
// Each Tile subclass (TileChest, TileFurnace, TileSign) holds its
// runtime state and writes back to NBT on save.
//
// NOTE on the tag type: this project's NBT layer (src/nbt/) is the
// C++ class hierarchy in namespace cursestone::nbt (see nbt/tag/CompoundTag.h).
// writeNBT/readNBT take `cursestone::nbt::Tag*` directly — the same type the
// Anvil codec reads/writes per-chunk (see
// world/format/anvil/AnvilChunkCodec.cpp). Every real NBT compound in this
// codebase is a `cursestone::nbt::CompoundTag`, i.e. a Tag whose type is
// cursestone::nbt::TAG_COMPOUND; accepting the base type here is what lets
// writeNBT/readNBT be called with the tags the codec hands them without
// any cast on the caller side.
#pragma once
#include "cursestone/CsExport.h"
#include <cstdint>
#include <memory>
#include <string> // required for std::string id_ and Tile(std::string, ...)
#include "world/Position.h"
#include "nbt/tag/Tag.h" // cursestone::nbt::Tag
namespace cursestone::tile {
class CS_API Tile {
  public:
    Tile(std::string id, cursestone::world::Position pos) : id_(std::move(id)), pos_(pos) {
    }
    virtual ~Tile() = default;
    const std::string& getId() const {
        return id_;
    }
    const cursestone::world::Position& position() const {
        return pos_;
    }
    void markDirty() {
        dirty_ = true;
    }
    bool isDirty() const {
        return dirty_;
    }
    // Clears the dirty flag after a successful write to the chunk's
    // tile_entities array (World::syncTilesToChunks calls this once a
    // tile's NBT has actually been handed to mcp_chunk_add_tile_entity —
    // NOT before, so a tile whose owning chunk isn't loaded stays dirty
    // and gets retried on the next save()).
    void clearDirty() {
        dirty_ = false;
    }
    virtual void tick(uint64_t /*current_tick*/) {
    }
    // Serialise tile state into `tag` (a fresh cursestone::nbt::TAG_COMPOUND owned by
    // the caller — World::syncTilesToChunks() creates it, hands it here,
    // then hands it to mcp_chunk_add_tile_entity()). Base implementation
    // writes the fields every tile needs regardless of subclass: block
    // position (x/y/z) and the "id" string the reference-server-style loaders key
    // on ("Chest", "Furnace", "Sign", ...). Subclasses override, call
    // Tile::writeNBT() first, then add their own fields.
    virtual void writeNBT(cursestone::nbt::Tag* tag) const;
    // Client-facing spawn compound (the reference Spawnable::getSpawnCompound
    // split): what BlockEntityDataPacket carries on the wire. Defaults to
    // the disk layout; a tile whose client reads different keys than the
    // save format overrides it. The 0.15 furnace screen binds BurnTime/
    // CookTime at open time, so TileFurnace must send THOSE keys even
    // though the save format keeps the legacy reference ones.
    virtual void writeSpawnNBT(cursestone::nbt::Tag* tag) const;
    // Read tile state back from `tag`. Base implementation is a no-op
    // (x/y/z/id are already known from how the tile was constructed —
    // World::ensureTilesLoaded() reads x/y/z itself to decide which
    // position to construct the Tile at, before readNBT ever runs).
    virtual void readNBT(const cursestone::nbt::Tag* tag);

  protected:
    std::string id_; // "Chest", "Furnace", "Sign", ...
    cursestone::world::Position pos_;
    bool dirty_ = true;
};
} // namespace
