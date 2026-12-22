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
//     values they return (main thread only).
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
int server_ip(lua_State* L);
int server_port(lua_State* L);
int server_motd(lua_State* L);
int server_maxplayers(lua_State* L);
int server_tps(lua_State* L);
int server_mspt(lua_State* L);
int server_currenttick(lua_State* L);
int server_dispatch(lua_State* L);
int server_broadcasttip(lua_State* L);
int server_broadcastpopup(lua_State* L);
int server_shutdown(lua_State* L);
int server_getdifficulty(lua_State* L);
int server_setdifficulty(lua_State* L);
int server_getdefaultgamemode(lua_State* L);
int server_plugins(lua_State* L);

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
int player_getdurability(lua_State* L);
int player_getmaxdurability(lua_State* L);
int player_setdurability(lua_State* L);
int player_setNameTag(lua_State* L);
int player_getNameTag(lua_State* L);
int player_setDisplayName(lua_State* L);
int player_getDisplayName(lua_State* L);
int player_getPosition(lua_State* L);
int player_getRotation(lua_State* L);
int player_setRotation(lua_State* L);
int player_setMotion(lua_State* L);
int player_playSound(lua_State* L);
int player_kill(lua_State* L);
int player_getSkin(lua_State* L);
int player_getaddress(lua_State* L);
int player_getport(lua_State* L);
int player_getping(lua_State* L);
int player_getuniqueid(lua_State* L);
int player_getgamemode(lua_State* L);
int player_setgamemode(lua_State* L);
int player_addEffect(lua_State* L);
int player_removeEffect(lua_State* L);
int player_hasEffect(lua_State* L);
int player_getEffect(lua_State* L);
int player_getEffects(lua_State* L);
int player_clearEffects(lua_State* L);

// ---- DataApi (global `data`) -------------------------------------------
int data_read(lua_State* L);
int data_write(lua_State* L);
int data_exists(lua_State* L);
int data_delete(lua_State* L);
int data_list(lua_State* L);
int data_loadYml(lua_State* L);
int data_saveYml(lua_State* L);
int data_loadJson(lua_State* L);
int data_saveJson(lua_State* L);

// ---- CommandsApi (global `commands`) -----------------------------------
int commands_register(lua_State* L);
int commands_register_alias(lua_State* L);
int commands_unregister_alias(lua_State* L);
int commands_reply(lua_State* L);

// ---- RegistriesApi (global `registries`) -------------------------------
int register_entity(lua_State* L);
int register_item(lua_State* L);
int register_effect(lua_State* L);
int enable_packet_hooks(lua_State* L);

// ---- EventsApi (global `events`) ---------------------------------------
int events_on(lua_State* L);
int events_fire(lua_State* L);

// ---- World (handle class; self at index 1, both handle kinds) ----------
int world_name(lua_State* L);
int world_seed(lua_State* L);
int world_dimension(lua_State* L);
int world_generator(lua_State* L);
int world_isdefault(lua_State* L);
int world_gettime(lua_State* L);
int world_settime(lua_State* L);
int world_getblock(lua_State* L);
int world_getblockmeta(lua_State* L);
int world_setblock(lua_State* L);
int world_fill(lua_State* L);
int world_setblocks(lua_State* L);
int world_getblocks(lua_State* L);
int world_getspawn(lua_State* L);
int world_setspawn(lua_State* L);
int world_getplayers(lua_State* L);
int world_playercount(lua_State* L);
int world_ischunkloaded(lua_State* L);
int world_chunkcount(lua_State* L);
int world_save(lua_State* L);
int world_spawnparticle(lua_State* L);
int world_spawnblockparticles(lua_State* L);
int world_splashparticles(lua_State* L);
int world_playsound(lua_State* L);
int world_levelevent(lua_State* L);
int sounds_list(lua_State* L);
int world_spawnfloatingtext(lua_State* L);
int world_movefloatingtext(lua_State* L);
int world_setfloatingtext(lua_State* L);
int world_setfloatingtexttitle(lua_State* L);
int world_setfloatingtextbody(lua_State* L);
int world_setfloatingtextvisible(lua_State* L);
int world_setfloatingtextfollow(lua_State* L);
int world_setfloatingtextfollowplayer(lua_State* L);
int world_setfloatingtextviewers(lua_State* L);
int world_getfloatingtexts(lua_State* L);
int world_removefloatingtext(lua_State* L);
int world_setentitynametag(lua_State* L);
int world_getentitynametag(lua_State* L);
int world_getentityskin(lua_State* L);
int world_setentityskin(lua_State* L);
int world_lookat(lua_State* L);
int world_setentitynoai(lua_State* L);
int world_getentitynoai(lua_State* L);
int world_spawnentityto(lua_State* L);
int world_despawnentityfrom(lua_State* L);
int world_afterticks(lua_State* L);
int world_spawnentity(lua_State* L);
int world_moveentity(lua_State* L);
int world_removeentity(lua_State* L);
int world_getentity(lua_State* L);
int world_getentities(lua_State* L);
int world_entitytypes(lua_State* L);
int world_unload(lua_State* L);
int world_getentityhealth(lua_State* L);
int world_getentitymaxhealth(lua_State* L);
int world_setentityhealth(lua_State* L);
int world_setentitymaxhealth(lua_State* L);
int world_damageentity(lua_State* L);
int world_createexplosion(lua_State* L);
int world_spawnprimedtnt(lua_State* L);
int world_addentityeffect(lua_State* L);
int world_removeentityeffect(lua_State* L);
int world_hasentityeffect(lua_State* L);
int world_getentityeffect(lua_State* L);
int world_getentityeffects(lua_State* L);
int world_clearentityeffects(lua_State* L);

// ---- Server world rows (global `server`) -------------------------------
int server_worlds(lua_State* L);
int server_getworld(lua_State* L);
int server_defaultworld(lua_State* L);
int server_loadworld(lua_State* L);
int server_unloadworld(lua_State* L);
int server_isworldloaded(lua_State* L);

// ---- EffectsApi (global `effects`) -------------------------------------
int effects_list(lua_State* L);
int effects_get(lua_State* L);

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
