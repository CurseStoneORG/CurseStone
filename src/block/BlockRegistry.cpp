/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
| |   | | | | '__/ __|/ _ \`--. \ __/ _ \| '_ \ / _ \
| \__/\ |_| | |  \__ \  __/\__/ / || (_) | | | |  __/
 \____/\__,_|_|  |___/\___\____/ \__\___/|_| |_|\___|

 * CurseStone | Open Source server Software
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
// BlockRegistry — registers every concrete Block subclass into the
// Block::get() flyweight map. Called once at server startup (phase 21).
#include "Block.h"
#include "BlockAir.h"
#include "BlockAnvil.h"
#include "BlockBedrock.h"
#include "BlockChest.h"
#include "BlockCoalOre.h"
#include "BlockCobblestone.h"
#include "BlockDiamond.h"
#include "BlockDiamondOre.h"
#include "BlockDirt.h"
#include "BlockEmerald.h"
#include "BlockEmeraldOre.h"
#include "BlockFallable.h"
#include "BlockFarmland.h"
#include "BlockFire.h"
#include "BlockFurnace.h"
#include "BlockGlass.h"
#include "BlockGlassPane.h"
#include "BlockGold.h"
#include "BlockGoldOre.h"
#include "BlockGrass.h"
#include "BlockGravel.h"
#include "BlockIce.h"
#include "BlockIron.h"
#include "BlockIronOre.h"
#include "BlockLapisOre.h"
#include "BlockLava.h"
#include "BlockLavaFlowing.h"
#include "BlockLeaves.h"
#include "BlockLog.h"
#include "BlockMagmaBlock.h"
#include "BlockNetherrack.h"
#include "BlockObsidian.h"
#include "BlockPlanks.h"
#include "BlockPortal.h"
#include "BlockProfiles.h"
#include "BlockRedstoneOre.h"
#include "BlockSapling.h"
#include "BlockSand.h"
#include "BlockSandstone.h"
#include "BlockSign.h"
#include "BlockSlab.h"
#include "BlockSnow.h"
#include "BlockSnowLayer.h"
#include "BlockSoulSand.h"
#include "BlockStone.h"
#include "BlockStoneBricks.h"
#include "BlockTNT.h"
#include "BlockTorch.h"
#include "BlockWater.h"
#include "BlockWaterFlowing.h"
#include "BlockWheat.h"
#include "BlockWood.h"
#include "BlockWoodStairs.h"
#include "BlockGlowstone.h"
#include "BlockIds.h"
#include <memory>
namespace cursestone::block {
namespace {
template <typename T>
std::unique_ptr<T> make_id() {
    return std::make_unique<T>();
}
}

void register_all_blocks() {
    Block::registerBlock(std::make_unique<BlockAir>());
    Block::registerBlock(std::make_unique<BlockBedrock>());
    Block::registerBlock(std::make_unique<BlockStone>());
    Block::registerBlock(std::make_unique<BlockDirt>());
    Block::registerBlock(std::make_unique<BlockGrass>());
    Block::registerBlock(std::make_unique<BlockCobblestone>());
    Block::registerBlock(std::make_unique<BlockPlanks>());
    Block::registerBlock(std::make_unique<BlockLog>());
    Block::registerBlock(std::make_unique<BlockLeaves>());
    Block::registerBlock(std::make_unique<BlockSand>());
    Block::registerBlock(std::make_unique<BlockSandstone>());
    Block::registerBlock(std::make_unique<BlockGravel>());
    Block::registerBlock(std::make_unique<BlockGlass>());
    Block::registerBlock(std::make_unique<BlockGlassPane>());
    Block::registerBlock(std::make_unique<BlockIce>());
    Block::registerBlock(std::make_unique<BlockSnow>());
    // Snow layer (78) — without a registered flyweight every Block::get(78)
    // came back null: the layer read as a full opaque block to the light
    // pass, refused placements into itself, and the vanilla replaceable-
    // target rule could never fire for it.
    Block::registerBlock(std::make_unique<BlockSnowLayer>());
    Block::registerBlock(std::make_unique<BlockGlowstone>());
    Block::registerBlock(std::make_unique<BlockNetherrack>());
    Block::registerBlock(std::make_unique<BlockSoulSand>());
    Block::registerBlock(std::make_unique<BlockObsidian>());
    Block::registerBlock(std::make_unique<BlockPortal>());
    Block::registerBlock(std::make_unique<BlockDiamond>());
    Block::registerBlock(std::make_unique<BlockDiamondOre>());
    Block::registerBlock(std::make_unique<BlockGold>());
    Block::registerBlock(std::make_unique<BlockGoldOre>());
    Block::registerBlock(std::make_unique<BlockIron>());
    Block::registerBlock(std::make_unique<BlockIronOre>());
    Block::registerBlock(std::make_unique<BlockLapisOre>());
    Block::registerBlock(std::make_unique<BlockRedstoneOre>());
    Block::registerBlock(std::make_unique<BlockEmerald>());
    Block::registerBlock(std::make_unique<BlockTNT>());
    Block::registerBlock(std::make_unique<BlockTorch>());
    Block::registerBlock(std::make_unique<BlockFire>());
    Block::registerBlock(std::make_unique<BlockFarmland>());
    Block::registerBlock(std::make_unique<BlockSapling>());
    Block::registerBlock(std::make_unique<BlockWheat>());
    Block::registerBlock(std::make_unique<BlockSign>());
    Block::registerBlock(std::make_unique<BlockSlab>());
    Block::registerBlock(std::make_unique<BlockChest>());
    Block::registerBlock(std::make_unique<BlockFurnace>());
    Block::registerBlock(std::make_unique<BlockLava>());
    Block::registerBlock(std::make_unique<BlockLavaFlowing>());
    Block::registerBlock(std::make_unique<BlockWater>());
    Block::registerBlock(std::make_unique<BlockWaterFlowing>());
    Block::registerBlock(std::make_unique<BlockWood>());
    Block::registerBlock(std::make_unique<BlockWoodStairs>());
    Block::registerBlock(std::make_unique<BlockStoneBricks>());
    Block::registerBlock(std::make_unique<BlockMagmaBlock>());
    // Anvil (145) — existed in MCPE 0.15.10 (BlockIds.h carried the id
    // all along); it was simply never registered, which left Block::get
    // (145) == nullptr (crash risk on support checks that do not null-
    // test, e.g. the bed-support check) and, with the falling-block
    // physics, an unregistered anvil could not fall. Registered LAST so
    // it does not disturb the ids above if something else re-registers.
    Block::registerBlock(std::make_unique<BlockAnvil>());

    // Coal ore (16) — the flyweight class existed all along but never
    // made it into this list, so every coal vein underground handed
    // Block::get() a null for the bare-deref call sites (join settle,
    // bed support, egg ground scan).
    Block::registerBlock(std::make_unique<BlockCoalOre>());

    // Palette ids real worlds carry without a bespoke class (see
    // BlockProfiles.h). Ground cover must not read as solid — the
    // reported join crash was a saved join spot inside tall grass (31)
    // dereferencing the null flyweight in the join settle — and thin
    // decor must not eat skylight, so both groups register with their
    // real profile instead of the generic fallback's solid shape. The
    // plain material blocks get their exact id and name on top of
    // fallback-equal behavior.
    Block::registerBlock(std::make_unique<BlockPlantLike>(TALL_GRASS_ID, "Tall Grass"));
    Block::registerBlock(std::make_unique<BlockPlantLike>(DEAD_BUSH, "Dead Bush"));
    Block::registerBlock(std::make_unique<BlockPlantLike>(DANDELION_ID, "Dandelion"));
    Block::registerBlock(std::make_unique<BlockPlantLike>(FLOWER, "Poppy"));
    Block::registerBlock(std::make_unique<BlockPlantLike>(BROWN_MUSHROOM, "Brown Mushroom"));
    Block::registerBlock(std::make_unique<BlockPlantLike>(RED_MUSHROOM, "Red Mushroom"));
    Block::registerBlock(std::make_unique<BlockPlantLike>(SUGARCANE, "Sugarcane"));
    Block::registerBlock(std::make_unique<BlockPlantLike>(DOUBLE_PLANT, "Double Plant"));

    Block::registerBlock(std::make_unique<BlockThinDecor>(BED, "Bed Block"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(COBWEB_ID, "Cobweb"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(REDSTONE_WIRE, "Redstone Dust"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(WOODEN_DOOR, "Wooden Door"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(LADDER_ID, "Ladder"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(RAIL, "Rail"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(IRON_DOOR, "Iron Door"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(LEVER, "Lever"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(STONE_PRESSURE_PLATE, "Stone Pressure Plate"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(WOOD_PRESSURE_PLATE, "Wood Pressure Plate"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(STONE_BUTTON, "Stone Button"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(FENCE_ID, "Fence"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(TRAPDOOR_ID, "Trapdoor"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(IRON_BARS_ID, "Iron Bars"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(VINE_ID, "Vines"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(WATER_LILY, "Lily Pad"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(TRAPDOOR_IRON, "Iron Trapdoor"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(LEAVES_2, "Leaves"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(CACTUS_ID, "Cactus"));

    Block::registerBlock(std::make_unique<BlockSolidLike>(WOOL, "Wool"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(DOUBLE_SLAB_ID, "Double Stone Slab"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(BRICKS, "Bricks"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(BOOKSHELF, "Bookshelf"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(MOSSY_COBBLESTONE, "Mossy Cobblestone"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(MOB_SPAWNER, "Mob Spawner"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(WORKBENCH, "Crafting Table"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(COBBLE_STAIRS, "Cobblestone Stairs"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(CLAY, "Clay"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(PUMPKIN_ID, "Pumpkin"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(MONSTER_EGG_BLOCK, "Monster Stone Egg"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(HUGE_MUSHROOM_BROWN, "Brown Mushroom Block"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(HUGE_MUSHROOM_RED, "Red Mushroom Block"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(MELON_BLOCK_ID, "Melon"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(MYCELIUM, "Mycelium"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(WOOD_2, "Log"));

    // Remaining 1.1.x palette blocks the era reference registers: plain
    // material blocks, decor and light sources with no bespoke server
    // behavior. Each id the creative catalog carries must resolve to a
    // real flyweight so placing it hands the client back the exact id
    // and the light tables mirror the vanilla emission.
    Block::registerBlock(std::make_unique<BlockEmeraldOre>());

    // Thin decor (walk-through, no support, never replaceable).
    Block::registerBlock(std::make_unique<BlockThinDecor>(WALL_SIGN, "Wall Sign"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(POWERED_RAIL, "Powered Rail"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(DETECTOR_RAIL, "Detector Rail"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(ACTIVATOR_RAIL, "Activator Rail"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(TRIPWIRE, "Tripwire"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(TRIPWIRE_HOOK, "Tripwire Hook"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(WOODEN_BUTTON, "Wooden Button"));
    Block::registerBlock(
        std::make_unique<BlockThinDecor>(WEIGHTED_PRESSURE_PLATE_LIGHT, "Light Weighted Pressure Plate"));
    Block::registerBlock(
        std::make_unique<BlockThinDecor>(WEIGHTED_PRESSURE_PLATE_HEAVY, "Heavy Weighted Pressure Plate"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(UNPOWERED_REPEATER, "Unpowered Repeater"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(POWERED_REPEATER, "Powered Repeater"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(PUMPKIN_STEM, "Pumpkin Stem"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(MELON_STEM, "Melon Stem"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(NETHER_WART_BLOCK, "Nether Wart Block"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(CARROT, "Carrot Block"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(POTATO, "Potato Block"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(BEETROOT, "Beetroot Block"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(CAKE_BLOCK, "Cake Block"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(FLOWER_POT, "Flower Pot Block"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(SKULL_BLOCK, "Mob Head"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(WHITE_CARPET, "Carpet"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(FENCE_GATE_ID, "Oak Fence Gate"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(FENCE_GATE_SPRUCE, "Spruce Fence Gate"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(FENCE_GATE_BIRCH, "Birch Fence Gate"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(FENCE_GATE_JUNGLE, "Jungle Fence Gate"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(FENCE_GATE_DARK_OAK, "Dark Oak Fence Gate"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(FENCE_GATE_ACACIA, "Acacia Fence Gate"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(FENCE_NETHER_BRICK, "Nether Brick Fence"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(WALL_ID, "Cobblestone Wall"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(SPRUCE_DOOR_BLOCK, "Spruce Door Block"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(BIRCH_DOOR_BLOCK, "Birch Door Block"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(JUNGLE_DOOR_BLOCK, "Jungle Door Block"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(ACACIA_DOOR_BLOCK, "Acacia Door Block"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(DARK_OAK_DOOR_BLOCK, "Dark Oak Door Block"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(CHORUS_FLOWER, "Chorus Flower"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(CHORUS_PLANT, "Chorus Plant"));
    Block::registerBlock(std::make_unique<BlockThinDecor>(GRASS_PATH, "Grass Path"));

    // Thin decor that emits light (registry mirrors the level into the
    // light tables).
    Block::registerBlock(std::make_unique<BlockThinLight>(REDSTONE_TORCH_ON, "Redstone Torch", 7));
    Block::registerBlock(std::make_unique<BlockThinLight>(BREWING_STAND, "Brewing Stand", 1));
    Block::registerBlock(std::make_unique<BlockThinLight>(END_PORTAL, "End Portal", 15));
    Block::registerBlock(std::make_unique<BlockThinLight>(END_ROD, "End Rod", 14));

    // Full solid blocks (same answers the unknown fallback gives, with
    // the exact id and name).
    Block::registerBlock(std::make_unique<BlockSolidLike>(SPONGE_ID, "Sponge"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(LAPIS_BLOCK, "Lapis Lazuli Block"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(DISPENSER, "Dispenser"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(NOTE_BLOCK, "Noteblock"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(STICKY_PISTON, "Sticky Piston"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(PISTON_ID, "Piston"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(PISTON_HEAD, "Piston Head"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(BURNING_FURNACE, "Burning Furnace"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(PUMPKIN_LIT, "Jack o'Lantern"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(BRICK_STAIRS, "Brick Stairs"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(STONE_BRICK_STAIRS, "Stone Brick Stairs"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(NETHER_BRICK, "Nether Bricks"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(NETHER_BRICK_STAIRS, "Nether Bricks Stairs"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(END_STONE, "End Stone"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(END_STONE_BRICKS, "End Stone Bricks"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(DROPPER, "Dropper"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(COCOA_BLOCK, "Cocoa Block"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(SANDSTONE_STAIRS, "Sandstone Stairs"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(SPRUCE_WOOD_STAIRS, "Spruce Wood Stairs"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(BIRCH_WOOD_STAIRS, "Birch Wood Stairs"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(JUNGLE_WOOD_STAIRS, "Jungle Wood Stairs"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(ACACIA_WOOD_STAIRS, "Acacia Wood Stairs"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(DARK_OAK_WOOD_STAIRS, "Dark Oak Wood Stairs"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(COMMAND_BLOCK, "Command Block"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(TRAPPED_CHEST, "Trapped Chest"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(REDSTONE_BLOCK, "Block of Redstone"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(QUARTZ_ORE, "Nether Quartz Ore"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(HOPPER, "Hopper"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(QUARTZ_BLOCK, "Quartz Block"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(QUARTZ_STAIRS, "Quartz Stairs"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(DOUBLE_WOODEN_SLAB, "Double Wood Slab"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(WOODEN_SLAB, "Wood Slab"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(CLAY_STAINED, "Stained Clay"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(SLIME_BLOCK, "Slime Block"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(PRISMARINE_BLOCK, "Prismarine"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(HAY_BALE, "Hay Bale"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(CLAY_HARDENED, "Hardened Clay"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(COAL_BLOCK, "Coal Block"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(PACKED_ICE, "Packed Ice"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(DAYLIGHT_DETECTOR, "Daylight Sensor"));
    Block::registerBlock(
        std::make_unique<BlockSolidLike>(DAYLIGHT_DETECTOR_INVERTED, "Inverted Daylight Sensor"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(RED_SANDSTONE, "Red Sandstone"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(RED_SANDSTONE_STAIRS, "Red Sandstone Stairs"));
    Block::registerBlock(
        std::make_unique<BlockSolidLike>(DOUBLE_RED_SANDSTONE_SLAB, "Double Red Sandstone Slab"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(RED_SANDSTONE_SLAB, "Red Sandstone Slab"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(PURPUR_BLOCK, "Purpur Block"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(PURPUR_STAIRS, "Purpur Stairs"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(SHULKER_BOX, "Shulker Box"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(CONCRETE, "Concrete"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(CONCRETE_POWDER, "Concrete Powder"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(PODZOL, "Podzol"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(STONECUTTER, "Stonecutter"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(NETHER_REACTOR, "Nether Reactor"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(CAULDRON, "Cauldron"));

    // Glazed terracotta family (one id per color on the 1.1.x palette).
    Block::registerBlock(
        std::make_unique<BlockSolidLike>(GLAZED_TERRACOTTA_PURPLE, "Purple Glazed Terracotta"));
    Block::registerBlock(
        std::make_unique<BlockSolidLike>(GLAZED_TERRACOTTA_WHITE, "White Glazed Terracotta"));
    Block::registerBlock(
        std::make_unique<BlockSolidLike>(GLAZED_TERRACOTTA_ORANGE, "Orange Glazed Terracotta"));
    Block::registerBlock(
        std::make_unique<BlockSolidLike>(GLAZED_TERRACOTTA_MAGENTA, "Magenta Glazed Terracotta"));
    Block::registerBlock(
        std::make_unique<BlockSolidLike>(GLAZED_TERRACOTTA_LIGHT_BLUE, "Light Blue Glazed Terracotta"));
    Block::registerBlock(
        std::make_unique<BlockSolidLike>(GLAZED_TERRACOTTA_YELLOW, "Yellow Glazed Terracotta"));
    Block::registerBlock(
        std::make_unique<BlockSolidLike>(GLAZED_TERRACOTTA_LIME, "Lime Glazed Terracotta"));
    Block::registerBlock(
        std::make_unique<BlockSolidLike>(GLAZED_TERRACOTTA_PINK, "Pink Glazed Terracotta"));
    Block::registerBlock(
        std::make_unique<BlockSolidLike>(GLAZED_TERRACOTTA_GRAY, "Gray Glazed Terracotta"));
    Block::registerBlock(
        std::make_unique<BlockSolidLike>(GLAZED_TERRACOTTA_SILVER, "Silver Glazed Terracotta"));
    Block::registerBlock(
        std::make_unique<BlockSolidLike>(GLAZED_TERRACOTTA_CYAN, "Cyan Glazed Terracotta"));
    Block::registerBlock(
        std::make_unique<BlockSolidLike>(GLAZED_TERRACOTTA_BLUE, "Blue Glazed Terracotta"));
    Block::registerBlock(
        std::make_unique<BlockSolidLike>(GLAZED_TERRACOTTA_BROWN, "Brown Glazed Terracotta"));
    Block::registerBlock(
        std::make_unique<BlockSolidLike>(GLAZED_TERRACOTTA_GREEN, "Green Glazed Terracotta"));
    Block::registerBlock(
        std::make_unique<BlockSolidLike>(GLAZED_TERRACOTTA_RED, "Red Glazed Terracotta"));
    Block::registerBlock(
        std::make_unique<BlockSolidLike>(GLAZED_TERRACOTTA_BLACK, "Black Glazed Terracotta"));

    // Solid blocks carrying their vanilla light emission.
    Block::registerBlock(std::make_unique<BlockSolidLight>(GLOWING_REDSTONE_ORE, "Glowing Redstone Ore", 9));
    Block::registerBlock(std::make_unique<BlockSolidLight>(ENCHANTING_TABLE, "Enchanting Table", 7));
    Block::registerBlock(std::make_unique<BlockSolidLight>(END_PORTAL_FRAME, "End Portal Frame", 1));
    Block::registerBlock(std::make_unique<BlockSolidLight>(LIT_REDSTONE_LAMP, "Lit Redstone Lamp", 15));
    Block::registerBlock(std::make_unique<BlockSolidLight>(ENDER_CHEST, "Ender Chest", 7));
    Block::registerBlock(std::make_unique<BlockSolidLight>(BEACON, "Beacon", 15));
    Block::registerBlock(std::make_unique<BlockSolidLight>(SEA_LANTERN, "Sea Lantern", 15));
    Block::registerBlock(std::make_unique<BlockSolidLight>(END_GATEWAY, "End Gateway", 15));
    Block::registerBlock(std::make_unique<BlockSolidLight>(OBSIDIAN_GLOWING, "Glowing Obsidian", 12));
    Block::registerBlock(std::make_unique<BlockSolidLike>(INVISIBLE_BEDROCK, "Invisible Bedrock"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(DRAGON_EGG, "Dragon Egg"));
    Block::registerBlock(std::make_unique<BlockSolidLike>(REDSTONE_LAMP, "Redstone Lamp"));
}
} // namespace
