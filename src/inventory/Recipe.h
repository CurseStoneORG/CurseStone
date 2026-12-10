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
// Recipe — a single crafting recipe. Shaped recipes have a 3x3 grid
// pattern; shapeless recipes have a list of ingredients. Result is
// always an ItemStack.
//
// Recipes are registered in CraftingManager::registerBuiltinRecipes(),
// in code. Each type is built with its helper:
//   - RECIPE_SHAPED    shaped(w, h, 3x3 grid, result)
//   - RECIPE_SHAPELESS shapeless(ingredients, result)
//   - RECIPE_FURNACE   furnace(input, meta, result)
//
// Each ingredient's meta is -1 when the recipe accepts any
// meta ("any damage", the era reference item->hasAnyDamageValue()).
#pragma once
#include "cursestone/CsExport.h"
#include "item/ItemStack.h"
#include <vector>
#include <string>
#include <array>
#include <cstdint>
namespace cursestone::inventory {
enum RecipeType { RECIPE_SHAPED = 0, RECIPE_SHAPELESS = 1, RECIPE_FURNACE = 2 };
class CS_API Recipe {
  public:
    Recipe(RecipeType type, cursestone::item::ItemStack result) : type_(type), result_(result) {
    }
    RecipeType type() const {
        return type_;
    }
    const cursestone::item::ItemStack& result() const {
        return result_;
    }
    // Shaped recipe: 3x3 grid of item ids (0 = no requirement),
    // zero-padded around the real Width x Height pattern.
    void setGrid(const std::array<uint16_t, 9>& g) {
        grid_ = g;
    }
    const std::array<uint16_t, 9>& grid() const {
        return grid_;
    }
    // Required meta/damage per cell (-1 = any damage). Indices
    // aligned 1:1 with grid().
    void setGridMeta(const std::array<int16_t, 9>& m) {
        grid_meta_ = m;
    }
    const std::array<int16_t, 9>& gridMeta() const {
        return grid_meta_;
    }
    // Shapeless ingredients (list of item ids).
    void setIngredients(const std::vector<uint16_t>& is) {
        ingredients_ = is;
    }
    const std::vector<uint16_t>& ingredients() const {
        return ingredients_;
    }
    // Meta per shapeless ingredient (-1 = any damage). Aligned
    // 1:1 with ingredients(); a short list is treated as -1.
    void setIngredientMeta(const std::vector<int16_t>& ms) {
        ingredient_meta_ = ms;
    }
    const std::vector<int16_t>& ingredientMeta() const {
        return ingredient_meta_;
    }
    // Bounding box of the shaped pattern as registered (1..3). For
    // matchShaped, grid() is enough; width/height are kept for the
    // CraftingDataPacket (which serializes the pattern WITHOUT padding,
    // exactly Width x Height cells).
    void setSize(int w, int h) {
        width_ = w;
        height_ = h;
    }
    int width() const {
        return width_;
    }
    int height() const {
        return height_;
    }
    // Furnace input damage (-1 = any damage, ENTRY_FURNACE on the
    // wire; 0..n = exact damage, ENTRY_FURNACE_DATA).
    void setFurnaceInputMeta(int16_t m) {
        furnace_input_meta_ = m;
    }
    int16_t furnaceInputMeta() const {
        return furnace_input_meta_;
    }
    void setUuid(uint64_t u) {
        uuid_ = u;
    }
    uint64_t uuid() const {
        return uuid_;
    }
    // The 16 raw bytes of the recipe UUID that travels in
    // CraftingDataPacket and comes back in CraftingEventPacket (same order
    // as the reference server's UUID::toBinary). The client echoes it back verbatim, so the
    // match against recipes is done on these bytes, not on uuid().
    void setUuidBytes(const std::array<uint8_t, 16>& b) {
        uuid_bytes_ = b;
    }
    const std::array<uint8_t, 16>& uuidBytes() const {
        return uuid_bytes_;
    }

  private:
    RecipeType type_;
    cursestone::item::ItemStack result_;
    std::array<uint16_t, 9> grid_{};
    std::array<int16_t, 9> grid_meta_{};
    std::vector<uint16_t> ingredients_;
    std::vector<int16_t> ingredient_meta_;
    int width_ = 0;
    int height_ = 0;
    int16_t furnace_input_meta_ = -1;
    uint64_t uuid_ = 0;
    std::array<uint8_t, 16> uuid_bytes_{};
};
} // namespace
