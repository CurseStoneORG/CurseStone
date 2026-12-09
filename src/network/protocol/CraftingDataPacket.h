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
// SPDX-License-Identifier: LGPL-3.0-or-later
// CraftingDataPacket — server→client recipe list (MCPE 1.1.x, id 0x35).
//
// Wire format (varints + 1.1.x item slots, NO per-entry length prefix —
// the client reads each entry's body inline):
//   [Unsigned VarInt] count(entries)
//   foreach entry:
//     [Zigzag VarInt] entryType
//     <body, written inline>
//   [Uint8] cleanRecipes
//
// Entry bodies:
//   ENTRY_SHAPELESS (0):
//     [VarUInt] ingredientCount; [Slot]*ingredientCount;
//     [VarUInt] 1 (result count); [Slot] result; [UUID] recipe uuid
//   ENTRY_SHAPED (1):
//     [VarInt] width; [VarInt] height;
//     [Slot]*width*height (row-major, anchored top-left, no padding —
//             identical orientation to the protocol-84 reference and to
//             Recipe::grid)
//     [VarUInt] 1 (result count); [Slot] result; [UUID] recipe uuid
//   ENTRY_FURNACE (2):   [VarInt] inputId; [Slot] result;
//   ENTRY_FURNACE_DATA (3):
//     [VarInt] inputId; [VarInt] inputDamage; [Slot] result;
//   (types 4 MULTI and 5 SHULKER_BOX exist on 1.1.x but are not emitted.)
//
// [Slot] = the 1.1.x writeItemSlot shape: zigzag id (0 = empty, one
// varint, nothing else), zigzag ((damage << 8) | count), LE u16 nbt
// length + nbt, then the canPlaceOn / canDestroy varint string lists.
// Damage -1 ("any damage") encodes as 0xffff, which the slot writer
// maps to the 0x7fff "unknown damage" marker the client expands to any.
//
// [UUID] = the recipe's 16-byte id, written through writeUuid as the
// canonical dashed hex string (swapped-LE on the wire). The bytes come
// from Recipe::uuidBytes, assigned deterministically per recipe index by
// CraftingManager::buildIndex — never random, stable across restarts.
// The client echoes them back in CraftingEventPacket and the server
// matches recipes by those exact bytes.
//
// cleanRecipes: sent as true (the reference generateRecipeList also
// sends true). The client wipes its default recipes and uses ONLY ours —
// correct with the full CraftingManager list.
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include "item/ItemStack.h"
#include "inventory/Recipe.h"
#include <vector>
#include <cstdint>

namespace cursestone::inventory {
class CS_API CraftingManager;
}

namespace cursestone::network::protocol {

// Una entrada de receta lista para serializar — copia ligera de
// inventory::Recipe (el manager puede recargarse mientras el packet
// queued for output, so the packet owns its own copy).
// Recipe uuid: the 16 canonical-order bytes from Recipe::uuidBytes;
// encode() writes them via writeUuid in their canonical hex form.
struct CS_API CraftingEntry {
    inventory::RecipeType type = inventory::RECIPE_SHAPED;
    cursestone::item::ItemStack result;
    std::array<uint16_t, 9> grid{};
    std::array<int16_t, 9> gridMeta{};
    std::vector<uint16_t> ingredients;
    std::vector<int16_t> ingredientMeta;
    int width = 0, height = 0;
    int16_t furnaceInputMeta = -1;
    std::array<uint8_t, 16> uuid{};
};

class CS_API CraftingDataPacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return CRAFTING_DATA_PACKET;
    }

    static constexpr int ENTRY_SHAPELESS = 0;
    static constexpr int ENTRY_SHAPED = 1;
    static constexpr int ENTRY_FURNACE = 2;
    static constexpr int ENTRY_FURNACE_DATA = 3;
    static constexpr int ENTRY_MULTI = 4;

    // Llena `entries` con TODAS las recetas del manager (llamar antes
    // de sendPacket).
    void addAllRecipes(const inventory::CraftingManager& mgr);

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;

  private:
    std::vector<CraftingEntry> entries_;
    bool cleanRecipes = true;
};

} // namespace cursestone::network::protocol
