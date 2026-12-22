// SPDX-License-Identifier: LGPL-3.0-or-later
// ApiDescriptor — the SINGLE export surface both the C++ SDK and Lua
// read (F11/F13). Every entry is one X-macro line; the build-time
// generator (Python stdlib only, cmake/gen_lua_bindings.py) turns the
// sections into the Lua trampolines / bridge tables, the LuaLS stubs
// and the API docs — all into the build directory, nothing generated
// is committed.
//
// Class properties (one line per class, before its method block):
//   CS_DESC_GLOBAL(Name, "globalTable")
//       The class is a SINGLETON table registered as a Lua global
//       (e.g. log/server/scheduler). Its "methods" take the plugin
//       context as their implicit self — no userdata handle. Global
//       rows still carry a capability (Sandbox/Trusted).
//   CS_DESC_ALIAS(Name, "LegacyMeta")
//       HANDLE class: after the generated table is built, the legacy
//       manual metatable LegacyMeta gets its __index CHAINED to the
//       generated __index (manual entries win, generated fills the
//       rest) — old name-keyed handles keep every descriptor method.
//
// Method rows:
//   X(Class, "luaName", capability, return type, (parameter list with
//      names), C++ member)
//       Fully generated trampoline: typed conversions through the
//       TypeTraits vocabulary, calls `self->member(...)` directly, so
//       a member that disappears breaks the BUILD (SDK parity at
//       compile time) and the runtime parity test walks the same list
//       against the Lua tables.
//   XB(Class, "luaName", capability, BridgeFn)
//       Bridge row: the committed lua_CFunction BridgeFn (declared in
//       plugin/api/Bridges.h, defined once next to the surface it
//       serves) is referenced DIRECTLY in the generated tables. Used
//       where the behavior is more than a member call (multi-returns,
//       table builders, packet pushes, per-plugin context). The
//       generator still owns registration, capability gating, parity,
//       stubs and docs for the row.
//   CSX_HIDE(Class, "name")
//       Documents a deliberately hidden member: the parity test
//       asserts it does NOT appear in Lua.
//
// This header is DATA: it is only ever parsed by the generator and
// expanded by it; nothing else includes it.
#pragma once

// ---- Log (G1: the bridge + global proof row) ----
CS_DESC_GLOBAL(Log, "log")
#define CS_DESC_LOG(X, XB)                                                                    \
    XB(Log, "info",  Sandbox, log_info)                                                       \
    XB(Log, "warn",  Sandbox, log_warn)                                                       \
    XB(Log, "error", Sandbox, log_error)

// ---- Server (global `server`; G3 extends it with the world rows) ----
CS_DESC_GLOBAL(Server, "server")
#define CS_DESC_SERVER(X, XB)                                                                 \
    XB(Server, "broadcast",     Trusted, server_broadcast)                                    \
    XB(Server, "players",       Sandbox, server_players)                                      \
    XB(Server, "getPlayer",     Sandbox, server_getplayer)                                    \
    XB(Server, "worlds",        Sandbox, server_worlds)                                       \
    XB(Server, "getWorld",      Sandbox, server_getworld)                                     \
    XB(Server, "defaultWorld",  Sandbox, server_defaultworld)                                \
    XB(Server, "loadWorld",     Sandbox, server_loadworld)                                   \
    XB(Server, "unloadWorld",   Sandbox, server_unloadworld)                                  \
    XB(Server, "isWorldLoaded", Sandbox, server_isworldloaded)                               \
    XB(Server, "ip",            Sandbox, server_ip)                                          \
    XB(Server, "port",          Sandbox, server_port)                                        \
    XB(Server, "motd",          Sandbox, server_motd)                                        \
    XB(Server, "maxPlayers",    Sandbox, server_maxplayers)                                  \
    XB(Server, "tps",           Sandbox, server_tps)                                         \
    XB(Server, "mspt",          Sandbox, server_mspt)                                        \
    XB(Server, "currentTick",   Sandbox, server_currenttick)                                 \
    XB(Server, "dispatchCommand", Trusted, server_dispatch)                                  \
    XB(Server, "broadcastTip",  Trusted, server_broadcasttip)                                \
    XB(Server, "broadcastPopup", Trusted, server_broadcastpopup)                              \
    XB(Server, "shutdown",          Trusted, server_shutdown)                                \
    XB(Server, "getDifficulty",     Sandbox, server_getdifficulty)                           \
    XB(Server, "setDifficulty",     Trusted, server_setdifficulty)                           \
    XB(Server, "getDefaultGamemode", Sandbox, server_getdefaultgamemode)                     \
    XB(Server, "plugins",           Sandbox, server_plugins)

