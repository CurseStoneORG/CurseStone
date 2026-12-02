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
// CraftingDataPacket — server→client recipe list (MCPE protocol 84).
//
// Wire format verificado BYTE A BYTE contra the reference implementation
// (network/protocol/CraftingDataPacket, protocolo 84 /
// MCPE 0.15.10) y cross-checkeado con the 2016-era reference server (mismo formato):
//
//   putInt(BE)   count(entries)          <- 32-bit big-endian
//   foreach entry:
//     putInt(BE)   entryType
//     putInt(BE)   strlen(body)          <- LENGTH-PREFIX por entrada
//     <body crudo>
//   putByte     cleanRecipes
//
// The per-entry length prefix is CRITICAL: the client uses it to
// delimit each body and skip unknown entries. Without it, the
// primer campo del cuerpo se interpreta como el type de la siguiente
// entrada y todo el packet se parsea como basura (kick/crash del APK).
//
// Entry bodies:
//   ENTRY_SHAPELESS (0):
//     putInt(BE) ingredientCount; putSlot(each);
//     putInt(BE) 1; putSlot(result);
//     putUUID(16 raw bytes)
//   ENTRY_SHAPED (1):
//     putInt(BE) width; putInt(BE) height;
//     putSlot(width*height celdas, fila-por-fila: z<Height exterior,
//             inner x<Width — identical to the reference server,
//             and the pattern is row-major anchored top-left, like
//             Recipe::grid)
//     putInt(BE) 1; putSlot(result);
//     putUUID(16 raw bytes)
//   ENTRY_FURNACE (2):   putInt(BE) inputId; putSlot(result);
//   ENTRY_FURNACE_DATA (3):
//     putInt(BE) (inputId << 16) | inputDamage;   <- UN solo int, no dos
//     putSlot(result);
//
// putSlot (BinaryStream::putSlot p84 — shorts BIG-endian, no varints):
//   id==0  -> putShort(0)                       (2 bytes, nothing else)
//   resto  → putShort(id) + putByte(count) + putShort(damage)
//            + putLShort(nbtLen) + nbt   (nbtLen=0 here; LShort is LE)
//   damage -1 ("any damage") viaja como 0xFFFF en el short BE.
//
// cleanRecipes: The reference server lo mandan en true (generateRecipeList
// pone cleanRecipes = true). El cliente borra sus recetas por
// defecto y usa SOLO las nuestras — con la lista completa que manda el
// CraftingManager es lo correcto.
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
