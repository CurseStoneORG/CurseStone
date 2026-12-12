/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
| |   | | | '__/ __|/ _ \`--. \ __/ _ \| '_ \ / _ \
| \__/\ |_| | |  \__ \  __/\__/ / || (_) | | | |  __/
 \____/\__,_|_|  |___/\___\____/ \__\___/|_| |_|\___/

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
#include "SeedCommand.h"
#include "Player.h"
#include "Server.h"
#include "world/World.h"
#include <string>
#include <vector>

namespace cursestone {

// Multiworld rule: a player reads the seed of the world they stand in;
// the console reads the default world's.
bool SeedCommand::execute(CommandSender* sender, const std::string&,
                          const std::vector<std::string>&) {
    world::World* lvl = nullptr;
    if (auto* p = dynamic_cast<Player*>(sender))
        lvl = p->getWorld();
    if (!lvl)
        lvl = Server::getInstance().getDefaultWorld();
    if (!lvl)
        return true;
    const std::string seed = std::to_string(lvl->seed());
    sender->sendTranslatable("commands.seed.success", "Seed: " + seed, {seed});
    return true;
}

} // namespace cursestone