// ---- PlayerApi (global `player` — the NAME-KEYED surface; every call
// resolves the live player from the string argument, so a stale name
// answers false/nil instead of ever holding a pointer) ----
CS_DESC_GLOBAL(PlayerApi, "player")
#define CS_DESC_PLAYER_API(X, XB)                                                             \
    XB(PlayerApi, "message",        Sandbox, player_message)                                 \
    XB(PlayerApi, "tip",            Sandbox, player_tip)                                     \
    XB(PlayerApi, "popup",          Sandbox, player_popup)                                   \
    XB(PlayerApi, "kick",           Trusted, player_kick)                                    \
    XB(PlayerApi, "teleport",       Trusted, player_teleport)                                \
    XB(PlayerApi, "teleportWorld",  Sandbox, player_teleportWorld)                            \
    XB(PlayerApi, "getWorld",       Sandbox, player_getWorld)                                \
    XB(PlayerApi, "isOp",           Sandbox, player_isOp)                                    \
    XB(PlayerApi, "getHealth",      Sandbox, player_getHealth)                               \
    XB(PlayerApi, "setHealth",      Trusted, player_setHealth)                               \
    XB(PlayerApi, "setPermission",  Trusted, player_setPermission)                           \
    XB(PlayerApi, "hasPermission",  Sandbox, player_hasPermission)                           \
    XB(PlayerApi, "giveItem",       Trusted, player_giveItem)                                \
    XB(PlayerApi, "getHeldItem",    Sandbox, player_gethelditem)                             \
    XB(PlayerApi, "getDurability",    Sandbox, player_getdurability)                         \
    XB(PlayerApi, "getMaxDurability", Sandbox, player_getmaxdurability)                       \
    XB(PlayerApi, "setDurability",    Trusted, player_setdurability)                         \
    XB(PlayerApi, "setNameTag",     Trusted, player_setNameTag)                              \
    XB(PlayerApi, "getNameTag",     Sandbox, player_getNameTag)                              \
    XB(PlayerApi, "setDisplayName", Trusted, player_setDisplayName)                           \
    XB(PlayerApi, "getDisplayName", Sandbox, player_getDisplayName)                           \
    XB(PlayerApi, "getPosition",    Sandbox, player_getPosition)                              \
    XB(PlayerApi, "getRotation",    Sandbox, player_getRotation)                              \
    XB(PlayerApi, "setRotation",    Trusted, player_setRotation)                              \
    XB(PlayerApi, "setMotion",      Trusted, player_setMotion)                               \
    XB(PlayerApi, "playSound",      Sandbox, player_playSound)                                \
    XB(PlayerApi, "kill",           Trusted, player_kill)                                     \
    XB(PlayerApi, "getSkin",        Sandbox, player_getSkin)                                  \
    XB(PlayerApi, "getAddress",     Trusted, player_getaddress)                               \
    XB(PlayerApi, "getPort",        Trusted, player_getport)                                  \
    XB(PlayerApi, "getPing",        Trusted, player_getping)                                  \
    XB(PlayerApi, "getUniqueId",    Trusted, player_getuniqueid)                              \
    XB(PlayerApi, "getGamemode",    Sandbox, player_getgamemode)                              \
    XB(PlayerApi, "setGamemode",    Trusted, player_setgamemode)                              \
    XB(PlayerApi, "addEffect",      Trusted, player_addEffect)                                \
    XB(PlayerApi, "removeEffect",   Trusted, player_removeEffect)                             \
    XB(PlayerApi, "hasEffect",      Sandbox, player_hasEffect)                                \
    XB(PlayerApi, "getEffect",      Sandbox, player_getEffect)                                \
    XB(PlayerApi, "getEffects",     Sandbox, player_getEffects)                               \
    XB(PlayerApi, "clearEffects",   Trusted, player_clearEffects)

