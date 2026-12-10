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
// BindingsCommands — command API for Lua plugins.
//
//   commands.register(name, opts, fn)
//       opts (optional table):
//         description  text shown in /help
//         usage        usage ("/cmd <something>")
//         override     true -> OVERWRITES an existing command (e.g. the
//                      core's /kick): the original is CANCELLED at once (it
//                      keeps running forever while the plugin stays
//                      enabled) and the plugin's function replaces it.
//                      When the plugin is unloaded / on /plugins reload, the
//                      core's original command is RESTORED automatically.
//         permission   WHO can run it:
//                        "default"/"all"/"public"/absent -> everyone
//                        "op"/"admin"                    -> ops and console only
//                        any other string                -> custom node:
//                          held by ops, console, and players to whom
//                          another plugin granted the node via
//                          player.setPermission(name, node, true)
//       returns true when registered, false if the name was taken.
//   commands.registerAlias(alias, target)
//       shortcut: /alias dispatches /target (target may carry fixed
//       arguments; the ones the sender types are appended at the end). The
//       alias dies with the plugin and the target command's permission rules.
//       false if the name was taken or invalid.
//   commands.unregisterAlias(alias)
//       removes ONE alias registered by THIS plugin (cleanup in onDisable
//       or to rebuild a shortcut). The software's native aliases and those of
//       other plugins cannot be dropped this way. true if it existed.
//   commands.reply(sender, msg)
//       answers whoever ran the command (console -> log, player ->
//       sendMessage). `sender` is the plain table handed out by the
//       command: { name, isConsole, isOp }.
//
// Registered commands appear in /help (with their description) if the
// sender has permission to use them.
//
// Note: SimpleCommandMap looks the command up by EXACT name, without
// normalization — that is why the name is lowercased here before
// registering it.
#include "plugin/backends/lua/LuaBindings.h"
#include "plugin/backends/lua/LuaPlugin.h"
#include "plugin/backends/lua/LuaCommand.h"
#include "Server.h"
#include "command/SimpleCommandMap.h" // full CommandMap definition
#include "Player.h"
#include "utils/MainLogger.hpp"
#include "utils/Utils.hpp"
#include <string>

