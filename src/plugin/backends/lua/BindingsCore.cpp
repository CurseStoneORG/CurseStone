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
// BindingsCore — core API exposed to Lua plugins.
//
//   log.info/warn/error(msg)          prefixes "[PluginName] "
//   server.broadcast(msg)             message to all the players
//   server.players()                  list of names connected
//   server.getPlayer(name)            player handle (nil if not online);
//                                     the handle carries the NAME and each
//                                     method re-resolves the live player:
//                                     p:getName() p:isOnline() p:kill()
//                                     and the player.* actions as methods
//                                     (p:message, p:teleport, p:getHealth, ...)
//   player.message(name, msg)         message to a player (false if not exists)
//   player.tip(name, msg)             floating TIP (false if not exists)
//   player.popup(name, msg)           POPUP above the hotbar (false if not exists)
//   player.kick(name, reason)         kicks (false if not exists)
//   player.teleport(name, x, y, z)    teleports (false if not exists)
//   player.teleportWorld(name, world, teleports to another world
//                        x, y, z)     (false if not exists)
//   player.getWorld(name)             world handle of the player (nil if missing)
//   player.isOp(name)                 true if op (false if not exists)
//   player.giveItem(name, id, count, meta, customName)
//                                     adds a stack to the inventory;
//                                     customName (optional) = visible
//                                     item name (§ codes supported)
//   player.getHeldItem(name)          id, meta, count, customName of the
//                                     stack in the held hotbar slot (the
//                                     4th value is nil for an unnamed
//                                     item); all nil when the player is
//                                     not online. Building tools (a
//                                     WorldEdit-style brush) identify
//                                     themselves through the custom name
//   player.getDurability(name)        remaining durability of the held
//                                     stack, clamped at 0 (-1 when the
//                                     player is offline or holds nothing
//                                     damageable)
//   player.getMaxDurability(name)     the held item family's durability
//                                     limit (0 when it never wears)
//   player.setDurability(name, dur)   writes the held stack's remaining
//                                     durability; values clamp to
//                                     [0, max], 0 breaks the stack; false
//                                     when not damageable
//   player.setNameTag(name, tag)      nametag above the head + in the
//                                     server tab list (§ codes = ranks)
//   player.getNameTag(name)           current nametag (nil if missing)
//   player.setDisplayName(name, dn)   name used ONLY for chat
//   player.getDisplayName(name)       current display name (nil if missing)
//   player.getSkin(name)              the player's { id, data } skin pair,
//                                     data = the raw RGBA bytes
//                                     (nil when the player is not online)
//   player.setPermission(name, node, v) grants/revokes a permission node
//                                     in memory (false if the player is missing)
//   player.hasPermission(name, node)  has that node? (false if missing)
//   player.getPosition(name)          x, y, z (feet) | nil if missing
//   player.kill(name)                 kills through the normal death pipeline
//                                     (death screen, drops, event);
//                                     false if missing or already dead
//   player.getRotation(name)          yaw, pitch | nil if missing
//   player.setRotation(name, yaw, pitch) turns the player's CAMERA:
//                                     sets rotation server-side and re-syncs
//                                     the client with a MovePlayerPacket RESET
//                                     (same pattern as the anti-cheat revert and
//                                     the teleport; the 0.15 client turns the view
//                                     with that packet). false if missing.
//   player.setMotion(name, x, y, z)   pushes the player (knockback/launch):
//                                     SetEntityMotionPacket with eid=0 to the
//                                     own client (protocol convention
//                                     84 for the self-motion). false if missing.
//   scheduler.later(ticks, fn)        runs fn once after those ticks; returns id
//   scheduler.every(ticks, fn)        runs fn every those ticks; returns id
//   scheduler.cancel(id)              cancels the task
//   plugin.api                        version of the server API
//   plugin.name / .author / .version  metadata of this plugin
//   plugin.getResource(name)          reads <plugin>/resources/<name>; the ONLY
//                                     valid resource folder (nil+err if missing)
//   plugin.saveResource(name, replace) copies resources/<name> into the plugin's
//                                     data folder (installs the default
//                                     config); true | false, reason
//   plugin.listResources()            relative paths of resources/ (recursive)
//   import("core/Example")            global function: loads a Lua module
//                                     of the own plugin (looks in src/,
//                                     extension optional, with cache)
//   plugin.include("src/x.lua")       explicit variant of import (path
//                                     exactly relative to its folder, with cache)
//
// RULES:
//   - everything is keyed by player name (string). A player* is never
//     stored: it is looked up with getPlayerExact on each call. The handles of
//     server.getPlayer() follow the same rule: the userdata only carries
//     the name (same shape as the world handles).
//   - the scheduler runs on the main thread; Lua functions are
//     stored as refs in the registry of the plugin's state.
#include "plugin/backends/lua/LuaBindings.h"
#include "plugin/backends/lua/LuaPlugin.h"
#include "plugin/support/PathSafe.h"
#include "Server.h"
#include "Player.h"
#include "command/CommandMap.h"
#include "command/ConsoleCommandSender.h"
#include "plugin/PluginManager.h"
#include "inventory/PlayerInventory.h"
#include "item/ItemDurability.h"
#include "item/ItemNbt.h"
#include "network/protocol/MovePlayerPacket.h"
#include "network/protocol/SetEntityMotionPacket.h"
#include "utils/MainLogger.hpp"
#include "scheduler/ServerScheduler.h"
#include "scheduler/CallbackTask.h"
#include <filesystem>
#include <fstream>
#include <memory>

