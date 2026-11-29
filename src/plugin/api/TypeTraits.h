// SPDX-License-Identifier: LGPL-3.0-or-later
// TypeTraits — the Lua <-> C++ conversion vocabulary for the generated
// F11 trampolines. One pusher/checker per descriptor type; the hot path
// does no string lookups and no allocations beyond the Lua value.
//
// The GENERATED handles live in their own metatables ("cs.world",
// "cs.player") — shared_ptr-backed boxes with a generation counter
// (descriptor/BindRuntime.h). The manual binding's handles (the world
// name-string userdata) stay untouched: existing plugins keep working,
// the generated surface is additive.
#pragma once
#include "BindRuntime.h"
#include "Server.h"
#include "entity/Living.h"
#include "Player.h"
#include "world/World.h"
#include "entity/Entity.h"

namespace cursestone::plugin {
namespace csbind {

inline constexpr const char* kWorldGenMeta = "cs.world";
inline constexpr const char* kPlayerGenMeta = "cs.player";
inline constexpr const char* kEntityGenMeta = "cs.entity";

using EntityRef = std::shared_ptr<entity::Entity>;
using WorldRef = std::shared_ptr<world::World>;
using PlayerRef = std::shared_ptr<Player>;

// ---- handles ------------------------------------------------------------

// Compatibility: generated functions accept the NEW generated handles
// AND the legacy name-string handles the manual binding hands out —
// existing plugins keep working, the descriptor names migrate the
// surface. The fast path is the generated box (one luaL_testudata);
// the legacy path does the name lookup only for old handles.
inline World* check_world(lua_State* L, int idx) {
    if (auto* box = static_cast<HandleBox<world::World>*>(
            luaL_testudata(L, idx, kWorldGenMeta)))
        return checkHandle<world::World>(L, idx, kWorldGenMeta);
    if (auto* name = static_cast<std::string*>(luaL_testudata(L, idx, "CS.World"))) {
        world::World* w = Server::getInstance().getWorldByName(*name);
        if (!w)
            luaL_error(L, "stale world handle: '%s' is no longer loaded",
                       name->c_str());
        return w;
    }
    luaL_error(L, "bad argument #%d: expected a world handle", idx);
    return nullptr;
}

inline Player* check_player_handle(lua_State* L, int idx) {
    if (auto* box = static_cast<HandleBox<Player>*>(
            luaL_testudata(L, idx, kPlayerGenMeta)))
        return checkHandle<Player>(L, idx, kPlayerGenMeta);
    if (auto* name = static_cast<std::string*>(luaL_testudata(L, idx, "CS.Player"))) {
        for (auto& p : Server::getInstance().playersSnapshotRef()) {
            if (p && !p->isPendingRemoval() && p->getName() == *name)
                return p.get();
        }
        luaL_error(L, "stale player handle: '%s' is offline", name->c_str());
    }
    luaL_error(L, "bad argument #%d: expected a player handle", idx);
    return nullptr;
}

inline void push_world_handle(lua_State* L, const WorldRef& w) {
    pushHandle<world::World>(L, w, kWorldGenMeta);
}

// Borrowed World* (getWorld/Player::getWorld) -> shared handle. World is
// enable_shared_from_this and owned by the Server's world list, so the
// conversion is always legal for a live world.
inline WorldRef borrow_world_shared(world::World* w) {
    return w ? w->shared_from_this() : WorldRef();
}

inline void push_player_handle(lua_State* L, const PlayerRef& p) {
    pushHandle<Player>(L, p, kPlayerGenMeta);
}

inline void push_entity(lua_State* L, const EntityRef& e) {
    // Entities share the world handle metatable shape but carry their
    // own type tag: the box type is Entity, the metatable is "cs.entity".
    pushHandle<entity::Entity>(L, e, "cs.entity");
}

inline EntityRef check_entity(lua_State* L, int idx) {
    auto* box = static_cast<HandleBox<entity::Entity>*>(
        luaL_testudata(L, idx, kEntityGenMeta));
    if (!box)
        luaL_error(L, "bad argument #%d: expected an entity handle", idx);
    if (box->generation != Handles<entity::Entity>::get().generation(box->obj.get()))
        luaL_error(L, "stale entity handle: the entity was despawned");
    return box->obj;
}

// The self argument of generated Entity methods (the descriptor calls
// need the raw pointer with the stale check).
inline entity::Entity* check_entity_self(lua_State* L, int idx) {
    return checkHandle<entity::Entity>(L, idx, kEntityGenMeta);
}

// ---- Vec3 (math::Vector3 is the C POD mcp_vector3_t) --------------------

inline void push_vec3(lua_State* L, const math::Vector3& v) {
    lua_createtable(L, 0, 3);
    lua_pushnumber(L, (lua_Number)v.x);
    lua_setfield(L, -2, "x");
    lua_pushnumber(L, (lua_Number)v.y);
    lua_setfield(L, -2, "y");
    lua_pushnumber(L, (lua_Number)v.z);
    lua_setfield(L, -2, "z");
}

inline math::Vector3 check_vec3(lua_State* L, int idx) {
    luaL_checktype(L, idx, LUA_TTABLE);
    lua_getfield(L, idx, "x");
    lua_getfield(L, idx, "y");
    lua_getfield(L, idx, "z");
    math::Vector3 v{luaL_checknumber(L, -3), luaL_checknumber(L, -2),
                    luaL_checknumber(L, -1)};
    lua_pop(L, 3);
    return v;
}

} // namespace csbind
} // namespace cursestone::plugin
