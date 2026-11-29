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

// BindingsRegistries — the Lua `registries` table: the SAME extension
// registries the native cs::registries surface writes into. Entries are
// owner-tracked by the LuaPlugin, so a reload retires them the same way.
//
//   registries.registerEntity(id, name, aliasesTable, maxHealth)
//   registries.registerItem(id)
//   registries.registerEffect(id, name)
//   registries.enablePacketHooks()          (operator flag required)
//
// Generators and recipes stay native-only: building a Generator needs a
// C++ factory and recipes need ItemStack construction on the C++ side.
#include "plugin/backends/lua/LuaBindings.h"
#include "plugin/backends/lua/LuaPlugin.h"
#include "item/Item.h"
#include "plugin/core/PluginRegistries.h"
#include <memory>

namespace cursestone::plugin {

namespace {

// registries.registerEntity(id, name, aliases, maxHealth)
int l_register_entity(lua_State* L) {
    LuaPlugin* pl = LuaPlugin::from(L);
    int32_t id = (int32_t)luaL_checkinteger(L, 1);
    const char* name = luaL_checkstring(L, 2);
    std::vector<std::string> aliases;
    if (lua_istable(L, 3)) {
        lua_pushnil(L);
        while (lua_next(L, 3)) {
            if (lua_isstring(L, -1))
                aliases.emplace_back(lua_tostring(L, -1));
            lua_pop(L, 1);
        }
    }
    float maxHealth = (float)(lua_gettop(L) >= 4 && !lua_isnil(L, 4)
                                  ? luaL_checknumber(L, 4)
                                  : 20.0);
    bool ok = registry::PluginRegistries::get().registerEntityType(pl, id, name,
                                                                   std::move(aliases), maxHealth);
    lua_pushboolean(L, ok);
    return 1;
}

// registries.registerItem(id)
int l_register_item(lua_State* L) {
    LuaPlugin* pl = LuaPlugin::from(L);
    int32_t id = (int32_t)luaL_checkinteger(L, 1);
    if (id <= 0 || id > 65535) {
        lua_pushboolean(L, false);
        return 1;
    }
    auto item = std::make_unique<cursestone::item::Item>((uint16_t)id);
    bool ok = registry::PluginRegistries::get().registerItem(pl, std::move(item));
    lua_pushboolean(L, ok);
    return 1;
}

// registries.registerEffect(id, name)
int l_register_effect(lua_State* L) {
    LuaPlugin* pl = LuaPlugin::from(L);
    int32_t id = (int32_t)luaL_checkinteger(L, 1);
    const char* name = luaL_checkstring(L, 2);
    bool ok = registry::PluginRegistries::get().registerEffect(pl, id, name);
    lua_pushboolean(L, ok);
    return 1;
}

// registries.enablePacketHooks()
int l_enable_packet_hooks(lua_State* L) {
    LuaPlugin* pl = LuaPlugin::from(L);
    bool ok = registry::PluginRegistries::get().enablePacketHooks(pl);
    lua_pushboolean(L, ok);
    return 1;
}

const luaL_Reg registriesF[] = {
    {"registerEntity", l_register_entity},
    {"registerItem", l_register_item},
    {"registerEffect", l_register_effect},
    {"enablePacketHooks", l_enable_packet_hooks},
    {nullptr, nullptr},
};

} // namespace

void bindRegistries(lua_State* L) {
    lua_newtable(L);
    luaL_setfuncs(L, registriesF, 0);
    lua_setglobal(L, "registries");
}

} // namespace cursestone::plugin