namespace cursestone::plugin {

// The name-keyed player handle metatable (server.getPlayer). Shared by
// the csbridge server_getplayer bridge and the manual handle assembly.
static constexpr const char* kPlayerMeta = "CS.Player";

// ---------- log ----------
// The log.* bridges live in the csbridge namespace below: the descriptor
// (XB rows) owns their registration; the bodies are unchanged.
namespace csbridge {

int logWith(lua_State* L, int level) {
    LuaPlugin* pl = LuaPlugin::from(L);
    // pluginLogText() prefixes "[Name] " once — a plugin message that already
    // carries its own tag is not double-tagged ("[Coords] [Coords] ...").
    std::string msg = pluginLogText(pl->name(), luaL_checkstring(L, 1));
    auto& lg = utils::MainLogger::get();
    if (level == 0)
        lg.info(msg);
    else if (level == 1)
        lg.warn(msg);
    else
        lg.error(msg);
    return 0;
}
int log_info(lua_State* L) {
    return logWith(L, 0);
}
int log_warn(lua_State* L) {
    return logWith(L, 1);
}
int log_error(lua_State* L) {
    return logWith(L, 2);
}

} // namespace csbridge

namespace {

// Helper to register a table of functions as global.
void setTable(lua_State* L, const char* name, const luaL_Reg* funcs) {
    lua_newtable(L);
    luaL_setfuncs(L, funcs, 0);
    lua_setglobal(L, name);
}

} // namespace

namespace csbridge {

// ---------- server ----------
int server_broadcast(lua_State* L) {
    Server::getInstance().broadcastMessage(luaL_checkstring(L, 1));
    return 0;
}
int server_players(lua_State* L) {
    auto list = Server::getInstance().playersSnapshot();
    lua_createtable(L, (int)list.size(), 0);
    int i = 1;
    for (auto& p : list) {
        lua_pushstring(L, p->getName().c_str());
        lua_rawseti(L, -2, i++);
    }
    return 1;
}


// server.getPlayer(name) -> handle | nil. nil when no online player
// matches (the lookup is the same case-insensitive one the name-based
// API uses).
int server_getplayer(lua_State* L) {
    const char* req = luaL_checkstring(L, 1);
    Player* p = Server::getInstance().getPlayerExact(req);
    if (!p) {
        lua_pushnil(L);
        return 1;
    }
    auto* stored = static_cast<std::string*>(lua_newuserdata(L, sizeof(std::string)));
    new (stored) std::string(p->getName());
    luaL_getmetatable(L, kPlayerMeta);
    lua_setmetatable(L, -2);
    return 1;
}

// Server identity and performance getters: they read the live
// singleton, so a config reload or a drifting tick cost shows up on the
// next call.
int server_ip(lua_State* L) {
    lua_pushstring(L, Server::getInstance().ip().c_str());
    return 1;
}
int server_port(lua_State* L) {
    lua_pushinteger(L, (lua_Integer)Server::getInstance().port());
    return 1;
}
int server_motd(lua_State* L) {
    lua_pushstring(L, Server::getInstance().getMotd().c_str());
    return 1;
}
int server_maxplayers(lua_State* L) {
    lua_pushinteger(L, (lua_Integer)Server::getInstance().maxPlayers());
    return 1;
}
int server_tps(lua_State* L) {
    lua_pushinteger(L, (lua_Integer)Server::getInstance().getTPS());
    return 1;
}
int server_mspt(lua_State* L) {
    lua_pushnumber(L, (lua_Number)Server::getInstance().getMSPT());
    return 1;
}
int server_currenttick(lua_State* L) {
    lua_pushinteger(L, (lua_Integer)Server::getInstance().getCurrentTick());
    return 1;
}
// dispatchCommand(line) -> bool. Runs "/line" as the console through
// the real command map; false on an empty line or a failed command.
int server_dispatch(lua_State* L) {
    const char* line = luaL_checkstring(L, 1);
    if (!line[0]) {
        lua_pushboolean(L, 0);
        return 1;
    }
    cursestone::ConsoleCommandSender sender;
    cursestone::CommandMap* map = Server::getInstance().getCommandMap();
    lua_pushboolean(L, map && map->dispatch(&sender, line) ? 1 : 0);
    return 1;
}
// broadcastTip / broadcastPopup: the per-player tip/popup pushed to
// every connected player through the thread-safe snapshot.
int server_broadcasttip(lua_State* L) {
    const char* msg = luaL_checkstring(L, 1);
    for (const auto& p : Server::getInstance().playersSnapshot())
        p->sendTip(msg);
    return 0;
}
int server_broadcastpopup(lua_State* L) {
    const char* msg = luaL_checkstring(L, 1);
    for (const auto& p : Server::getInstance().playersSnapshot())
        p->sendPopup(msg);
    return 0;
}

// Stops the server through the same path the /stop command uses: the
// tick loop finishes the current tick, players are disconnected and
// worlds are saved.
int server_shutdown(lua_State* L) {
    Server::getInstance().shutdown();
    return 0;
}
int server_getdifficulty(lua_State* L) {
    lua_pushinteger(L, (lua_Integer)Server::getInstance().difficulty());
    return 1;
}
// setDifficulty(diff): the value is clamped to 0..3 inside the server;
// every connected client receives a SetDifficultyPacket with the new
// value.
int server_setdifficulty(lua_State* L) {
    int diff = (int)luaL_checkinteger(L, 1);
    Server::getInstance().setDifficulty(diff);
    return 0;
}
int server_getdefaultgamemode(lua_State* L) {
    lua_pushinteger(L, (lua_Integer)Server::getInstance().gamemode());
    return 1;
}
// plugins() -> array of { name, author, version, kind, enabled } for
// every loaded plugin, Lua and native alike.
int server_plugins(lua_State* L) {
    auto list = PluginManager::get().list();
    lua_createtable(L, (int)list.size(), 0);
    int i = 1;
    for (const auto& info : list) {
        lua_createtable(L, 0, 5);
        lua_pushlstring(L, info.name.c_str(), info.name.size());
        lua_setfield(L, -2, "name");
        lua_pushlstring(L, info.author.c_str(), info.author.size());
        lua_setfield(L, -2, "author");
        lua_pushlstring(L, info.version.c_str(), info.version.size());
        lua_setfield(L, -2, "version");
        lua_pushlstring(L, info.kind.c_str(), info.kind.size());
        lua_setfield(L, -2, "kind");
        lua_pushboolean(L, info.enabled ? 1 : 0);
        lua_setfield(L, -2, "enabled");
        lua_rawseti(L, -2, i++);
    }
    return 1;
}

// ---------- player (pattern: look for by name in each call) ----------
Player* findPlayer(lua_State* L, int idx) {
    return Server::getInstance().getPlayerExact(luaL_checkstring(L, idx));
}
int player_message(lua_State* L) {
    Player* p = findPlayer(L, 1);
    const char* msg = luaL_checkstring(L, 2);
    if (!p) {
        lua_pushboolean(L, 0);
        return 1;
    }
    p->sendMessage(msg);
    lua_pushboolean(L, 1);
    return 1;
}
int player_tip(lua_State* L) {
    Player* p = findPlayer(L, 1);
    const char* msg = luaL_checkstring(L, 2);
    if (!p) {
        lua_pushboolean(L, 0);
        return 1;
    }
    p->sendTip(msg);
    lua_pushboolean(L, 1);
    return 1;
}
int player_popup(lua_State* L) {
    Player* p = findPlayer(L, 1);
    const char* msg = luaL_checkstring(L, 2);
    if (!p) {
        lua_pushboolean(L, 0);
        return 1;
    }
    p->sendPopup(msg);
    lua_pushboolean(L, 1);
    return 1;
}
int player_kick(lua_State* L) {
    Player* p = findPlayer(L, 1);
    const char* reason = luaL_optstring(L, 2, "Expulsado");
    if (!p) {
        lua_pushboolean(L, 0);
        return 1;
    }
    p->kick(reason);
    lua_pushboolean(L, 1);
    return 1;
}
int player_teleport(lua_State* L) {
    Player* p = findPlayer(L, 1);
    lua_Number x = luaL_checknumber(L, 2);
    lua_Number y = luaL_checknumber(L, 3);
    lua_Number z = luaL_checknumber(L, 4);
    if (!p) {
        lua_pushboolean(L, 0);
        return 1;
    }
    p->teleport((double)x, (double)y, (double)z);
    lua_pushboolean(L, 1);
    return 1;
}
// teleportWorld(name, world, x, and, z): just like teleport() but about
// other world; if the dimension changes the client receives
// ChangeDimensionPacket and the chunks of the target.
int player_teleportWorld(lua_State* L) {
    Player* p = findPlayer(L, 1);
    const char* worldName = luaL_checkstring(L, 2);
    lua_Number x = luaL_checknumber(L, 3);
    lua_Number y = luaL_checknumber(L, 4);
    lua_Number z = luaL_checknumber(L, 5);
    if (!p) {
        lua_pushboolean(L, 0);
        return 1;
    }
    World* target = Server::getInstance().getWorldByName(worldName);
    if (!target) {
        lua_pushboolean(L, 0);
        return 1;
    }
    lua_pushboolean(L, p->switchWorld(target, (double)x, (double)y, (double)z, false) ? 1 : 0);
    return 1;
}
// getWorld(name): handle `world` of the world in that which is the player.
int player_getWorld(lua_State* L) {
    Player* p = findPlayer(L, 1);
    if (!p) {
        lua_pushnil(L);
        return 1;
    }
    pushWorldHandle(L, p->getWorld());
    return 1;
}
int player_isOp(lua_State* L) {
    Player* p = findPlayer(L, 1);
    lua_pushboolean(L, p ? p->isOp() : 0);
    return 1;
}

// player.getHealth(name) -> hearts (0..20). Dead players report 0.
int player_getHealth(lua_State* L) {
    Player* p = findPlayer(L, 1);
    lua_pushnumber(L, p ? p->health() : 0);
    return 1;
}

// player.setHealth(name, hp): Player::setHealth semantics — clamped
// to [0, max], the hearts bar syncs to the client in the same tick and
// setHealth(0) kills through the regular damage pipeline (death screen,
// drops, PlayerDeathEvent) exactly like /kill. On a dead player it is a
// no-op (only respawn can bring someone back).
int player_setHealth(lua_State* L) {
    Player* p = findPlayer(L, 1);
    if (p) {
        lua_Number hp = luaL_checknumber(L, 2);
        p->setHealth((int)hp);
    }
    return 0;
}
int player_setPermission(lua_State* L) {
    Player* p = findPlayer(L, 1);
    const char* node = luaL_checkstring(L, 2);
    bool value = lua_toboolean(L, 3) != 0;
    if (!p) {
        lua_pushboolean(L, 0);
        return 1;
    }
    p->setPermission(node, value); // PermissibleBase (in memory)
    lua_pushboolean(L, 1);
    return 1;
}
int player_hasPermission(lua_State* L) {
    Player* p = findPlayer(L, 1);
    const char* node = luaL_checkstring(L, 2);
    lua_pushboolean(L, p ? p->hasPermission(node) : 0);
    return 1;
}

// ---------- items + names (API 1.0.2 — ranks / custom items) ----------
// giveItem(name, id, count, meta, customName): adds an item stack to the
// player's inventory. count defaults to 1, meta to 0. `customName` is the
// VISIBLE item name the 0.15.10 client renders (anvil-style); it rides
// as the {display:{Name}} NBT compound of the stack, so it survives
// inventory moves, dropping and picking back up. Returns false when the
// player does not exist or the stack did not fit.
int player_giveItem(lua_State* L) {
    Player* p = findPlayer(L, 1);
    lua_Integer id = luaL_checkinteger(L, 2);
    lua_Integer count = luaL_optinteger(L, 3, 1);
    lua_Integer meta = luaL_optinteger(L, 4, 0);
    const char* customName = luaL_optstring(L, 5, nullptr);
    if (!p || !p->getInventory()) {
        lua_pushboolean(L, 0);
        return 1;
    }
    if (id <= 0 || id > 65535 || count < 1) {
        lua_pushboolean(L, 0);
        return 1;
    }
    if (count > 2304)
        count = 2304; // 36 slots * 64 — keep it sane

    item::ItemStack st;
    st.id = (uint16_t)id;
    st.count = (int)count;
    st.meta = (uint16_t)(meta & 0x7FFF);
    if (customName && *customName)
        st.nbt = item::buildDisplayNbt(customName);

    auto leftovers = p->getInventory()->addItem({st});
    bool fit = leftovers.empty() || leftovers[0].isEmpty() || leftovers[0].count < count;
    p->sendInventory(); // full resync — the client renders the new stack
    lua_pushboolean(L, fit ? 1 : 0);
    return 1;
}
// getHeldItem(name): the stack in the held hotbar slot as
// id, meta, count, customName (nil when the item is unnamed, nil x4 when
// the player or their inventory is gone). The custom name comes back out
// of the stack's {display:{Name}} NBT — the same surface giveItem writes
// — so building tools can identify their own brush by name.
int player_gethelditem(lua_State* L) {
    Player* p = findPlayer(L, 1);
    if (!p || !p->getInventory()) {
        lua_pushnil(L);
        lua_pushnil(L);
        lua_pushnil(L);
        lua_pushnil(L);
        return 4;
    }
    item::ItemStack held = p->getInventory()->getHeldItem();
    lua_pushinteger(L, (lua_Integer)held.id);
    lua_pushinteger(L, (lua_Integer)held.meta);
    lua_pushinteger(L, (lua_Integer)held.count);
    std::string name = item::readDisplayName(held.nbt);
    if (name.empty())
        lua_pushnil(L);
    else
        lua_pushlstring(L, name.c_str(), name.size());
    return 4;
}
// getDurability(name): the held stack's remaining durability (max minus
// the accumulated wear), clamped at 0. -1 when the player is offline or
// holds nothing damageable.
int player_getdurability(lua_State* L) {
    Player* p = findPlayer(L, 1);
    lua_pushinteger(L, (lua_Integer)item::heldDurability(p));
    return 1;
}
// getMaxDurability(name): the held item family's durability limit (the
// registered item's maxDurability). 0 when the player is offline or the
// held item never wears, so callers can gate on it before setDurability.
int player_getmaxdurability(lua_State* L) {
    Player* p = findPlayer(L, 1);
    lua_pushinteger(L, (lua_Integer)item::heldMaxDurability(p));
    return 1;
}
// setDurability(name, durability): writes the held stack's remaining
// durability. Values clamp to [0, max]; 0 (or less) breaks the stack
// through the vanilla break path — empty slot plus break sound. false
// when the player is offline or holds nothing damageable.
int player_setdurability(lua_State* L) {
    Player* p = findPlayer(L, 1);
    lua_Integer durability = luaL_checkinteger(L, 2);
    if (!p) {
        lua_pushboolean(L, 0);
        return 1;
    }
    lua_pushboolean(L, item::setHeldDurability(p, (int)durability) ? 1 : 0);
    return 1;
}
// setNameTag(name, tag): the name ABOVE THE HEAD and in the server list
// tab ( Player::setNameTag). Accepts §-color codes — this is the
// rank-prefix surface. Re-broadcasts REMOVE+ADD PlayerListPacket to
// everyone. resetNameTag == setNameTag(name, playerName).
int player_setNameTag(lua_State* L) {
    Player* p = findPlayer(L, 1);
    const char* tag = luaL_checkstring(L, 2);
    if (!p) {
        lua_pushboolean(L, 0);
        return 1;
    }
    p->setNameTag(tag);
    lua_pushboolean(L, 1);
    return 1;
}
int player_getNameTag(lua_State* L) {
    Player* p = findPlayer(L, 1);
    if (!p) {
        lua_pushnil(L);
        return 1;
    }
    lua_pushstring(L, p->getNameTag().c_str());
    return 1;
}
// setDisplayName(name, dn): chat-only alias Player::setDisplayName);
// the chat line uses it, the tag above the head does not.
int player_setDisplayName(lua_State* L) {
    Player* p = findPlayer(L, 1);
    const char* dn = luaL_checkstring(L, 2);
    if (!p) {
        lua_pushboolean(L, 0);
        return 1;
    }
    p->setDisplayName(dn);
    lua_pushboolean(L, 1);
    return 1;
}
int player_getDisplayName(lua_State* L) {
    Player* p = findPlayer(L, 1);
    if (!p) {
        lua_pushnil(L);
        return 1;
    }
    lua_pushstring(L, p->getDisplayName().c_str());
    return 1;
}

// getSkin(name) -> { id, data } | nil. The player's own skin pair: id is
// the login SkinId string, data the raw RGBA blob (64x32x4 or 64x64x4)
// carried byte-exactly inside a Lua string, embedded 0x00 bytes included.
// nil when the player is not online.
int player_getSkin(lua_State* L) {
    Player* p = findPlayer(L, 1);
    if (!p) {
        lua_pushnil(L);
        return 1;
    }
    const auto skin = p->getPlayerSkin();
    lua_createtable(L, 0, 2);
    lua_pushlstring(L, skin.id.data(), skin.id.size());
    lua_setfield(L, -2, "id");
    lua_pushlstring(L, skin.data.data(), skin.data.size());
    lua_setfield(L, -2, "data");
    return 1;
}

// Identity getters: the values read straight off the
// live player's login data. nil when the name is not online.
int player_getaddress(lua_State* L) {
    Player* p = findPlayer(L, 1);
    if (!p) {
        lua_pushnil(L);
        return 1;
    }
    lua_pushstring(L, p->getAddress().c_str());
    return 1;
}
int player_getport(lua_State* L) {
    Player* p = findPlayer(L, 1);
    if (!p) {
        lua_pushnil(L);
        return 1;
    }
    lua_pushinteger(L, (lua_Integer)p->port());
    return 1;
}
// getPing(name) -> milliseconds since the session's last answered
// keepalive ping; 0 while the pong has not come back yet, nil when the
// name is not online.
int player_getping(lua_State* L) {
    Player* p = findPlayer(L, 1);
    if (!p) {
        lua_pushnil(L);
        return 1;
    }
    lua_pushinteger(L, (lua_Integer)p->getPing());
    return 1;
}
int player_getuniqueid(lua_State* L) {
    Player* p = findPlayer(L, 1);
    if (!p) {
        lua_pushnil(L);
        return 1;
    }
    lua_pushstring(L, p->getUniqueId().c_str());
    return 1;
}
int player_getgamemode(lua_State* L) {
    Player* p = findPlayer(L, 1);
    if (!p) {
        lua_pushnil(L);
        return 1;
    }
    lua_pushinteger(L, (lua_Integer)p->gamemode());
    return 1;
}
// setGamemode(name, gm): the value is clamped to the 0..3 wire range
// inside Player::setGamemode, which also fires the cancellable
// PlayerGamemodeChangeEvent and refreshes the client's creative catalog.
// false when the name is not online.
int player_setgamemode(lua_State* L) {
    Player* p = findPlayer(L, 1);
    int gm = (int)luaL_checkinteger(L, 2);
    if (!p) {
        lua_pushboolean(L, 0);
        return 1;
    }
    p->setGamemode(gm);
    lua_pushboolean(L, 1);
    return 1;
}

// player.kill(name) -> boolean. Kills through the regular damage
// pipeline (Player::setHealth(0) -> applyDamage -> onDeath: death screen
// for the client, drops, PlayerDeathEvent + the "<name> died" broadcast).
// false when the player is not online or is already dead (respawn is the
// only way back).
int player_kill(lua_State* L) {
    Player* p = findPlayer(L, 1);
    if (!p || p->isDead()) {
        lua_pushboolean(L, 0);
        return 1;
    }
    p->setHealth(0);
    lua_pushboolean(L, 1);
    return 1;
}

// playSound(name, sound, x, y, z, [pitch]) — plays one sound for the
// named player ONLY (a targeted LevelEventPacket, the reference
// Level::addSound with a one-player list). The sound resolves from the
// reference catalog by name ("random.click", ...) or decimal event id
// ("1051"); pitch packs on the wire as (int)(pitch*1000), 0 = the
// client default. true = resolved and sent, false = unknown player or
// sound name.
int player_playSound(lua_State* L) {
    Player* p = findPlayer(L, 1);
    const char* sound = luaL_checkstring(L, 2);
    lua_Number x = luaL_checknumber(L, 3);
    lua_Number y = luaL_checknumber(L, 4);
    lua_Number z = luaL_checknumber(L, 5);
    lua_Number pitch = luaL_optnumber(L, 6, 0);
    if (!p) {
        lua_pushboolean(L, 0);
        return 1;
    }
    lua_pushboolean(L, p->playSound(sound, x, y, z, (float)pitch) ? 1 : 0);
    return 1;
}

// getPosition(name) -> x, y, z (feet) | nil. Values are doubles so plugins
// get the exact server-side position, not a truncated copy.
int player_getPosition(lua_State* L) {
    Player* p = findPlayer(L, 1);
    if (!p) {
        lua_pushnil(L);
        return 1;
    }
    const math::Vector3& pos = p->getNextPosition();
    lua_pushnumber(L, (lua_Number)pos.x);
    lua_pushnumber(L, (lua_Number)pos.y);
    lua_pushnumber(L, (lua_Number)pos.z);
    return 3;
}
// getRotation(name) -> yaw, pitch | nil.
int player_getRotation(lua_State* L) {
    Player* p = findPlayer(L, 1);
    if (!p) {
        lua_pushnil(L);
        return 1;
    }
    lua_pushnumber(L, (lua_Number)p->yaw());
    lua_pushnumber(L, (lua_Number)p->pitch());
    return 2;
}
// setRotation(name, yaw, pitch) -> bool. Camera control: store the new
// angles server-side, then push a MODE_RESET MovePlayerPacket carrying the
// CURRENT position + the new yaw/pitch — the same packet shape the
// anti-cheat revert and teleport already use, so the 0.15.10 client turns
// the view without moving the player.
int player_setRotation(lua_State* L) {
    Player* p = findPlayer(L, 1);
    lua_Number yaw = luaL_checknumber(L, 2);
    lua_Number pitch = luaL_checknumber(L, 3);
    if (!p) {
        lua_pushboolean(L, 0);
        return 1;
    }
    p->setRotation((float)yaw, (float)pitch);
    const math::Vector3& pos = p->getNextPosition();
    p->sendPosition(pos.x, pos.y, pos.z, (double)yaw, (double)pitch,
                    network::protocol::MovePlayerPacket::MODE_RESET);
    lua_pushboolean(L, 1);
    return 1;
}
// setMotion(name, x, y, z) -> bool. Pushes the player. Server state first,
// then SetEntityMotionPacket with eid=0 addressed to the player itself —
// the protocol-84 self-motion form (eid 0 means "this client's player").
int player_setMotion(lua_State* L) {
    Player* p = findPlayer(L, 1);
    lua_Number mx = luaL_checknumber(L, 2);
    lua_Number my = luaL_checknumber(L, 3);
    lua_Number mz = luaL_checknumber(L, 4);
    if (!p) {
        lua_pushboolean(L, 0);
        return 1;
    }
    p->setMotion(math::Vector3{(double)mx, (double)my, (double)mz});
    auto pk = std::make_shared<network::protocol::SetEntityMotionPacket>();
    pk->entities.push_back({0, (float)mx, (float)my, (float)mz});
    p->sendPacket(pk);
    lua_pushboolean(L, 1);
    return 1;
}

} // namespace csbridge

namespace {

// ---------- player handle (server.getPlayer) ----------
// server.getPlayer(name) returns the OBJECT counterpart of the name-based
// player.* API: a handle whose userdata carries just the login NAME (same
// shape as the world handles — never a Player*). Every method call
// re-resolves the live player with getPlayerExact, so a handle of a
// player who leaves starts returning nil/false instead of dangling.
// The methods are the name-based functions themselves: the dispatcher
// swaps the handle for its name and jumps into the very same C function,
// so both surfaces can never drift apart.

// resolves the live Player* behind the handle at idx (nullptr when the
// value is not a handle or the player is gone).
Player* resolvePlayerHandle(lua_State* L, int idx) {
    auto* name = static_cast<std::string*>(luaL_testudata(L, idx, kPlayerMeta));
    if (!name)
        return nullptr;
    return Server::getInstance().getPlayerExact(*name);
}

int l_player_handle_gc(lua_State* L) {
    if (auto* name = static_cast<std::string*>(lua_touserdata(L, 1))) {
        name->~basic_string();
    }
    return 0;
}

int l_player_handle_tostring(lua_State* L) {
    auto* name = static_cast<std::string*>(lua_touserdata(L, 1));
    lua_pushfstring(L, "player(%s)", name ? name->c_str() : "?");
    return 1;
}


// generic method dispatch: (self, ...) -> impl(name, ...). Upvalue 1 is
// the C function of the name-based API; the handle becomes its first
// string argument and the rest of the stack stays untouched.
int l_player_method(lua_State* L) {
    auto* name = static_cast<std::string*>(luaL_checkudata(L, 1, kPlayerMeta));
    std::string held = *name; // copy: the stack mutates
    lua_pop(L, 1);            // drop the handle
    lua_pushstring(L, held.c_str());
    lua_insert(L, 1); // name first, args follow
    auto impl = (lua_CFunction)lua_tocfunction(L, lua_upvalueindex(1));
    return impl(L);
}

// p:getName() — the login name the handle carries; works even after the
// player left (pair it with isOnline()).
int l_player_handle_getname(lua_State* L) {
    auto* name = static_cast<std::string*>(luaL_checkudata(L, 1, kPlayerMeta));
    lua_pushlstring(L, name->data(), name->size());
    return 1;
}

// p:isOnline() — true while the player is still connected.
int l_player_handle_isonline(lua_State* L) {
    lua_pushboolean(L, resolvePlayerHandle(L, 1) != nullptr);
    return 1;
}

// metatable CS.Player: mirrored methods (dispatchers around the
// name-based functions) + getName/isOnline + __gc/__tostring.
void bindPlayerHandle(lua_State* L) {
    luaL_newmetatable(L, kPlayerMeta);
    lua_newtable(L); // __index
    static const struct {
        const char* name;
        lua_CFunction impl;
    } mirror[] = {
        {"message", csbridge::player_message},
        {"tip", csbridge::player_tip},
        {"popup", csbridge::player_popup},
        {"kick", csbridge::player_kick},
        {"teleport", csbridge::player_teleport},
        {"teleportWorld", csbridge::player_teleportWorld},
        {"getWorld", csbridge::player_getWorld},
        {"isOp", csbridge::player_isOp},
        {"getHealth", csbridge::player_getHealth},
        {"setHealth", csbridge::player_setHealth},
        {"setPermission", csbridge::player_setPermission},
        {"hasPermission", csbridge::player_hasPermission},
        {"giveItem", csbridge::player_giveItem},
        {"getHeldItem", csbridge::player_gethelditem},
        {"getDurability", csbridge::player_getdurability},
        {"getMaxDurability", csbridge::player_getmaxdurability},
        {"setDurability", csbridge::player_setdurability},
        {"setNameTag", csbridge::player_setNameTag},
        {"getNameTag", csbridge::player_getNameTag},
        {"setDisplayName", csbridge::player_setDisplayName},
        {"getDisplayName", csbridge::player_getDisplayName},
        {"getPosition", csbridge::player_getPosition},
        {"getRotation", csbridge::player_getRotation},
        {"setRotation", csbridge::player_setRotation},
        {"setMotion", csbridge::player_setMotion},
        {"kill", csbridge::player_kill},
    };
    for (const auto& m : mirror) {
        lua_pushcfunction(L, m.impl); // upvalue: the name-based impl
        lua_pushcclosure(L, l_player_method, 1);
        lua_setfield(L, -2, m.name);
    }
    static const luaL_Reg special[] = {{"getName", l_player_handle_getname},
                                       {"isOnline", l_player_handle_isonline},
                                       {nullptr, nullptr}};
    luaL_setfuncs(L, special, 0);
    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, l_player_handle_gc);
    lua_setfield(L, -2, "__gc");
    lua_pushcfunction(L, l_player_handle_tostring);
    lua_setfield(L, -2, "__tostring");
    lua_pop(L, 1);
}

} // namespace

