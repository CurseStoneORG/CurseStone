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
#include "utils/TextColor.h"
#include "GamemodeCommand.h"
#include "Server.h"
#include "Player.h"
#include "network/protocol/SetPlayerGameTypePacket.h"
#include "network/protocol/AdventureSettingsPacket.h"
#include <string>
namespace cursestone {
bool GamemodeCommand::execute(CommandSender* sender, const std::string&,
                              const std::vector<std::string>& args) {
    if (args.empty()) {
        sender->sendTranslatable("commands.generic.usage", "Usage: /gamemode <0|1|2> [player]",
                                 {"/gamemode <mode> [player]"}, TC::RED);
        return true;
    }
    int gm = -1;
    if (args[0] == "0" || args[0] == "s" || args[0] == "survival")
        gm = 0;
    else if (args[0] == "1" || args[0] == "c" || args[0] == "creative")
        gm = 1;
    else if (args[0] == "2" || args[0] == "a" || args[0] == "adventure")
        gm = 2;
    else {
        try {
            gm = std::stoi(args[0]);
        } catch (...) {}
    }
    if (gm < 0 || gm > 2) {
        sender->sendTranslatable("commands.gamemode.fail.invalid",
                                 "Invalid gamemode: " + args[0], {args[0]}, TC::RED);
        return true;
    }
    Player* target = nullptr;
    if (args.size() >= 2) {
        target = Server::getInstance().getPlayer(args[1]);
        if (!target) {
            sender->sendTranslatable("commands.generic.player.notFound",
                                     "Player not found: " + args[1], {}, TC::RED);
            return true;
        }
    } else {
        target = dynamic_cast<Player*>(sender);
        if (!target) {
            sender->sendMessage("Console must specify a player: /gamemode " + args[0] +
                                " <player>");
            return true;
        }
    }
    target->setGamemode(gm);
    auto sg = std::make_shared<network::protocol::SetPlayerGameTypePacket>();
    sg->gamemode = gm;
    target->sendPacket(sg);
    // Send AdventureSettings with correct flags (mirror the reference server sendSettings;
    // 1.1.x bit layout, auto-jump included — the client only steps up
    // single blocks when the server advertises it)
    using AS = network::protocol::AdventureSettingsPacket;
    auto as = std::make_shared<network::protocol::AdventureSettingsPacket>();
    uint32_t flags = 0;
    if (gm == 2 || gm == 3)
        flags |= AS::FLAG_WORLD_IMMUTABLE;
    flags |= AS::FLAG_AUTO_JUMP;
    flags |= AS::FLAG_NO_PVP;
    flags |= AS::FLAG_NO_PVM;
    flags |= AS::FLAG_NO_MVP;
    if (gm == 1 || gm == 3)
        flags |= AS::FLAG_ALLOW_FLIGHT;
    if (gm == 3)
        flags |= AS::FLAG_NO_CLIP;
    as->flags = flags;
    as->userPermission = target->isOp() ? AS::PERMISSION_OPERATOR : AS::PERMISSION_NORMAL;
    target->sendPacket(as);
    // The vanilla gamemode names ride as the last parameter; the client
    // templates slot them at %3$s (commands.gamemode.success.self/other).
    std::string gmName = gm == 0 ? "Survival" : (gm == 1 ? "Creative" : "Adventure");
    if (args.size() >= 2) {
        // The affected player is told too (vanilla gameMode.changed).
        if (target != dynamic_cast<Player*>(sender))
            target->sendTranslation("gameMode.changed");
        sender->sendTranslatable(
            "commands.gamemode.success.other",
            "Set " + target->getName() + "'s game mode to " + gmName,
            {"", target->getName(), gmName});
    } else {
        sender->sendTranslatable("commands.gamemode.success.self",
                                 "Set own game mode to " + gmName, {"", "", gmName});
    }
    return true;
}
} // namespace
