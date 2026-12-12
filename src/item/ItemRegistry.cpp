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
#include "Item.h"
#include "ItemTool.h"
#include "ItemArmor.h"
#include "ItemFood.h"
#include "ItemApple.h"
#include "ItemBread.h"
#include "ItemRawBeef.h"
#include "ItemSteak.h"
#include "ItemRawPorkchop.h"
#include "ItemCookedPorkchop.h"
#include "ItemRawChicken.h"
#include "ItemCookedChicken.h"
#include "ItemCarrot.h"
#include "ItemMelon.h"
#include "ItemGoldenApple.h"
#include "ItemEnchantedGoldenApple.h"
#include "ItemCookie.h"
#include "ItemFish.h"
#include "ItemCookedFish.h"
#include "ItemBakedPotato.h"
#include "ItemGoldenCarrot.h"
#include "ItemMushroomStew.h"
#include "ItemRottenFlesh.h"
#include "ItemSpiderEye.h"
#include "ItemPumpkinPie.h"
#include "ItemRawMutton.h"
#include "ItemCookedMutton.h"
#include "ItemRawRabbit.h"
#include "ItemCookedRabbit.h"
#include "ItemRabbitStew.h"
#include "ItemBeetroot.h"
#include "ItemBeetrootSoup.h"
#include "ItemDiamond.h"
#include "ItemIronIngot.h"
#include "ItemGoldIngot.h"
#include "ItemCoal.h"
#include "ItemStick.h"
#include "ItemFlint.h"
#include "ItemFeather.h"
#include "ItemLeather.h"
#include "ItemGunpowder.h"
#include "ItemEmerald.h"
#include "ItemRedstone.h"
#include "ItemSugar.h"
#include "ItemArrow.h"
#include "ItemSnowball.h"
#include "ItemEgg.h"
#include "ItemSign.h"
#include "ItemBucket.h"
#include "ItemWheat.h"
#include "ItemWheatSeeds.h"
#include "ItemSugarcane.h"
#include "ItemBow.h"
#include "ItemPotion.h"
#include "ItemSplashPotion.h"
#include "ItemExpBottle.h"
#include "ItemFlintSteel.h"
#include "ItemShears.h"
#include "ItemAxeWooden.h"
#include "ItemAxeStone.h"
#include "ItemAxeIron.h"
#include "ItemAxeGolden.h"
#include "ItemAxeDiamond.h"
#include "ItemPickaxeWooden.h"
#include "ItemPickaxeStone.h"
#include "ItemPickaxeIron.h"
#include "ItemPickaxeGolden.h"
#include "ItemPickaxeDiamond.h"
#include "ItemShovelWooden.h"
#include "ItemShovelStone.h"
#include "ItemShovelIron.h"
#include "ItemShovelGolden.h"
#include "ItemShovelDiamond.h"
#include "ItemSwordWooden.h"
#include "ItemSwordStone.h"
#include "ItemSwordIron.h"
#include "ItemSwordGolden.h"
#include "ItemSwordDiamond.h"
#include "ItemHoeWooden.h"
#include "ItemHoeStone.h"
#include "ItemHoeIron.h"
#include "ItemHoeGolden.h"
#include "ItemHoeDiamond.h"
#include "ItemIronHelmet.h"
#include "ItemIronChestplate.h"
#include "ItemIronLeggings.h"
#include "ItemIronBoots.h"
#include "ItemDiamondHelmet.h"
#include "ItemDiamondChestplate.h"
#include "ItemDiamondLeggings.h"
#include "ItemDiamondBoots.h"
#include "ItemLeatherHelmet.h"
#include "ItemLeatherChestplate.h"
#include "ItemLeatherLeggings.h"
#include "ItemLeatherBoots.h"
#include "ItemGoldHelmet.h"
#include "ItemGoldChestplate.h"
#include "ItemGoldLeggings.h"
#include "ItemGoldBoots.h"
#include "ItemBowl.h"
#include "ItemPainting.h"
#include "ItemWoodenDoor.h"
#include "ItemMinecart.h"
#include "ItemIronDoor.h"
#include "ItemBoat.h"
#include "ItemBrick.h"
#include "ItemClay.h"
#include "ItemPaper.h"
#include "ItemSlimeball.h"
#include "ItemMinecartChest.h"
#include "ItemCompass.h"
#include "ItemFishingRod.h"
#include "ItemClock.h"
#include "ItemGlowstoneDust.h"
#include "ItemDye.h"
#include "ItemBone.h"
#include "ItemCake.h"
#include "ItemRepeater.h"
#include "ItemString.h"
#include "ItemGoldNugget.h"
#include "ItemNetherWart.h"
#include "ItemGlassBottle.h"
#include "ItemFermentedSpiderEye.h"
#include "ItemBlazePowder.h"
#include "ItemMagmaCream.h"
#include "ItemBrewingStand.h"
#include "ItemCauldron.h"
#include "ItemEyeOfEnder.h"
#include "ItemGlisteringMelon.h"
#include "ItemSpawnEgg.h"
#include "ItemFireCharge.h"
#include "ItemItemFrame.h"
#include "ItemFlowerPot.h"
#include "ItemPotato.h"
#include "ItemSkull.h"
#include "ItemNetherStar.h"
#include "ItemEnchantedBook.h"
#include "ItemNetherBrick.h"
#include "ItemQuartz.h"
#include "ItemMinecartTNT.h"
#include "ItemMinecartHopper.h"
#include "ItemPrismarineShard.h"
#include "ItemHopper.h"
#include "ItemRabbitHide.h"
#include "ItemLeatherHorseArmor.h"
#include "ItemIronHorseArmor.h"
#include "ItemGoldHorseArmor.h"
#include "ItemDiamondHorseArmor.h"
#include "ItemLeash.h"
#include "ItemNametag.h"
#include "ItemPrismarineCrystals.h"
#include "ItemEndCrystal.h"
#include "ItemSpruceDoor.h"
#include "ItemBirchDoor.h"
#include "ItemJungleDoor.h"
#include "ItemAcaciaDoor.h"
#include "ItemDarkOakDoor.h"
#include "ItemChorusFruit.h"
#include "ItemPoppedChorusFruit.h"
#include "ItemDragonsBreath.h"
#include "ItemBanner.h"
#include "ItemElytra.h"
#include "ItemShulkerShell.h"
#include "ItemTotem.h"
#include "ItemBeetrootSeeds.h"
#include "ItemRawSalmon.h"
#include "ItemClownFish.h"
#include "ItemPufferFish.h"
#include "ItemCookedSalmon.h"
#include "ItemCamera.h"
#include "ItemBook.h"
#include "ItemChainHelmet.h"
#include "ItemChainChestplate.h"
#include "ItemChainLeggings.h"
#include "ItemChainBoots.h"
#include <memory>
namespace cursestone::item {
void Item::registerAll() {
    registerItem(std::make_unique<ItemApple>());
    registerItem(std::make_unique<ItemBread>());
    registerItem(std::make_unique<ItemRawBeef>());
    registerItem(std::make_unique<ItemSteak>());
    registerItem(std::make_unique<ItemRawPorkchop>());
    registerItem(std::make_unique<ItemCookedPorkchop>());
    registerItem(std::make_unique<ItemRawChicken>());
    registerItem(std::make_unique<ItemCookedChicken>());
    registerItem(std::make_unique<ItemCarrot>());
    registerItem(std::make_unique<ItemMelon>());
    registerItem(std::make_unique<ItemGoldenApple>());
    registerItem(std::make_unique<ItemEnchantedGoldenApple>());
    registerItem(std::make_unique<ItemCookie>());
    registerItem(std::make_unique<ItemFish>());
    registerItem(std::make_unique<ItemCookedFish>());
    registerItem(std::make_unique<ItemBakedPotato>());
    registerItem(std::make_unique<ItemGoldenCarrot>());
    registerItem(std::make_unique<ItemMushroomStew>());
    registerItem(std::make_unique<ItemRottenFlesh>());
    registerItem(std::make_unique<ItemSpiderEye>());
    registerItem(std::make_unique<ItemPumpkinPie>());
    registerItem(std::make_unique<ItemRawMutton>());
    registerItem(std::make_unique<ItemCookedMutton>());
    registerItem(std::make_unique<ItemRawRabbit>());
    registerItem(std::make_unique<ItemCookedRabbit>());
    registerItem(std::make_unique<ItemRabbitStew>());
    registerItem(std::make_unique<ItemBeetroot>());
    registerItem(std::make_unique<ItemBeetrootSoup>());
    registerItem(std::make_unique<ItemDiamond>());
    registerItem(std::make_unique<ItemIronIngot>());
    registerItem(std::make_unique<ItemGoldIngot>());
    registerItem(std::make_unique<ItemCoal>());
    registerItem(std::make_unique<ItemStick>());
    registerItem(std::make_unique<ItemFlint>());
    registerItem(std::make_unique<ItemFeather>());
    registerItem(std::make_unique<ItemLeather>());
    registerItem(std::make_unique<ItemGunpowder>());
    registerItem(std::make_unique<ItemEmerald>());
    registerItem(std::make_unique<ItemRedstone>());
    registerItem(std::make_unique<ItemSugar>());
    registerItem(std::make_unique<ItemArrow>());
    registerItem(std::make_unique<ItemSnowball>());
    registerItem(std::make_unique<ItemEgg>());
    registerItem(std::make_unique<ItemSign>());
    registerItem(std::make_unique<ItemBucket>());
    registerItem(std::make_unique<ItemWheat>());
    registerItem(std::make_unique<ItemWheatSeeds>());
    registerItem(std::make_unique<ItemSugarcane>());
    registerItem(std::make_unique<ItemBow>());
    registerItem(std::make_unique<ItemPotion>());
    registerItem(std::make_unique<ItemSplashPotion>());
    registerItem(std::make_unique<ItemExpBottle>());
    registerItem(std::make_unique<ItemFlintSteel>());
    registerItem(std::make_unique<ItemShears>());
    // tools — pickaxes
    registerItem(std::make_unique<ItemPickaxeWooden>());
    registerItem(std::make_unique<ItemPickaxeStone>());
    registerItem(std::make_unique<ItemPickaxeIron>());
    registerItem(std::make_unique<ItemPickaxeGolden>());
    registerItem(std::make_unique<ItemPickaxeDiamond>());
    // axes
    registerItem(std::make_unique<ItemAxeWooden>());
    registerItem(std::make_unique<ItemAxeStone>());
    registerItem(std::make_unique<ItemAxeIron>());
    registerItem(std::make_unique<ItemAxeGolden>());
    registerItem(std::make_unique<ItemAxeDiamond>());
    // shovels
    registerItem(std::make_unique<ItemShovelWooden>());
    registerItem(std::make_unique<ItemShovelStone>());
    registerItem(std::make_unique<ItemShovelIron>());
    registerItem(std::make_unique<ItemShovelGolden>());
    registerItem(std::make_unique<ItemShovelDiamond>());
    // swords
    registerItem(std::make_unique<ItemSwordWooden>());
    registerItem(std::make_unique<ItemSwordStone>());
    registerItem(std::make_unique<ItemSwordIron>());
    registerItem(std::make_unique<ItemSwordGolden>());
    registerItem(std::make_unique<ItemSwordDiamond>());
    // hoes
    registerItem(std::make_unique<ItemHoeWooden>());
    registerItem(std::make_unique<ItemHoeStone>());
    registerItem(std::make_unique<ItemHoeIron>());
    registerItem(std::make_unique<ItemHoeGolden>());
    registerItem(std::make_unique<ItemHoeDiamond>());
    // armor
    registerItem(std::make_unique<ItemIronHelmet>());
    registerItem(std::make_unique<ItemIronChestplate>());
    registerItem(std::make_unique<ItemIronLeggings>());
    registerItem(std::make_unique<ItemIronBoots>());
    registerItem(std::make_unique<ItemDiamondHelmet>());
    registerItem(std::make_unique<ItemDiamondChestplate>());
    registerItem(std::make_unique<ItemDiamondLeggings>());
    registerItem(std::make_unique<ItemDiamondBoots>());
    registerItem(std::make_unique<ItemLeatherHelmet>());
    registerItem(std::make_unique<ItemLeatherChestplate>());
    registerItem(std::make_unique<ItemLeatherLeggings>());
    registerItem(std::make_unique<ItemLeatherBoots>());
    registerItem(std::make_unique<ItemGoldHelmet>());
    registerItem(std::make_unique<ItemGoldChestplate>());
    registerItem(std::make_unique<ItemGoldLeggings>());
    registerItem(std::make_unique<ItemGoldBoots>());

    // Remaining 1.1.x items the era reference registers: grabbable
    // stacks with their exact id and name, no bespoke behavior. Chain
    // armor follows the existing ItemArmor registration with the
    // defense points the vanilla chain material carries.
    registerItem(std::make_unique<ItemChainHelmet>());
    registerItem(std::make_unique<ItemChainChestplate>());
    registerItem(std::make_unique<ItemChainLeggings>());
    registerItem(std::make_unique<ItemChainBoots>());
    registerItem(std::make_unique<ItemBowl>());
    registerItem(std::make_unique<ItemPainting>());
    registerItem(std::make_unique<ItemWoodenDoor>());
    registerItem(std::make_unique<ItemMinecart>());
    registerItem(std::make_unique<ItemIronDoor>());
    registerItem(std::make_unique<ItemBoat>());
    registerItem(std::make_unique<ItemBrick>());
    registerItem(std::make_unique<ItemClay>());
    registerItem(std::make_unique<ItemPaper>());
    registerItem(std::make_unique<ItemBook>());
    registerItem(std::make_unique<ItemSlimeball>());
    registerItem(std::make_unique<ItemMinecartChest>());
    registerItem(std::make_unique<ItemCompass>());
    registerItem(std::make_unique<ItemFishingRod>());
    registerItem(std::make_unique<ItemClock>());
    registerItem(std::make_unique<ItemGlowstoneDust>());
    registerItem(std::make_unique<ItemDye>());
    registerItem(std::make_unique<ItemBone>());
    registerItem(std::make_unique<ItemCake>());
    registerItem(std::make_unique<ItemRepeater>());
    registerItem(std::make_unique<ItemString>());
    registerItem(std::make_unique<ItemGoldNugget>());
    registerItem(std::make_unique<ItemNetherWart>());
    registerItem(std::make_unique<ItemGlassBottle>());
    registerItem(std::make_unique<ItemFermentedSpiderEye>());
    registerItem(std::make_unique<ItemBlazePowder>());
    registerItem(std::make_unique<ItemMagmaCream>());
    registerItem(std::make_unique<ItemBrewingStand>());
    registerItem(std::make_unique<ItemCauldron>());
    registerItem(std::make_unique<ItemEyeOfEnder>());
    registerItem(std::make_unique<ItemGlisteringMelon>());
    registerItem(std::make_unique<ItemSpawnEgg>());
    registerItem(std::make_unique<ItemFireCharge>());
    registerItem(std::make_unique<ItemItemFrame>());
    registerItem(std::make_unique<ItemFlowerPot>());
    registerItem(std::make_unique<ItemPotato>());
    registerItem(std::make_unique<ItemSkull>());
    registerItem(std::make_unique<ItemNetherStar>());
    registerItem(std::make_unique<ItemEnchantedBook>());
    registerItem(std::make_unique<ItemNetherBrick>());
    registerItem(std::make_unique<ItemQuartz>());
    registerItem(std::make_unique<ItemMinecartTNT>());
    registerItem(std::make_unique<ItemMinecartHopper>());
    registerItem(std::make_unique<ItemPrismarineShard>());
    registerItem(std::make_unique<ItemHopper>());
    registerItem(std::make_unique<ItemRabbitHide>());
    registerItem(std::make_unique<ItemLeatherHorseArmor>());
    registerItem(std::make_unique<ItemIronHorseArmor>());
    registerItem(std::make_unique<ItemGoldHorseArmor>());
    registerItem(std::make_unique<ItemDiamondHorseArmor>());
    registerItem(std::make_unique<ItemLeash>());
    registerItem(std::make_unique<ItemNametag>());
    registerItem(std::make_unique<ItemPrismarineCrystals>());
    registerItem(std::make_unique<ItemEndCrystal>());
    registerItem(std::make_unique<ItemSpruceDoor>());
    registerItem(std::make_unique<ItemBirchDoor>());
    registerItem(std::make_unique<ItemJungleDoor>());
    registerItem(std::make_unique<ItemAcaciaDoor>());
    registerItem(std::make_unique<ItemDarkOakDoor>());
    registerItem(std::make_unique<ItemChorusFruit>());
    registerItem(std::make_unique<ItemPoppedChorusFruit>());
    registerItem(std::make_unique<ItemDragonsBreath>());
    registerItem(std::make_unique<ItemBanner>());
    registerItem(std::make_unique<ItemElytra>());
    registerItem(std::make_unique<ItemShulkerShell>());
    registerItem(std::make_unique<ItemTotem>());
    registerItem(std::make_unique<ItemBeetrootSeeds>());
    registerItem(std::make_unique<ItemRawSalmon>());
    registerItem(std::make_unique<ItemClownFish>());
    registerItem(std::make_unique<ItemPufferFish>());
    registerItem(std::make_unique<ItemCookedSalmon>());
    registerItem(std::make_unique<ItemCamera>());
}
} // namespace