namespace csbridge {

int plugin_getResource(lua_State* L) {
    LuaPlugin* pl = LuaPlugin::from(L);
    const char* req = luaL_checkstring(L, 1);
    std::string rel;
    if (!sanitizeRelPath(req, rel)) {
        return luaL_error(L,
                          "plugin.getResource: invalid path '%s' (only relative paths "
                          "inside resources/, no '..')",
                          req);
    }
    std::string path = pl->resourcesDir() + "/" + rel;
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) {
        lua_pushnil(L);
        lua_pushfstring(L, "resource '%s' does not exist", rel.c_str());
        return 2;
    }
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        lua_pushnil(L);
        lua_pushfstring(L, "could not open resource '%s'", rel.c_str());
        return 2;
    }
    std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    lua_pushlstring(L, content.data(), content.size());
    return 1;
}
// saveResource(name, replace) -> true | false, reason. Installs a bundled
// resource into the plugin's data folder (the default-config flow: ship
// resources/config.yml, call saveResource("config.yml") in onEnable, then
// data.loadYml("config.yml")). Parent folders are created; an existing
// file is only overwritten when replace is truthy.
int plugin_saveResource(lua_State* L) {
    namespace fs = std::filesystem;
    LuaPlugin* pl = LuaPlugin::from(L);
    const char* req = luaL_checkstring(L, 1);
    bool replace = lua_toboolean(L, 2) != 0;
    std::string rel;
    if (!sanitizeRelPath(req, rel)) {
        lua_pushboolean(L, 0);
        lua_pushfstring(L, "invalid path '%s' (only relative paths inside resources/)", req);
        return 2;
    }
    std::string src = pl->resourcesDir() + "/" + rel;
    std::string dst = pl->dataDir() + "/" + rel;
    std::error_code ec;
    if (!fs::exists(src, ec)) {
        lua_pushboolean(L, 0);
        lua_pushfstring(L, "resource '%s' does not exist", rel.c_str());
        return 2;
    }
    if (fs::exists(dst, ec) && !replace) {
        lua_pushboolean(L, 0);
        lua_pushfstring(L, "'%s' already exists in the data folder (pass true to overwrite)",
                        rel.c_str());
        return 2;
    }
    fs::create_directories(fs::path(dst).parent_path(), ec);
    if (ec) {
        lua_pushboolean(L, 0);
        lua_pushstring(L, ec.message().c_str());
        return 2;
    }
    fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec);
    if (ec) {
        lua_pushboolean(L, 0);
        lua_pushstring(L, ec.message().c_str());
        return 2;
    }
    lua_pushboolean(L, 1);
    return 1;
}
// listResources() -> { "config.yml", "layouts/hud.txt", ... } — relative
// paths, recursive, ready to feed back into getResource()/saveResource().
int plugin_listResources(lua_State* L) {
    namespace fs = std::filesystem;
    std::string root = LuaPlugin::from(L)->resourcesDir();
    lua_createtable(L, 0, 0);
    int i = 1;
    std::error_code ec;
    if (fs::exists(root, ec)) {
        for (auto& entry : fs::recursive_directory_iterator(root, ec)) {
            std::error_code e2;
            if (!entry.is_regular_file(e2))
                continue;
            std::string rel = fs::relative(entry.path(), root, e2).string();
            if (e2 || rel.empty())
                continue;
            lua_pushstring(L, rel.c_str());
            lua_rawseti(L, -2, i++);
        }
    }
    return 1;
}