// ---- Scheduler (global `scheduler`) ----
CS_DESC_GLOBAL(Scheduler, "scheduler")
#define CS_DESC_SCHEDULER(X, XB)                                                              \
    XB(Scheduler, "later",  Sandbox, scheduler_later)                                         \
    XB(Scheduler, "every",  Sandbox, scheduler_every)                                         \
    XB(Scheduler, "cancel", Sandbox, scheduler_cancel)

// ---- PluginApi (global `plugin` — the metadata FIELDS stay manual:
// they are per-plugin state stamped after the table is created) ----
CS_DESC_GLOBAL(PluginApi, "plugin")
#define CS_DESC_PLUGIN_API(X, XB)                                                             \
    XB(PluginApi, "include",       Sandbox, plugin_include)                                   \
    XB(PluginApi, "getResource",   Sandbox, plugin_getResource)                               \
    XB(PluginApi, "saveResource",  Sandbox, plugin_saveResource)                              \
    XB(PluginApi, "listResources", Sandbox, plugin_listResources)

// ---- DataApi (global `data`; per-plugin data folder, sanitized) ----
CS_DESC_GLOBAL(DataApi, "data")
#define CS_DESC_DATA_API(X, XB)                                                               \
    XB(DataApi, "read",     Sandbox, data_read)                                               \
    XB(DataApi, "write",    Sandbox, data_write)                                              \
    XB(DataApi, "exists",   Sandbox, data_exists)                                             \
    XB(DataApi, "delete",   Sandbox, data_delete)                                             \
    XB(DataApi, "list",     Sandbox, data_list)                                               \
    XB(DataApi, "loadYml",  Sandbox, data_loadYml)                                            \
    XB(DataApi, "saveYml",  Sandbox, data_saveYml)                                            \
    XB(DataApi, "loadJson", Sandbox, data_loadJson)                                           \
    XB(DataApi, "saveJson", Sandbox, data_saveJson)

// ---- CommandsApi (global `commands`) ----
CS_DESC_GLOBAL(CommandsApi, "commands")
#define CS_DESC_COMMANDS_API(X, XB)                                                           \
    XB(CommandsApi, "register",         Sandbox, commands_register)                           \
    XB(CommandsApi, "registerAlias",    Sandbox, commands_register_alias)                     \
    XB(CommandsApi, "unregisterAlias",  Sandbox, commands_unregister_alias)                   \
    XB(CommandsApi, "reply",            Sandbox, commands_reply)

// ---- RegistriesApi (global `registries` — shared extension registries;
// Trusted: these mutate server-wide build surfaces) ----
CS_DESC_GLOBAL(RegistriesApi, "registries")
#define CS_DESC_REGISTRIES_API(X, XB)                                                         \
    XB(RegistriesApi, "registerEntity",   Trusted, register_entity)                           \
    XB(RegistriesApi, "registerItem",     Trusted, register_item)                             \
    XB(RegistriesApi, "registerEffect",   Trusted, register_effect)                           \
    XB(RegistriesApi, "enablePacketHooks", Trusted, enable_packet_hooks)

// ---- EventsApi (global `events`; the string->typed-event dispatch is
// ONE dynamic bridge — a row per event would change the call shape).
// events.CAUSE stays hand-stamped (constants, not callables). ----
CS_DESC_GLOBAL(EventsApi, "events")
#define CS_DESC_EVENTS_API(X, XB)                                                             \
    XB(EventsApi, "on",   Sandbox, events_on)                                                 \
    XB(EventsApi, "fire", Sandbox, events_fire)

// ---- SoundApi (global `sounds` — the playable-sound catalog over the
// reference LevelEventPacket EVENT_SOUND_* ids; names come from the
// 0.15.10 client strings where they exist, aliases otherwise) ----
CS_DESC_GLOBAL(SoundApi, "sounds")
#define CS_DESC_SOUND_API(X, XB)                                                              \
    XB(SoundApi, "list", Sandbox, sounds_list)

// ---- EffectsApi (global `effects` — the effect catalog over cs::effects:
// vanilla ids plus every effect a plugin registered) ----
CS_DESC_GLOBAL(EffectsApi, "effects")
#define CS_DESC_EFFECTS_API(X, XB)                                                            \
    XB(EffectsApi, "list", Sandbox, effects_list)                                             \
    XB(EffectsApi, "get",  Sandbox, effects_get)

