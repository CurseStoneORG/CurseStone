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
#include "TitleCommand.h"
#include "Server.h"
#include "Player.h"
#include "network/protocol/SetTitlePacket.h"
#include "utils/TextColor.h"
#include <memory>
#include <string>
#include <vector>

namespace cursestone {
namespace {

void sendUsage(CommandSender* sender) {
    // commands.title.usage = "/title <player> <title|subtitle|clear|reset|times> ..."
    // — the vanilla template; console reads the same line as the fallback.
    sender->sendTranslatable("commands.generic.usage", "Usage: /title <player> <title|subtitle|actionbar|clear|reset|times> ...",
                             {"/title <player> <title|subtitle|actionbar|clear|reset|times> ..."}, TC::RED);
}

} // namespace

bool TitleCommand::execute(CommandSender* sender, const std::string&,
                           const std::vector<std::string>& args) {
    // Vanilla /title names the target player first; there is no
    // sender-default like /gamemode's.
    if (args.size() < 2) {
        sendUsage(sender);
        return true;
    }
    Player* target = Server::getInstance().getPlayer(args[0]);
    if (!target) {
        sender->sendTranslatable("commands.generic.player.notFound",
                                 "That player cannot be found: " + args[0], {}, TC::RED);
        return true;
    }

    const std::string& sub = args[1];
    if (sub == "clear") {
        target->removeTitles();
    } else if (sub == "reset") {
        // One TYPE_RESET packet: the client hides every layer and
        // restores its default fade durations, exactly the vanilla reset.
        auto pk = std::make_shared<network::protocol::SetTitlePacket>();
        pk->type = network::protocol::SetTitlePacket::TYPE_RESET;
        target->sendPacket(pk);
    } else if (sub == "title" || sub == "subtitle" || sub == "actionbar") {
        if (args.size() < 3) {
            sendUsage(sender);
            return true;
        }
        std::string text = args[2];
        for (size_t i = 3; i < args.size(); ++i)
            text += " " + args[i];
        if (sub == "title") {
            // Negative default durations keep the client's fade settings,
            // so only the title layer rides the wire — the vanilla path.
            target->sendTitle(text);
        } else if (sub == "subtitle") {
            // A subtitle-only update must not carry a title layer: the
            // client keeps the queued subtitle for the next title instead
            // of showing both layers now.
            auto pk = std::make_shared<network::protocol::SetTitlePacket>();
            pk->type = network::protocol::SetTitlePacket::TYPE_SUB_TITLE;
            pk->title = text;
            target->sendPacket(pk);
        } else {
            target->addActionBarMessage(text);
        }
    } else if (sub == "times") {
        if (args.size() < 5) {
            sendUsage(sender);
            return true;
        }
        int durations[3];
        for (int i = 0; i < 3; ++i) {
            try {
                durations[i] = std::stoi(args[2 + i]);
            } catch (...) {
                // The offending token rides as the %s of the client's
                // "'%s' is not a valid number" template.
                sender->sendTranslatable("commands.generic.num.invalid",
                                         "'" + args[2 + i] + "' is not a valid number",
                                         {args[2 + i]}, TC::RED);
                return true;
            }
        }
        target->setTitleDuration(durations[0], durations[1], durations[2]);
    } else {
        sendUsage(sender);
        return true;
    }

    // commands.title.success — the vanilla feedback line, no parameters.
    sender->sendTranslatable("commands.title.success", "Title command successfully executed", {});
    return true;
}

} // namespace cursestone