// ---------- scheduler ----------
// common to later() and every(): save the function as ref, schedule a
// CallbackTask in the ServerScheduler and return the task id to Lua.
int scheduleImpl(lua_State* L, bool repeat) {
    LuaPlugin* pl = LuaPlugin::from(L);
    int ticks = (int)luaL_checkinteger(L, 1);
    if (ticks < 1)
        ticks = 1;
    luaL_checktype(L, 2, LUA_TFUNCTION);

    lua_pushvalue(L, 2);
    int ref = luaL_ref(L, LUA_REGISTRYINDEX);      // save the function
    auto idHolder = std::make_shared<uint64_t>(0); // the id is only known after scheduling

    auto task = std::make_shared<scheduler::CallbackTask>([pl, ref, repeat, idHolder]() {
        if (!pl->isEnabled())
            return; // plugin already disabled
        lua_rawgeti(pl->L(), LUA_REGISTRYINDEX, ref);
        pl->pcall(0, 0);
        if (!repeat)
            pl->releaseTask(*idHolder); // one-shot: release the ref
    });

    uint64_t id = scheduler::ServerScheduler::get().scheduleSync(task, ticks, repeat ? ticks : 0);
    *idHolder = id;
    pl->addTask(id, ref);
    lua_pushinteger(L, (lua_Integer)id);
    return 1;
}
int scheduler_later(lua_State* L) {
    return scheduleImpl(L, false);
}
int scheduler_every(lua_State* L) {
    return scheduleImpl(L, true);
}
int scheduler_cancel(lua_State* L) {
    LuaPlugin::from(L)->cancelTask((uint64_t)luaL_checkinteger(L, 1));
    return 0;
}

