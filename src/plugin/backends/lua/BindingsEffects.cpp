/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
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
// SPDX-License-Identifier: LGPL-3.0-or-later

// BindingsEffects — the Lua effect surface over cs::effects, Living and
// World. Durations are ticks and amplifiers are zero-based levels.
//
//   effects.list()                      -> { {id,name,color,bad,instant,custom}, ... }
//   effects.get(id)                     -> {id,name,color,bad,instant,custom} | nil
//   player.addEffect(name, id, ticks [, amplifier])
//   player.removeEffect(name, id)       -> true when the player had it
//   player.hasEffect(name, id)
//   player.getEffect(name, id)          -> {id,name,duration,amplifier} | nil
//   player.getEffects(name)             -> array of those | nil
//   player.clearEffects(name)
//   world:addEntityEffect(eid, id, ticks [, amplifier])
//   world:removeEntityEffect(eid, id)
//   world:hasEntityEffect(eid, id)
//   world:getEntityEffect(eid, id)
//   world:getEntityEffects(eid)
//   world:clearEntityEffects(eid)
//
// The add functions return false for an unknown target, an unknown effect
// id or a non-positive duration. A true result means the effect entered
// the regular pipeline: a cancelled EntityEffect event or a weaker
// amplifier than the running effect still answers true.
#include "plugin/backends/lua/LuaBindings.h"
#include "cursestone/Effects.h"
#include "Player.h"
#include "world/World.h"
#include "entity/Effect.h"
#include <algorithm>
#include <limits>
#include <vector>

