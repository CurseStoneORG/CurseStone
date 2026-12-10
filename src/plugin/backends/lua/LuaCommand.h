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
// LuaCommand — a command registered from Lua via commands.register().
//
// PERMISSIONS: the `permission` field of commands.register decides WHO can
// run it and is checked in canUse() (called by SimpleCommandMap::
// dispatch() BEFORE execute(), and by /help to filter the list):
//
//   PUBLIC  ("default"/absent)  -> anyone
//   OP      ("op"/"admin")      -> ops, console, or the cursestone.command.<name> node
//   NODE    (any other string)  -> whoever holds the granted node
//                                  (player.setPermission) or an op
//
// ⚠️ THREADS: execute() may run on the CommandReader thread (console)
// or on the main thread (players). Lua is NOT thread-safe, so
// execute() NEVER calls Lua directly: it copies the sender data
// (the pointer does NOT survive: on console it is a local variable of the
// CommandReader), enqueues a CallbackTask with ServerScheduler::scheduleSync
// and the callback runs next tick, on the main thread.
#pragma once
#include "cursestone/CsExport.h"
#include "command/Command.h"
#include "plugin/backends/lua/LuaPlugin.h"

namespace cursestone::plugin {

class CS_API LuaCommand : public Command {
  public:
    enum class PermMode { PUBLIC, OP, NODE };

    LuaCommand(LuaPlugin* plugin, int fnRef, std::string name, std::string description,
               std::string usage, PermMode mode, std::string node)
        : Command(std::move(name), std::move(description), std::move(usage), ""), plugin_(plugin),
          fnRef_(fnRef), mode_(mode), node_(std::move(node)) {
    }

    // Permission criterion of THIS command (see the class doc).
    bool canUse(CommandSender* sender) const override;

    // Owner for SimpleCommandMap::unregisterByOwner: /plugins reload
    // removes this plugin's commands BEFORE closing its lua_State
    // (fnRef_'s refs point at that state's registry).
    void* owner() const override {
        return plugin_;
    }

    bool execute(CommandSender* sender, const std::string& label,
                 const std::vector<std::string>& args) override;

  private:
    LuaPlugin* plugin_;
    int fnRef_;
    PermMode mode_;
    std::string node_; // only in NODE mode
};

}
