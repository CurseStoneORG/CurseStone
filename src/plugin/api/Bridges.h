// SPDX-License-Identifier: LGPL-3.0-or-later
// Bridges — the committed lua_CFunctions the descriptor's XB rows
// reference (F13). Every bridge here is registered by the GENERATED
// tables (the generator owns registration, capability gating, the
// parity surface, the LuaLS stub and the API docs); the hand-written
// part is only the body, and only where the behavior is more than one
// member call: multi-returns, table builders, packet pushes, per-plugin
// context, callbacks.
//
// Conventions every bridge follows:
//   - The self argument sits at stack index 1 (a handle for handle
//     classes; absent for singleton/global classes, which pull their
//     context with LuaPlugin::from(L)).
//   - Legacy name-keyed handles keep their historic semantics (a stale
//     world answers nil/false, never an error); generated handles keep
//     the generation contract (stale = clean error).
//   - Hot paths do no string lookups and no allocations beyond the Lua
//     values they return (docs/THREADING.md: main thread only).
#pragma once
#include <lua.hpp>

namespace cursestone::plugin {
namespace csbridge {

// ---- Log (global `log`) ------------------------------------------------
int log_info(lua_State* L);
int log_warn(lua_State* L);
int log_error(lua_State* L);

// ---- Server (global `server`) ------------------------------------------
int server_broadcast(lua_State* L);
int server_players(lua_State* L);
int server_getplayer(lua_State* L);

// ---- PlayerApi (global `player`, name-keyed) ---------------------------
int player_message(lua_State* L);
int player_tip(lua_State* L);
int player_popup(lua_State* L);
int player_kick(lua_State* L);
int player_teleport(lua_State* L);
int player_teleportWorld(lua_State* L);
int player_getWorld(lua_State* L);
int player_isOp(lua_State* L);
int player_getHealth(lua_State* L);
int player_setHealth(lua_State* L);
int player_setPermission(lua_State* L);
int player_hasPermission(lua_State* L);
int player_giveItem(lua_State* L);
int player_gethelditem(lua_State* L);
int player_setNameTag(lua_State* L);
int player_getNameTag(lua_State* L);
int player_setDisplayName(lua_State* L);
int player_getDisplayName(lua_State* L);
int player_getPosition(lua_State* L);
int player_getRotation(lua_State* L);
int player_setRotation(lua_State* L);
int player_setMotion(lua_State* L);
int player_kill(lua_State* L);

// ---- Scheduler (global `scheduler`) ------------------------------------
int scheduler_later(lua_State* L);
int scheduler_every(lua_State* L);
int scheduler_cancel(lua_State* L);

// ---- PluginApi (global `plugin`) ---------------------------------------
int plugin_include(lua_State* L);
int plugin_getResource(lua_State* L);
int plugin_saveResource(lua_State* L);
int plugin_listResources(lua_State* L);
int plugin_import(lua_State* L); // registered manually (bare global fn)

} // namespace csbridge
} // namespace cursestone::plugin
