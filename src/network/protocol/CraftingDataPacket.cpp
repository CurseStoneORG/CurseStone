/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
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
// SPDX-License-Identifier: LGPL-3.0-or-later
// CraftingDataPacket — implementation (encode server->client).
//
// 1.1.x layout: unsigned-varint entry count, then per entry a zigzag
// varint type followed by the body INLINE (no per-entry length prefix —
// unlike protocol 84, the client delimits bodies by field shapes), and a
// trailing cleanRecipes byte. Slots use the 1.1.x writeItemSlot shape.
// Recipe orientation stays row-major anchored top-left (Recipe::grid).
//
// Recipe UUIDs are deterministic: the 16 bytes from Recipe::uuidBytes
// (CraftingManager::buildIndex derives them from the stable recipe
// index) are reformatted as the canonical dashed hex string that
// writeUuid expects, so the same recipe always yields the same UUID on
// the wire and the CraftingEventPacket echo still matches by bytes.
#include "CraftingDataPacket.h"
#include "inventory/CraftingManager.h"

#include <cstdio>

namespace cursestone::network::protocol {
namespace {

// 16 canonical-order bytes -> dashed lowercase hex form (8-4-4-4-12),
// the shape writeUuid consumes.
std::string uuidToCanonical(const std::array<uint8_t, 16>& b) {
    char buf[40];
    std::snprintf(buf, sizeof(buf),
                  "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
                  b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7],
                  b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15]);
    return std::string(buf);
}

// Wire entry type for a recipe, or -1 when the recipe must not travel
// (unknown RecipeType). The internal enum (SHAPED=0/SHAPELESS=1) is
// INVERTED vs the wire constants (SHAPELESS=0/SHAPED=1) — map explicitly,
// never a direct cast. Furnace recipes with a concrete input damage map
// to ENTRY_FURNACE_DATA.
int32_t wireEntryType(inventory::RecipeType type, int16_t furnaceInputMeta) {
    switch (type) {
    case inventory::RECIPE_SHAPED:
        return CraftingDataPacket::ENTRY_SHAPED;
    case inventory::RECIPE_SHAPELESS:
        return CraftingDataPacket::ENTRY_SHAPELESS;
    case inventory::RECIPE_FURNACE:
        return furnaceInputMeta >= 0 ? CraftingDataPacket::ENTRY_FURNACE_DATA
                                     : CraftingDataPacket::ENTRY_FURNACE;
    default:
        return -1;
    }
}

} // namespace

void CraftingDataPacket::addAllRecipes(const inventory::CraftingManager& mgr) {
    entries_.clear();
    entries_.reserve(mgr.recipes().size());
    for (const auto& r : mgr.recipes()) {
        if (!r)
            continue;
        CraftingEntry e;
        e.type = r->type();
        e.result = r->result();
        e.grid = r->grid();
        e.gridMeta = r->gridMeta();
        e.ingredients = r->ingredients();
        e.ingredientMeta = r->ingredientMeta();
        e.width = r->width();
        e.height = r->height();
        e.furnaceInputMeta = r->furnaceInputMeta();
        e.uuid = r->uuidBytes();
        entries_.push_back(std::move(e));
    }
}

void CraftingDataPacket::encode(std::vector<uint8_t>& out) const {
    // First pass: count the entries that will actually be emitted so the
    // leading varint count matches the bodies that follow.
    uint32_t emitted = 0;
    for (const auto& rec : entries_) {
        if (wireEntryType(rec.type, rec.furnaceInputMeta) >= 0)
            ++emitted;
    }

    PacketWriter w(out);
    w.writeVarU32(emitted);

    for (const auto& rec : entries_) {
        const int32_t entryType = wireEntryType(rec.type, rec.furnaceInputMeta);
        if (entryType < 0)
            continue; // unknown recipe type — drop the entry

        w.writeVarI32(entryType);

        switch (rec.type) {
        case inventory::RECIPE_SHAPED: {
            w.writeVarI32(rec.width);
            w.writeVarI32(rec.height);
            // Cells row-major: outer height loop, inner width loop.
            // Recipe::grid is anchored top-left in row-major order
            // (row*3+col), so the linear index is exactly row*width +
            // col WITHOUT padding. Per-cell requirement = 1 (the
            // reference server forces 1 too).
            const auto& grid = rec.grid;
            const auto& meta = rec.gridMeta;
            for (int row = 0; row < rec.height; ++row) {
                for (int col = 0; col < rec.width; ++col) {
                    int i = row * 3 + col;
                    w.writeItemSlot(grid[i], static_cast<uint16_t>(meta[i]), 1);
                }
            }
            w.writeVarU32(1); // result list length
            w.writeItemSlot(rec.result.id, rec.result.meta, rec.result.count,
                            rec.result.nbt);
            w.writeUuid(uuidToCanonical(rec.uuid));
            break;
        }
        case inventory::RECIPE_SHAPELESS: {
            const auto& ing = rec.ingredients;
            const auto& imeta = rec.ingredientMeta;
            w.writeVarU32(static_cast<uint32_t>(ing.size()));
            for (size_t i = 0; i < ing.size(); ++i) {
                int16_t m = i < imeta.size() ? imeta[i] : 0;
                w.writeItemSlot(ing[i], static_cast<uint16_t>(m), 1);
            }
            w.writeVarU32(1); // result list length
            w.writeItemSlot(rec.result.id, rec.result.meta, rec.result.count,
                            rec.result.nbt);
            w.writeUuid(uuidToCanonical(rec.uuid));
            break;
        }
        case inventory::RECIPE_FURNACE: {
            uint16_t inputId = rec.ingredients.empty() ? 0 : rec.ingredients[0];
            if (entryType == ENTRY_FURNACE_DATA) {
                // ENTRY_FURNACE_DATA: input id and damage as TWO separate
                // varints on 1.1.x (the packed (id << 16) | damage int of
                // protocol 84 is gone).
                w.writeVarI32(static_cast<int32_t>(inputId));
                w.writeVarI32(static_cast<int32_t>(rec.furnaceInputMeta));
            } else {
                w.writeVarI32(static_cast<int32_t>(inputId));
            }
            w.writeItemSlot(rec.result.id, rec.result.meta, rec.result.count,
                            rec.result.nbt);
            break;
        }
        default:
            break; // unreachable (wireEntryType filtered), keep for safety
        }
    }

    w.writeU8(cleanRecipes ? 1 : 0);
}

bool CraftingDataPacket::decode(const uint8_t* data, size_t len) {
    // The server never decodes this packet, but PacketPool still calls
    // decode() when one arrives — parse the entry count and discard the
    // rest without failing.
    (void)data;
    (void)len;
    return true;
}

} // namespace cursestone::network::protocol