// ---- World (48 XB bridges = the exact manual bodies; blockId and
// entityObject stay generated X rows: generated-only conveniences) ----
CS_DESC_ALIAS(World, "CS.World")
#define CS_DESC_WORLD(X, XB)                                                                  \
    XB(World, "name",            Sandbox, world_name)                                         \
    XB(World, "seed",            Sandbox, world_seed)                                         \
    XB(World, "dimension",       Sandbox, world_dimension)                                    \
    XB(World, "generator",       Sandbox, world_generator)                                    \
    XB(World, "isDefault",       Sandbox, world_isdefault)                                    \
    XB(World, "getTime",         Sandbox, world_gettime)                                      \
    XB(World, "setTime",         Sandbox, world_settime)                                      \
    XB(World, "getBlock",        Sandbox, world_getblock)                                     \
    XB(World, "getBlockMeta",    Sandbox, world_getblockmeta)                                 \
    XB(World, "setBlock",        Sandbox, world_setblock)                                     \
    XB(World, "fill",            Trusted, world_fill)                                         \
    XB(World, "setBlocks",       Trusted, world_setblocks)                                    \
    XB(World, "getBlocks",       Sandbox, world_getblocks)                                    \
    XB(World, "getSpawn",        Sandbox, world_getspawn)                                     \
    XB(World, "setSpawn",        Trusted, world_setspawn)                                     \
    XB(World, "getPlayers",      Sandbox, world_getplayers)                                   \
    XB(World, "playerCount",     Sandbox, world_playercount)                                  \
    XB(World, "isChunkLoaded",   Sandbox, world_ischunkloaded)                                \
    XB(World, "chunkCount",      Sandbox, world_chunkcount)                                   \
    XB(World, "save",            Sandbox, world_save)                                         \
    XB(World, "spawnParticle",   Sandbox, world_spawnparticle)                                \
    XB(World, "spawnBlockParticles", Sandbox, world_spawnblockparticles)                      \
    XB(World, "spawnSplashParticles", Sandbox, world_splashparticles)                         \
    XB(World, "playSound",       Sandbox, world_playsound)                                    \
    XB(World, "levelEvent",      Trusted, world_levelevent)                                   \
    XB(World, "spawnFloatingText",   Sandbox, world_spawnfloatingtext)                        \
    XB(World, "moveFloatingText",    Sandbox, world_movefloatingtext)                         \
    XB(World, "setFloatingText",     Sandbox, world_setfloatingtext)                          \
    XB(World, "setFloatingTextTitle",    Sandbox, world_setfloatingtexttitle)                 \
    XB(World, "setFloatingTextBody",     Sandbox, world_setfloatingtextbody)                  \
    XB(World, "setFloatingTextVisible",  Sandbox, world_setfloatingtextvisible)               \
    XB(World, "setFloatingTextFollow",   Sandbox, world_setfloatingtextfollow)                \
    XB(World, "setFloatingTextFollowPlayer", Sandbox, world_setfloatingtextfollowplayer)      \
    XB(World, "setFloatingTextViewers",  Sandbox, world_setfloatingtextviewers)               \
    XB(World, "getFloatingTexts",        Sandbox, world_getfloatingtexts)                     \
    XB(World, "removeFloatingText",      Sandbox, world_removefloatingtext)                   \
    XB(World, "spawnEntity",     Sandbox, world_spawnentity)                                  \
    XB(World, "setEntityNameTag", Trusted, world_setentitynametag)                            \
    XB(World, "getEntityNameTag", Trusted, world_getentitynametag)                            \
    XB(World, "getEntitySkin",   Trusted, world_getentityskin)                                \
    XB(World, "setEntitySkin",   Trusted, world_setentityskin)                                \
    XB(World, "lookAt",          Trusted, world_lookat)                                       \
    XB(World, "setEntityNoAi",   Trusted, world_setentitynoai)                                \
    XB(World, "getEntityNoAi",   Trusted, world_getentitynoai)                                \
    XB(World, "spawnEntityTo",   Trusted, world_spawnentityto)                                \
    XB(World, "despawnEntityFrom", Trusted, world_despawnentityfrom)                          \
    XB(World, "moveEntity",      Sandbox, world_moveentity)                                   \
    XB(World, "removeEntity",    Sandbox, world_removeentity)                                 \
    XB(World, "getEntity",       Sandbox, world_getentity)                                    \
    XB(World, "getEntities",     Sandbox, world_getentities)                                  \
    XB(World, "entityTypes",     Sandbox, world_entitytypes)                                  \
    XB(World, "unload",          Trusted, world_unload)                                       \
    XB(World, "getEntityHealth", Sandbox, world_getentityhealth)                              \
    XB(World, "getEntityMaxHealth", Sandbox, world_getentitymaxhealth)                        \
    XB(World, "setEntityHealth", Trusted, world_setentityhealth)                              \
    XB(World, "setEntityMaxHealth", Trusted, world_setentitymaxhealth)                        \
    XB(World, "damageEntity",    Trusted, world_damageentity)                                 \
    XB(World, "createExplosion", Trusted, world_createexplosion)                              \
    XB(World, "spawnPrimedTnt",  Sandbox, world_spawnprimedtnt)                               \
    XB(World, "afterTicks",      Sandbox, world_afterticks)                                   \
    XB(World, "addEntityEffect",    Trusted, world_addentityeffect)                           \
    XB(World, "removeEntityEffect", Trusted, world_removeentityeffect)                        \
    XB(World, "hasEntityEffect",    Sandbox, world_hasentityeffect)                           \
    XB(World, "getEntityEffect",    Sandbox, world_getentityeffect)                           \
    XB(World, "getEntityEffects",   Sandbox, world_getentityeffects)                          \
    XB(World, "clearEntityEffects", Trusted, world_clearentityeffects)                        \
    X(World, "blockId",          Sandbox, int32_t,  (int32_t x, int32_t y, int32_t z),        getBlockId) \
    X(World, "time",             Sandbox, int32_t,  (),                                       time) \
    X(World, "entityObject",     Trusted, EntityRef, (int64_t eid),                           entityObject) \
    CSX_HIDE(World, "rebuildMobBlobs")

