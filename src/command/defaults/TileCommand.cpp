/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
| \__/\ |_| | |  \__ \  __/ _ \`--. \ __/ _ \| '_ \ / _ \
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
#include "utils/TextColor.h"
#include "TileCommand.h"
#include "Server.h"
#include "Player.h"
#include "block/BlockIds.h"
#include "tile/TileChest.h"
#include "tile/TileFurnace.h"
#include "tile/TileSign.h"
#include "tile/TileSpawner.h"
#include "world/World.h"
#include <cmath>

namespace cursestone {

bool TileCommand::execute(CommandSender* sender, const std::string&,
                          const std::vector<std::string>& args) {
    // Block entities live inside a world, so the anchor is always a
    // player: the default position is that player's feet cell.
    Player* p = dynamic_cast<Player*>(sender);
    if (!p) {
        sender->sendMessage("Only players can run /tile");
        return true;
    }
    World* lvl = p->getWorld();
    if (!lvl) {
        sender->sendMessage("No world loaded");
        return true;
    }

    if (args.empty()) {
        sender->sendTranslatable("commands.generic.usage",
                                 "Usage: /tile <chest|furnace|sign|spawner> [x y z]",
                                 {"/tile <chest|furnace|sign|spawner> [x y z]"}, TC::RED);
        return true;
    }

    const std::string& type = args[0];
    uint8_t blockId;
    if (type == "chest")
        blockId = (uint8_t)block::BlockId::CHEST;
    else if (type == "furnace")
        blockId = (uint8_t)block::BlockId::FURNACE;
    else if (type == "sign")
        blockId = (uint8_t)block::BlockId::SIGN_POST;
    else if (type == "spawner" || type == "mob_spawner")
        blockId = (uint8_t)block::BlockId::MOB_SPAWNER;
    else {
        sender->sendTranslatable("commands.generic.usage",
                                 "Usage: /tile <chest|furnace|sign|spawner> [x y z]",
                                 {"/tile <chest|furnace|sign|spawner> [x y z]"}, TC::RED);
        return true;
    }

    int32_t x, y, z;
    if (args.size() >= 4) {
        try {
            x = std::stoi(args[1]);
            y = std::stoi(args[2]);
            z = std::stoi(args[3]);
        } catch (...) {
            sender->sendTranslatable("commands.generic.usage",
                                     "Usage: /tile <chest|furnace|sign|spawner> [x y z]",
                                     {"/tile <chest|furnace|sign|spawner> [x y z]"}, TC::RED);
            return true;
        }
    } else {
        x = (int32_t)std::floor(p->position().x);
        y = (int32_t)std::floor(p->position().y);
        z = (int32_t)std::floor(p->position().z);
    }
    if (y < 0 || y > 255) {
        sender->sendMessage("Y must be between 0 and 255");
        return true;
    }
    // The block write and the tile only land together on a resident chunk:
    // a tile registered beside a block write that was dropped (chunk still
    // streaming) would render as an invisible actor the client cannot open.
    if (!lvl->isChunkLoaded(x, z)) {
        sender->sendMessage("That chunk is not loaded yet — move closer or wait for it to load");
        return true;
    }

    // The block actor renders the tile, so the block↔tile pair is placed
    // together: the block write first (the chest and furnace actors are
    // born by a block update), then the tile registration and its
    // BlockEntityData broadcast. Blocks facing 2 = north on the 1.1.x
    // meta layout, the resting orientation of a placed chest.
    lvl->setBlock(x, y, z, blockId, 2);
    lvl->broadcastBlockUpdate(x, y, z);

    const world::Position pos((double)x, (double)y, (double)z);
    std::shared_ptr<tile::Tile> t;
    switch (blockId) {
    case (uint8_t)block::BlockId::CHEST:
        t = std::make_shared<tile::TileChest>(pos);
        break;
    case (uint8_t)block::BlockId::FURNACE:
        t = std::make_shared<tile::TileFurnace>(pos);
        break;
    case (uint8_t)block::BlockId::SIGN_POST:
        t = std::make_shared<tile::TileSign>(pos);
        break;
    default:
        t = std::make_shared<tile::TileSpawner>(pos);
        break;
    }
    lvl->setTile(x, y, z, t);
    p->sendBlockEntityData(x, y, z, *t, nullptr);

    // Plain text rather than a translatable key: /tile is not a vanilla
    // command, so no client lang table carries a template for it and the
    // raw key would render as-is on the player's screen.
    sender->sendMessage("Created " + type + " block entity at " + std::to_string(x) + " " +
                        std::to_string(y) + " " + std::to_string(z));
    return true;
}

} // namespace cursestone
