// SPDX-License-Identifier: LGPL-3.0-or-later
// ApiDescriptor — the SINGLE export surface both the C++ SDK and Lua
// read (F11/F13). Every entry is one X-macro line; the build-time
// generator (Python stdlib only, tools/gen_lua_bindings.py) turns the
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
    XB(Server, "broadcast", Trusted, server_broadcast)                                        \
    XB(Server, "players",   Sandbox, server_players)                                          \
    XB(Server, "getPlayer", Sandbox, server_getplayer)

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
    XB(PlayerApi, "setNameTag",     Trusted, player_setNameTag)                              \
    XB(PlayerApi, "getNameTag",     Sandbox, player_getNameTag)                              \
    XB(PlayerApi, "setDisplayName", Trusted, player_setDisplayName)                           \
    XB(PlayerApi, "getDisplayName", Sandbox, player_getDisplayName)                           \
    XB(PlayerApi, "getPosition",    Sandbox, player_getPosition)                              \
    XB(PlayerApi, "getRotation",    Sandbox, player_getRotation)                              \
    XB(PlayerApi, "setRotation",    Trusted, player_setRotation)                              \
    XB(PlayerApi, "setMotion",      Trusted, player_setMotion)                               \
    XB(PlayerApi, "kill",           Trusted, player_kill)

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

// ---- World ----
CS_DESC_ALIAS(World, "CS.World")
#define CS_DESC_WORLD(X, XB)                                                                  \
    X(World, "name",          Sandbox, std::string, (),                                        name) \
    X(World, "blockId",       Sandbox, int32_t,     (int32_t x, int32_t y, int32_t z),          getBlockId) \
    X(World, "setBlock",      Sandbox, void,        (int32_t x, int32_t y, int32_t z,           \
                                         uint8_t id, uint8_t data),                        setBlock) \
    X(World, "time",          Sandbox, int32_t,     (),                                         time) \
    X(World, "setTime",       Sandbox, void,        (int32_t t),                                setTime) \
    X(World, "spawnEntity",   Sandbox, int64_t,     (int32_t type, double x, double y,          \
                                         double z),                                       spawnMob) \
    X(World, "removeEntity",  Sandbox, bool,        (int64_t eid),                              removeMob) \
    X(World, "moveEntity",    Sandbox, bool,        (int64_t eid, double x, double y,           \
                                         double z),                                       moveMob) \
    X(World, "damageEntity",  Trusted, DamageApply, (int64_t eid, float amount),                \
                                         damageMob) \
    X(World, "entityObject",  Trusted, EntityRef,   (int64_t eid),                              entityObject) \
    X(World, "setEntityNameTag", Trusted, bool,     (int64_t eid, std::string tag),             setEntityNameTag) \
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
    X(Player, "sendMessage",  Sandbox, void,        (std::string msg),                          sendMessage) \
    X(Player, "position",     Sandbox, Vec3,        (),                                         position) \
    X(Player, "health",       Sandbox, float,       (),                                         health) \
    X(Player, "setHealth",    Trusted, void,        (int32_t hp),                               setHealth) \
    X(Player, "teleport",     Trusted, void,        (double x, double y, double z),             teleport) \
    X(Player, "world",        Trusted, WorldPtr,    (),                                         getWorld) \
    CSX_HIDE(Player, "forwardLoginPacket")