namespace cursestone::plugin {

namespace {

} // namespace

namespace csbridge {

// commands.register(name, opts, fn) -> boolean
int commands_register(lua_State* L) {
    // 1. Name (required), lowercased.
    std::string name = utils::toLower(luaL_checkstring(L, 1));

    // 2. opts: optional table. Read description / usage / permission / override.
    std::string description, usage;
    LuaCommand::PermMode mode = LuaCommand::PermMode::PUBLIC;
    std::string node;
    bool overrideCmd = false;
    if (lua_istable(L, 2)) {
        lua_getfield(L, 2, "description");
        if (const char* s = lua_tostring(L, -1))
            description = s;
        lua_pop(L, 1);
        lua_getfield(L, 2, "usage");
        if (const char* s = lua_tostring(L, -1))
            usage = s;
        lua_pop(L, 1);
        lua_getfield(L, 2, "override");
        overrideCmd = lua_toboolean(L, -1) != 0;
        lua_pop(L, 1);
        lua_getfield(L, 2, "permission");
        if (const char* s = lua_tostring(L, -1)) {
            std::string p = utils::toLower(s);
            if (p == "op" || p == "admin") {
                mode = LuaCommand::PermMode::OP;
            } else if (p != "default" && p != "all" && p != "public" && p != "everyone" &&
                       p != "todos") {
                mode = LuaCommand::PermMode::NODE;
                node = s; // the node is kept as-is (not lowercased)
            }
            // default/all/public/everyone -> PUBLIC (already the default)
        }
        lua_pop(L, 1);
    }

    // 3. fn (arg 3) must be a function -> store as a ref in the registry.
    luaL_checktype(L, 3, LUA_TFUNCTION);
    lua_pushvalue(L, 3);
    int fnRef = luaL_ref(L, LUA_REGISTRYINDEX);

    // 4. Register the command in the server's CommandMap. With
    //    override=true the command OVERWRITES the existing one (the original
    //    stays as fallback and comes back only when this plugin is unloaded).
    LuaPlugin* pl = LuaPlugin::from(L);
    auto cmd = std::make_unique<LuaCommand>(pl, fnRef, name, description, usage, mode, node);
    bool ok = false;
    if (overrideCmd) {
        auto* map = Server::getInstance().getCommandMap();
        Command* displaced = map->getCommand(name);
        ok = map->overrideCommand(std::move(cmd));
        if (ok && displaced) {
            utils::MainLogger::get().info("[" + pl->name() + "] overrode command /" + name +
                                          " (original cancelled, restored on plugin unload)");
        }
    } else {
        ok = Server::getInstance().getCommandMap()->registerCommand(std::move(cmd));
    }

    // 5. If the name was already taken: release the ref and warn.
    if (!ok) {
        luaL_unref(L, LUA_REGISTRYINDEX, fnRef);
        utils::MainLogger::get().warn("[" + pl->name() + "] command '" + name + "' already exists");
        lua_pushboolean(L, 0);
        return 1;
    }
    lua_pushboolean(L, 1);
    return 1;
}

// commands.registerAlias(alias, target) -> boolean
//
// Registers a shortcut: typing /alias dispatches /target. target may be
// "command" or "command with fixed args" — the arguments the sender types
// are appended after the fixed ones. Real commands always win (a name
// taken by a command or another alias is rejected), the alias dies with
// the plugin (/plugins reload or unload drops it), and the TARGET
// command's permission still gates the call.
//
//   commands.registerAlias("spawn", "tp world spawn")
//   commands.registerAlias("gmc", "gamemode 1")
int commands_register_alias(lua_State* L) {
    const char* alias = luaL_checkstring(L, 1);
    const char* target = luaL_checkstring(L, 2);
    LuaPlugin* pl = LuaPlugin::from(L);

    bool ok = Server::getInstance().getCommandMap()->registerAlias(alias, target, pl);
    if (!ok) {
        utils::MainLogger::get().warn("[" + pl->name() + "] alias '/" + std::string(alias) +
                                      "' rejected (name taken, empty, or self-targeted)");
    } else {
        // Honest heads-up, not a failure: the alias may point at a command
        // a LATER plugin registers, but a typo stays silent otherwise.
        const std::string lowered = utils::toLower(target);
        const std::string tName = lowered.substr(0, lowered.find(' '));
        if (!Server::getInstance().getCommandMap()->getCommand(tName))
            utils::MainLogger::get().warn("[" + pl->name() + "] alias '/" + std::string(alias) +
                                          "' -> '/" + tName + "' (target not registered yet)");
    }
    lua_pushboolean(L, ok ? 1 : 0);
    return 1;
}

// commands.unregisterAlias(alias) -> boolean
//
// Removes an alias THIS plugin registered earlier (onDisable-time cleanup,
// or re-pointing a shortcut). The software's native aliases and other
// plugins' aliases cannot be dropped through it; false means the name was
// not an owned alias.
int commands_unregister_alias(lua_State* L) {
    const char* alias = luaL_checkstring(L, 1);
    LuaPlugin* pl = LuaPlugin::from(L);
    lua_pushboolean(
        L, Server::getInstance().getCommandMap()->unregisterAlias(alias, pl) ? 1 : 0);
    return 1;
}

// commands.reply(sender, msg)
int commands_reply(lua_State* L) {
    luaL_checktype(L, 1, LUA_TTABLE);
    const char* msg = luaL_checkstring(L, 2);

    lua_getfield(L, 1, "isConsole");
    bool isConsole = lua_toboolean(L, -1) != 0;
    lua_pop(L, 1);

    if (isConsole) {
        // Console: the "reply" goes to the log.
        utils::MainLogger::get().info(msg);
        return 0;
    }

    lua_getfield(L, 1, "name");
    const char* name = lua_tostring(L, -1);
    lua_pop(L, 1);
    if (name) {
        Player* p = Server::getInstance().getPlayerExact(name);
        if (p)
            p->sendMessage(msg);
    }
    return 0;
}

} // namespace csbridge

void bindCommands(lua_State* L) {
    // G4: commands.* is descriptor-created (CommandsApi bridges).
    (void)L;
}

} // namespace cursestone::plugin
