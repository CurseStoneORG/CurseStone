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
// LuaCommand — implementation of the console-thread -> main-thread bridge.
#include "plugin/backends/lua/LuaCommand.h"
#include "plugin/PluginManager.h"
#include "scheduler/ServerScheduler.h"
#include "scheduler/CallbackTask.h"
#include <memory>
#include <string>
#include <vector>

namespace cursestone::plugin {

// Permission criterion (dispatch() and /help call it). Same thread as
// dispatch: for players it is the main thread, just like the normal
// commands that already use hasPermission there.
bool LuaCommand::canUse(CommandSender* sender) const {
    switch (mode_) {
    case PermMode::PUBLIC:
        return true;
    case PermMode::OP:
        // Ops and console pass; a normal player with the command's
        // node granted explicitly does too.
        return sender->isOp() || sender->hasPermission("cursestone.command." + name());
    case PermMode::NODE:
        // The custom node takes precedence; ops are admins and always pass.
        return sender->hasPermission(node_) || sender->isOp();
    }
    return false;
}

bool LuaCommand::execute(CommandSender* sender, const std::string&,
                         const std::vector<std::string>& args) {
    // 1. Copy the sender data right away. The `sender` pointer cannot
    //    be used after enqueue: when the command comes from the
    //    console it is a local variable of the CommandReader thread.
    //    (the permission check was already done by canUse() in dispatch().)
    std::string senderName = sender->getName();
    bool isConsole = (senderName == "CONSOLE");
    bool isOp = sender->isOp();

    // 2. Plugin disabled: respond and do not call into Lua.
    if (!plugin_->isEnabled()) {
        sender->sendMessage("That plugin is disabled.");
        return true;
    }

    // 3. Enqueue the Lua execution for the next tick (main thread).
    //    The LuaPlugin* pointer is NOT captured: between this tick and the
    //    next a /plugins reload can destroy the object (and its
    //    lua_State) — keeping it here would be a use-after-free. The
    //    name and the function ref are captured instead; on the next tick
    //    it resolves against PluginManager::find() and checks that the
    //    ref is still a function of the plugin's LIVE state.
    std::string pluginName = plugin_->name();
    int fnRef = fnRef_;
    auto task = std::make_shared<scheduler::CallbackTask>(
        [pluginName, fnRef, senderName, isConsole, isOp, args]() {
            // The breaker path is the only place that downcasts without a
            // dynamic_cast: this command belongs to a Lua plugin, so the
            // base pointer find() returns is always a LuaPlugin here.
            auto* plugin = static_cast<LuaPlugin*>(PluginManager::get().find(pluginName));
            if (!plugin || !plugin->isEnabled())
                return;
            lua_State* L = plugin->L();

            lua_pushvalue(L, LUA_REGISTRYINDEX);
            lua_rawgeti(L, -1, fnRef);
            bool haveFn = lua_isfunction(L, -1);
            lua_remove(L, -2); // removes the registry table, leaves fn/nil
            if (!haveFn) {     // ref from a previous state (after reload)
                lua_pop(L, 1);
                return;
            }

            // Sender table: { name, isConsole, isOp }
            lua_createtable(L, 0, 3);
            lua_pushstring(L, senderName.c_str());
            lua_setfield(L, -2, "name");
            lua_pushboolean(L, isConsole ? 1 : 0);
            lua_setfield(L, -2, "isConsole");
            lua_pushboolean(L, isOp ? 1 : 0);
            lua_setfield(L, -2, "isOp");

            // Args table: list of strings (without the command name).
            lua_createtable(L, (int)args.size(), 0);
            for (size_t i = 0; i < args.size(); ++i) {
                lua_pushstring(L, args[i].c_str());
                lua_rawseti(L, -2, (int)(i + 1));
            }

            plugin->pcall(2, 0); // consume fn + 2 args
        });

    // 4. Schedule with delay 0 (runs on the next tick) and return true:
    //    the command "was accepted", although the effect is asynchronous.
    scheduler::ServerScheduler::get().scheduleSync(task, 0, 0);
    return true;
}

}
