/*
 _____                     _____ _
/  __ \                   /  ___| |
| |   | | | '__/ __|/ _ \`--. \ __/ _ \| '_ \ / _ \
| \__/\ |_| | |  \__ \  __/\__/ / || (_) | | | |  __/
 \____/\__,_|_|  |___/\___\____/ \__\___/|_| |_|\___/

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
// PhpBindings — registration, glue class lookup and the shared zval
// helpers every bridge body uses.
#include "plugin/backends/php/PhpBindings.h"
#include "plugin/backends/php/PhpPlugin.h"
#include "plugin/backends/php/PhpRuntime.h"
#include "event/entity/EntityDamageEvent.h" // DamageCause constants
#include "Server.h"
#include "Player.h"
#include "world/World.h"
#include <Zend/zend_API.h>
#include <Zend/zend_exceptions.h>
#include <Zend/zend_constants.h>
#include <cmath>
#include <lua.hpp>
#include <cstdlib>

namespace cursestone::plugin {

const zend_function_entry* PhpBindings::functions() {
    static std::vector<zend_function_entry> table;
    if (table.empty()) {
        csphpdetail::appendCoreFunctions(table);
        csphpdetail::appendDataFunctions(table);
        csphpdetail::appendCommandsFunctions(table);
        csphpdetail::appendEventsFunctions(table);
        csphpdetail::appendWorldFunctions(table);
        table.push_back(zend_function_entry{nullptr, nullptr, nullptr, 0, 0});
    }
    return table.data();
}

zend_class_entry* PhpBindings::pluginBaseCe() {
    static zend_class_entry* ce = nullptr;
    if (!ce) {
        const char* name = "CurseStone\\PluginBase";
        zend_string* n = zend_string_init(name, strlen(name), 0);
        ce = zend_lookup_class(n);
        zend_string_release(n);
    }
    return ce;
}

zend_class_entry* PhpBindings::eventCe() {
    static zend_class_entry* ce = nullptr;
    if (!ce) {
        const char* name = "CurseStone\\Event";
        zend_string* n = zend_string_init(name, strlen(name), 0);
        ce = zend_lookup_class(n);
        zend_string_release(n);
    }
    return ce;
}

void PhpBindings::stampGlueState() {
    // events.CAUSE — the DamageCause constant map, stamped onto the
    // glue's Events class (constants, not callables; the hand-stamped
    // state the Lua global carries too).
    const char* name = "CurseStone\\Events";
    zend_string* n = zend_string_init(name, strlen(name), 0);
    zend_class_entry* events = zend_lookup_class(n);
    zend_string_release(n);
    if (!events)
        return;
    zval map;
    array_init(&map);
    auto set = [&map](const char* key, event::entity::DamageCause cause) {
        zval v;
        ZVAL_LONG(&v, static_cast<int64_t>(cause));
        add_assoc_zval(&map, key, &v);
    };  // the map owns every row
    // CAUSE map rows transfer their references (no per-row dtor).
    set("CUSTOM", event::entity::DamageCause::CUSTOM);
    set("ENTITY_ATTACK", event::entity::DamageCause::ENTITY_ATTACK);
    set("CONTACT", event::entity::DamageCause::CONTACT);
    set("FALL", event::entity::DamageCause::FALL);
    set("LAVA", event::entity::DamageCause::LAVA);
    set("FIRE", event::entity::DamageCause::FIRE);
    set("FIRE_TICK", event::entity::DamageCause::FIRE_TICK);
    set("DROWNING", event::entity::DamageCause::DROWNING);
    set("CACTUS", event::entity::DamageCause::CACTUS);
    set("STARVATION", event::entity::DamageCause::STARVATION);
    set("VOID", event::entity::DamageCause::VOID);
    set("PROJECTILE", event::entity::DamageCause::PROJECTILE);
    zend_update_static_property(events, ZEND_STRL("CAUSE"), &map);
    zval_ptr_dtor(&map);
}

void PhpBindings::onPluginDisabled(PhpPlugin* plugin) {
    csphp::clearCustomEvents(plugin);
}

} // namespace cursestone::plugin

namespace cursestone::plugin {
namespace csphp {

PhpPlugin* plugin() {
    return PhpRuntime::get().current();
}

world::World* resolveWorld(const std::string& name) {
    return Server::getInstance().getWorldByName(name);
}

Player* findPlayerExact(const std::string& name) {
    return Server::getInstance().getPlayerExact(name);
}

int64_t cellCoord(double value) {
    // NaN fails both comparisons; +/-inf fails the bounds (the same
    // contract the Lua cellCoord applies).
    if (!(value >= -2147483648.0 && value <= 2147483647.0)) {
        zend_argument_value_error(1, "cell coordinate out of range");
        return 0;
    }
    return static_cast<int64_t>(std::floor(value));
}

bool argString(const zval* v, std::string& out) {
    if (!v || Z_TYPE_P(v) != IS_STRING)
        return false;
    out.assign(Z_STRVAL_P(v), Z_STRLEN_P(v));
    return true;
}

void setString(zval* z, const std::string& s) {
    ZVAL_STRINGL(z, s.data(), s.size());
}

void newArray(zval* z) {
    array_init(z);
}

void addAssocString(zval* arr, const char* key, const std::string& s) {
    add_assoc_stringl(arr, key, const_cast<char*>(s.data()), s.size());
}

void addAssocDouble(zval* arr, const char* key, double v) {
    add_assoc_double(arr, key, v);
}

void addAssocLong(zval* arr, const char* key, int64_t v) {
    add_assoc_long(arr, key, v);
}

void addAssocBool(zval* arr, const char* key, bool v) {
    add_assoc_bool(arr, key, v ? 1 : 0);
}

void addAssocZval(zval* arr, const char* key, zval* v) {
    add_assoc_zval(arr, key, v);
}

zval luaToZval(lua_State* L, int idx) {
    // Absolutize before pushing: the recursion and lua_next below would
    // otherwise walk a shifted relative index.
    if (idx < 0)
        idx = lua_gettop(L) + 1 + idx;
    zval out;
    switch (lua_type(L, idx)) {
    case LUA_TTABLE: {
        array_init(&out);
        // String keys become assoc entries, integer keys a list in
        // order (the YAML subset only produces these shapes).
        lua_pushnil(L);
        while (lua_next(L, idx) != 0) {
            if (lua_type(L, -2) == LUA_TSTRING) {
                // The key is copied before conversion: lua_tolstring
                // would mutate the stack slot lua_next relies on.
                lua_pushvalue(L, -2);
                size_t klen = 0;
                const char* k = lua_tolstring(L, -1, &klen);
                std::string key(k, klen);
                lua_pop(L, 1);
                zval v = luaToZval(L, -1);
                // The hash takes the value's reference; no dtor here.
                add_assoc_zval(&out, key.c_str(), &v);
            } else {
                zval v = luaToZval(L, -1);
                add_next_index_zval(&out, &v);
            }
            lua_pop(L, 1); // pop value, keep key for lua_next
        }
        break;
    }
    case LUA_TBOOLEAN:
        ZVAL_BOOL(&out, lua_toboolean(L, idx) ? 1 : 0);
        break;
    case LUA_TNUMBER: {
        lua_Number n = lua_tonumber(L, idx);
        if (n == static_cast<lua_Number>(static_cast<int64_t>(n)))
            ZVAL_LONG(&out, static_cast<int64_t>(n));
        else
            ZVAL_DOUBLE(&out, static_cast<double>(n));
        break;
    }
    case LUA_TSTRING: {
        size_t len = 0;
        const char* s = lua_tolstring(L, idx, &len);
        ZVAL_STRINGL(&out, s, len);
        break;
    }
    default:
        ZVAL_NULL(&out);
        break;
    }
    return out;
}

void zvalToLua(const zval* v, lua_State* L) {
    switch (Z_TYPE_P(v)) {
    case IS_STRING:
        lua_pushlstring(L, Z_STRVAL_P(v), Z_STRLEN_P(v));
        break;
    case IS_LONG:
        lua_pushinteger(L, static_cast<lua_Integer>(Z_LVAL_P(v)));
        break;
    case IS_DOUBLE:
        lua_pushnumber(L, static_cast<lua_Number>(Z_DVAL_P(v)));
        break;
    case IS_TRUE:
        lua_pushboolean(L, 1);
        break;
    case IS_FALSE:
        lua_pushboolean(L, 0);
        break;
    case IS_ARRAY: {
        lua_newtable(L);
        // Numeric keys re-base to Lua's 1-based lists; string keys pass
        // through (the YAML serializer only accepts these).
        zend_ulong numKey = 0;
        zend_string* strKey = nullptr;
        zval* item = nullptr;
        ZEND_HASH_FOREACH_KEY_VAL(Z_ARRVAL_P(v), numKey, strKey, item) {
            zvalToLua(item, L);
            if (strKey)
                lua_setfield(L, -2, ZSTR_VAL(strKey));
            else
                lua_rawseti(L, -2, static_cast<lua_Integer>(numKey) + 1);
        }
        ZEND_HASH_FOREACH_END();
        break;
    }
    default:
        lua_pushnil(L);
        break;
    }
}

} // namespace csphp
} // namespace cursestone::plugin
