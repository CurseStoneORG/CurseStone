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
// CraftingManager — registers crafting recipes and answers "what does
// this 3x3 grid produce?" from CraftingEventPacket.
// Mirrors the reference inventory/CraftingManager.
#pragma once
#include "cursestone/CsExport.h"
#include "Recipe.h"
#include <vector>
#include <memory>
#include <array>
#include <cstdint>
#include <initializer_list>
#include <utility>
#include <unordered_map>

namespace cursestone::inventory {

class CS_API CraftingManager {
  public:
    CraftingManager();

    // dllexport classes must special-member-instantiate cleanly on MSVC;
    // the unique_ptr recipe vector would make the implicit copy-assign
    // ill-formed (C2280). The manager is owned by Server as a shared_ptr:
    // copying was never meaningful — spell that out explicitly.
    CraftingManager(const CraftingManager&) = delete;
    CraftingManager& operator=(const CraftingManager&) = delete;
    CraftingManager(CraftingManager&&) = delete;
    CraftingManager& operator=(CraftingManager&&) = delete;

    // Registers ALL MCPE 0.15.10 recipes (protocol 84)
    // by calling shaped()/shapeless()/furnace() from
    // registerBuiltinRecipes() in the .cpp. Returns how many there are.
    //
    // The full set lives in code: there is no recipe file to load.
    // The style follows the era reference, which declares all
    // its recipes in its CraftingManager.
    //
    // To add or change a recipe, edit registerBuiltinRecipes()
    // in the .cpp; there is no external load path.
    int registerBuiltinRecipes();

    // Appends a plugin-registered recipe (registry/API surface). The
    // match functions scan recipes_ in order, so plugin recipes are
    // consulted together with the built-ins from the moment they land.
    // The manager keeps ownership; the recipe lives as long as the
    // server does (recipes are tiny, unloading is not worth the risk of
    // dangling pointers inside in-flight crafting windows).
    void registerPluginRecipe(std::unique_ptr<Recipe> recipe);

    // Finds the matching shaped recipe for a 3x3 grid (item ids only).
    // The recipe's grid() is also zero-padded, so the
    // comparison is direct. Ignores recipes with "any damage" in
    // some cell (use matchShapedWithMeta for those).
    const Recipe* matchShaped(const std::array<uint16_t, 9>& grid) const;

    // Same as matchShaped but also validating the meta of each
    // cell (grid_meta); recipe cells with meta -1 accept
    // any damage from the player.
    const Recipe* matchShapedWithMeta(const std::array<uint16_t, 9>& grid,
                                      const std::array<uint16_t, 9>& grid_meta) const;

    // Finds the matching shapeless recipe for an ingredient list.
    // `ingredients` must come sorted ascending (ids). Ignores
    // recipes with "any damage" (use matchShapelessWithMeta).
    const Recipe* matchShapeless(const std::vector<uint16_t>& ing) const;

    // Same as matchShapeless, also validating meta per ingredient
    // (-1 in the recipe = any damage).
    const Recipe* matchShapelessWithMeta(const std::vector<uint16_t>& ing,
                                         const std::vector<uint16_t>& meta) const;

    // Finds furnace result for a given input id (any damage).
    const Recipe* matchFurnace(uint16_t input_id) const;

    // Same as matchFurnace but requiring the exact damage when the
    // recipe declares it (meta != -1). Used by TileFurnace, where the
    // input has a concrete meta.
    const Recipe* matchFurnaceWithMeta(uint16_t input_id, uint16_t meta) const;

    // Lookup by the recipe UUID's 16 bytes (binary, the same
    // order CraftingDataPacket wrote them). The client echoes them
    // back in CraftingEventPacket — this is the main lookup of the
    // crafting flow. Returns nullptr if there is no match.
    const Recipe* getRecipeByUuidBytes(const uint8_t* uuid16) const;

    // Recipes grouped by resulting item — used as the fallback
    // when the UUID the client echoes does not match (a known
    // Win10 client quirk: it echoes the UUID of another recipe shifted in the grid).
    std::vector<const Recipe*> recipesByResult(uint16_t result_id, uint16_t result_meta) const;

    size_t size() const {
        return recipes_.size();
    }
    const std::vector<std::unique_ptr<Recipe>>& recipes() const {
        return recipes_;
    }

  private:
    // Registration helpers — registerBuiltinRecipes() uses them to
    // write each recipe as one readable line instead of building
    // the Recipe objects by hand with the setters.
    //
    // shaped(): `grid` is the 9 cells in row-major order (3x3
    // zero-padded). Each cell is {item_id, meta}; id 0 = empty cell
    // and meta -1 = "any damage", which is what matchShaped() and
    // matchShapedWithMeta() expect. w x h is the real bounding box of
    // the pattern: the rest of the grid must be empty.
    //
    // Takes an initializer_list and not std::array<std::pair<...>,9>
    // because std::pair is not an aggregate: it does not elide the
    // inner braces and a hand-written 9-pair list needs an extra
    // brace level, which would make the dataset unreadable. With
    // initializer_list each cell is written flat:
    // {{5,-1},{5,-1},{0,-1}, ...}.
    void shaped(int w, int h, std::initializer_list<std::pair<uint16_t, int16_t>> grid,
                cursestone::item::ItemStack result);

    // shapeless(): unordered list of ingredients in the grid.
    void shapeless(std::initializer_list<std::pair<uint16_t, int16_t>> ing,
                   cursestone::item::ItemStack result);

    // furnace(): input_meta -1 = "any damage" (what
    // matchFurnace() treats as ENTRY_FURNACE on the wire).
    void furnace(uint16_t input_id, int16_t input_meta, cursestone::item::ItemStack result);

    // Assigns deterministic UUIDs (1, 2, 3...) to all registered
    // recipes and builds the by-bytes index. Called once when
    // registration finishes, in registerBuiltinRecipes().
    void buildIndex();

    std::vector<std::unique_ptr<Recipe>> recipes_;

    // Index uuid(16 raw bytes) -> recipe, built by
    // buildIndex(). The 16-byte array as key via array<uint8_t,16>
    // (hashable with a custom functor).
    struct Uuid16Hash {
        size_t operator()(const std::array<uint8_t, 16>& k) const {
            size_t h = 1469598103934665603ull; // FNV offset basis
            for (uint8_t b : k) {
                h ^= b;
                h *= 1099511628211ull;
            }
            return h;
        }
    };
    std::unordered_map<std::array<uint8_t, 16>, Recipe*, Uuid16Hash> by_uuid_;
};

} // namespace cursestone::inventory
