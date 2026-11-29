// SPDX-License-Identifier: LGPL-3.0-or-later
// ApiDescriptor — the SINGLE export surface both the C++ SDK and Lua
// read (F11). Every entry is one X-macro line: (Class, "luaName",
// capability, return type, (parameter list with names), C++ member).
//
//   - Adding a method to the descriptor exposes it to Lua WITHOUT
//     hand-written bindings: the build-time generator (Python stdlib
//     only, tools/gen_lua_bindings.py) turns these lines into the Lua
//     trampolines, the LuaLS stubs and the API docs — all into the
//     build directory, nothing generated is committed.
//   - The generated trampolines call `self->member(...)` directly, so
//     a member that disappears breaks the BUILD: SDK parity is checked
//     at compile time, and the runtime parity test walks the same list
//     against the Lua tables.
//   - `Sandbox` capability = callable from a sandboxed Lua plugin;
//     `Trusted` = trusted-only (the method is absent — not stubbed —
//     from the sandbox table).
//   - CSX_HIDE(Class, "name") documents a deliberately hidden member:
//     the parity test asserts it does NOT appear in Lua.
//
// This header is DATA: it is only ever parsed by the generator and
// expanded by it; nothing else includes it.
#pragma once

// ---- World (the F11 spike: descriptor coverage starts here) ----
#define CS_DESC_WORLD(X)                                                                      \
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

// ---- Entity (minimal block: the stale-handle test needs one callable
// method on an entity handle) ----
#define CS_DESC_ENTITY(X)                                                                     \
    X(Entity, "runtimeId",   Trusted, int64_t, (),                                            runtimeId) \
    X(Entity, "nameTag",     Trusted, std::string, (),                                        getNameTag) \
    CSX_HIDE(Entity, "tickInternal")

// ---- Player (the F11 spike: descriptor coverage starts here) ----
#define CS_DESC_PLAYER(X)                                                                     \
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