// ---------- plugin (metadata + plugin file loading) ----------
// plugin.include(path) -> delegates to LuaPlugin::include (path-safety
// validation relative to the plugin's folder + require-style cache).
int plugin_include(lua_State* L) {
    return LuaPlugin::from(L)->include(L);
}
// import(path) -> delegates to LuaPlugin::import (looks in src/, extension
// optional, same cache). Registered as the `import` global function.
int plugin_import(lua_State* L) {
    return LuaPlugin::from(L)->import(L);
}

} // namespace csbridge

namespace {

} // namespace

void bindCore(lua_State* L) {
    // G3: the `server` global is descriptor-created too (all nine rows
    // through the generated binder). What stays here is the special
    // ergonomics only: the self-healing name-keyed player handle and
    // the bare `import` global function.
    bindPlayerHandle(L); // metatable CS.Player for server.getPlayer

    lua_pushcfunction(L, csbridge::plugin_import);
    lua_setglobal(L, "import");
}

// The `plugin` global table itself is descriptor-created (PluginApi
// methods). These four fields are per-plugin STATE, not methods — they
// are stamped after bindGenerated created the table.
void bindPluginFields(lua_State* L) {
    LuaPlugin* pl = LuaPlugin::from(L);
    lua_getglobal(L, "plugin");
    if (!lua_istable(L, -1))
        return; // descriptor did not run: nothing to decorate
    lua_pushstring(L, CURSESTONE_API); // plugin.api
    lua_setfield(L, -2, "api");
    lua_pushstring(L, pl->name().c_str()); // plugin.name
    lua_setfield(L, -2, "name");
    lua_pushstring(L, pl->author().c_str()); // plugin.author
    lua_setfield(L, -2, "author");
    lua_pushstring(L, pl->version().c_str()); // plugin.version
    lua_setfield(L, -2, "version");
    lua_pop(L, 1);
}

} // namespace cursestone::plugin