namespace cursestone::plugin {

namespace csbridge {
Player* findPlayer(lua_State* L, int idx);
World* bridgeWorld(lua_State* L, int idx);
} // namespace csbridge

namespace {

int32_t checkInt32(lua_State* L, int idx) {
    const lua_Integer v = luaL_checkinteger(L, idx);
    return static_cast<int32_t>(std::clamp<lua_Integer>(
        v, std::numeric_limits<int32_t>::min(), std::numeric_limits<int32_t>::max()));
}

int32_t optAmplifier(lua_State* L, int idx) {
    return lua_isnoneornil(L, idx) ? 0 : checkInt32(L, idx);
}

void pushInfo(lua_State* L, const cs::effects::EffectInfo& info) {
    lua_createtable(L, 0, 6);
    lua_pushinteger(L, info.id);
    lua_setfield(L, -2, "id");
    lua_pushlstring(L, info.name.data(), info.name.size());
    lua_setfield(L, -2, "name");
    lua_pushinteger(L, info.color);
    lua_setfield(L, -2, "color");
    lua_pushboolean(L, info.bad);
    lua_setfield(L, -2, "bad");
    lua_pushboolean(L, info.instant);
    lua_setfield(L, -2, "instant");
    lua_pushboolean(L, info.custom);
    lua_setfield(L, -2, "custom");
}

void pushActive(lua_State* L, const entity::Effect& e) {
    lua_createtable(L, 0, 4);
    lua_pushinteger(L, static_cast<lua_Integer>(e.id()));
    lua_setfield(L, -2, "id");
    lua_pushlstring(L, e.name().data(), e.name().size());
    lua_setfield(L, -2, "name");
    lua_pushinteger(L, e.duration());
    lua_setfield(L, -2, "duration");
    lua_pushinteger(L, e.amplifier());
    lua_setfield(L, -2, "amplifier");
}

uint8_t effectIdArg(lua_State* L, int idx) {
    const int32_t id = checkInt32(L, idx);
    return static_cast<uint8_t>(id >= 1 && id <= 255 ? id : 0);
}

int pushBool(lua_State* L, bool v) {
    lua_pushboolean(L, v ? 1 : 0);
    return 1;
}

} // namespace

namespace csbridge {

int effects_list(lua_State* L) {
    const auto all = cs::effects::list();
    lua_createtable(L, static_cast<int>(all.size()), 0);
    for (size_t i = 0; i < all.size(); ++i) {
        pushInfo(L, all[i]);
        lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
    }
    return 1;
}

int effects_get(lua_State* L) {
    cs::effects::EffectInfo info;
    if (!cs::effects::info(checkInt32(L, 1), info)) {
        lua_pushnil(L);
        return 1;
    }
    pushInfo(L, info);
    return 1;
}

int player_addEffect(lua_State* L) {
    Player* p = findPlayer(L, 1);
    const int32_t id = checkInt32(L, 2);
    const int32_t ticks = checkInt32(L, 3);
    const int32_t amplifier = optAmplifier(L, 4);
    auto effect = cs::effects::create(id, ticks, amplifier);
    if (!p || !effect)
        return pushBool(L, false);
    p->addEffect(std::move(effect));
    return pushBool(L, true);
}

int player_removeEffect(lua_State* L) {
    Player* p = findPlayer(L, 1);
    const uint8_t id = effectIdArg(L, 2);
    if (!p || !p->hasEffect(id))
        return pushBool(L, false);
    p->removeEffect(id);
    return pushBool(L, true);
}

int player_hasEffect(lua_State* L) {
    Player* p = findPlayer(L, 1);
    const uint8_t id = effectIdArg(L, 2);
    return pushBool(L, p && p->hasEffect(id));
}

int player_getEffect(lua_State* L) {
    Player* p = findPlayer(L, 1);
    const uint8_t id = effectIdArg(L, 2);
    const entity::Effect* e = p ? p->getEffect(id) : nullptr;
    if (!e) {
        lua_pushnil(L);
        return 1;
    }
    pushActive(L, *e);
    return 1;
}

int player_getEffects(lua_State* L) {
    Player* p = findPlayer(L, 1);
    if (!p) {
        lua_pushnil(L);
        return 1;
    }
    const auto& active = p->effects();
    lua_createtable(L, static_cast<int>(active.size()), 0);
    lua_Integer n = 0;
    for (const auto& e : active) {
        pushActive(L, *e);
        lua_rawseti(L, -2, ++n);
    }
    return 1;
}

int player_clearEffects(lua_State* L) {
    Player* p = findPlayer(L, 1);
    if (!p)
        return pushBool(L, false);
    p->removeAllEffects();
    return pushBool(L, true);
}

int world_addentityeffect(lua_State* L) {
    World* w = bridgeWorld(L, 1);
    const lua_Integer eid = luaL_checkinteger(L, 2);
    const int32_t id = checkInt32(L, 3);
    const int32_t ticks = checkInt32(L, 4);
    const int32_t amplifier = optAmplifier(L, 5);
    auto effect = cs::effects::create(id, ticks, amplifier);
    if (!w || !effect || !w->mob(static_cast<int64_t>(eid)))
        return pushBool(L, false);
    w->addMobEffect(static_cast<int64_t>(eid), std::move(effect));
    return pushBool(L, true);
}

int world_removeentityeffect(lua_State* L) {
    World* w = bridgeWorld(L, 1);
    const lua_Integer eid = luaL_checkinteger(L, 2);
    const uint8_t id = effectIdArg(L, 3);
    return pushBool(L, w && w->removeMobEffect(static_cast<int64_t>(eid), id));
}

int world_hasentityeffect(lua_State* L) {
    World* w = bridgeWorld(L, 1);
    const lua_Integer eid = luaL_checkinteger(L, 2);
    const uint8_t id = effectIdArg(L, 3);
    if (!w)
        return pushBool(L, false);
    const auto active = w->mobEffects(static_cast<int64_t>(eid));
    return pushBool(L, std::any_of(active.begin(), active.end(), [id](const entity::Effect& e) {
                        return static_cast<uint8_t>(e.id()) == id;
                    }));
}

int world_getentityeffect(lua_State* L) {
    World* w = bridgeWorld(L, 1);
    const lua_Integer eid = luaL_checkinteger(L, 2);
    const uint8_t id = effectIdArg(L, 3);
    if (w) {
        for (const auto& e : w->mobEffects(static_cast<int64_t>(eid))) {
            if (static_cast<uint8_t>(e.id()) == id) {
                pushActive(L, e);
                return 1;
            }
        }
    }
    lua_pushnil(L);
    return 1;
}

int world_getentityeffects(lua_State* L) {
    World* w = bridgeWorld(L, 1);
    const lua_Integer eid = luaL_checkinteger(L, 2);
    if (!w || !w->mob(static_cast<int64_t>(eid))) {
        lua_pushnil(L);
        return 1;
    }
    const auto active = w->mobEffects(static_cast<int64_t>(eid));
    lua_createtable(L, static_cast<int>(active.size()), 0);
    lua_Integer n = 0;
    for (const auto& e : active) {
        pushActive(L, e);
        lua_rawseti(L, -2, ++n);
    }
    return 1;
}

int world_clearentityeffects(lua_State* L) {
    World* w = bridgeWorld(L, 1);
    const lua_Integer eid = luaL_checkinteger(L, 2);
    if (!w || !w->mob(static_cast<int64_t>(eid)))
        return pushBool(L, false);
    w->clearMobEffects(static_cast<int64_t>(eid));
    return pushBool(L, true);
}

} // namespace csbridge

} // namespace cursestone::plugin