// ---- Entity ----
#define CS_DESC_ENTITY(X, XB)                                                                 \
    X(Entity, "runtimeId",   Trusted, int64_t, (),                                            runtimeId) \
    X(Entity, "nameTag",     Trusted, std::string, (),                                        getNameTag) \
    CSX_HIDE(Entity, "tickInternal")

// ---- Player ----
#define CS_DESC_PLAYER(X, XB)                                                                 \
    X(Player, "name",         Sandbox, std::string, (),                                        getName) \
    X(Player, "isOnline",     Sandbox, bool,        (),                                         isOnline) \
    X(Player, "isOp",         Sandbox, bool,        (),                                         isOp) \
    X(Player, "kick",         Trusted, void,        (std::string reason),                       kick) \
    X(Player, "sendMessage",  Sandbox, void,        (std::string msg),                          sendMessage) \
    X(Player, "tip",          Sandbox, void,        (std::string msg),                          sendTip) \
    X(Player, "popup",        Sandbox, void,        (std::string msg),                          sendPopup) \
    X(Player, "position",     Sandbox, Vec3,        (),                                         position) \
    X(Player, "health",       Sandbox, float,       (),                                         health) \
    X(Player, "setHealth",    Trusted, void,        (int32_t hp),                               setHealth) \
    X(Player, "teleport",     Trusted, void,        (double x, double y, double z),             teleport) \
    X(Player, "playSound",    Sandbox, bool,        (std::string sound, double x, double y, double z, float pitch), playSound) \
    X(Player, "world",        Trusted, WorldPtr,    (),                                         getWorld) \
    X(Player, "address",      Trusted, std::string, (),                                         getAddress) \
    X(Player, "port",         Trusted, uint16_t,    (),                                         port) \
    X(Player, "ping",         Trusted, uint32_t,    (),                                         getPing) \
    X(Player, "uniqueId",     Trusted, std::string, (),                                         getUniqueId) \
    X(Player, "gamemode",     Sandbox, int32_t,     (),                                         gamemode) \
    X(Player, "setGamemode",  Trusted, void,        (int32_t gm),                               setGamemode) \
    CSX_HIDE(Player, "forwardLoginPacket")
