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
// CommandSender — anything that can issue commands (console,
// players, RCON clients). Mirrors command/CommandSender.
#pragma once
#include "cursestone/CsExport.h"
#include <string>
#include <vector>
#include <memory>
namespace cursestone {
class CS_API CommandSender {
  public:
    virtual ~CommandSender() = default;
    // Where to send messages back to.
    virtual void sendMessage(const std::string& msg) = 0;
    // Client-translatable feedback line. Senders backed by a game client
    // (Player) deliver the raw lang key + positional parameters and the
    // client renders it in its own language; senders without a language
    // table (console, logs) fall back to the plain-English line.
    // `prefix` (e.g. TC::RED) colors the line: players get it prepended to the
    // key, the console gets it prepended to the fallback.
    virtual void sendTranslatable(const std::string& key, const std::string& fallback,
                                  const std::vector<std::string>& parameters = {},
                                  const std::string& prefix = "") {
        (void)key;
        (void)parameters;
        sendMessage(prefix + fallback);
    }
    // Identity: "CONSOLE" or player username.
    virtual std::string getName() const = 0;
    // Whether the sender has the given permission node.
    virtual bool hasPermission(const std::string& perm) const = 0;
    // Whether the sender is the server console.
    virtual bool isOp() const = 0;
};
} // namespace
