// SPDX-License-Identifier: LGPL-3.0-or-later
// BindRuntime.cpp — the non-template half of the F11 binding runtime:
// callback registry (per-plugin refs, cleared on disable), the
// capability table registration and the descriptor-surface registry the
// parity test walks.
#include "BindRuntime.h"
#include "plugin/backends/lua/LuaPlugin.h"
#include "event/EventManager.h"
#include <unordered_map>
#include <utility>

namespace cursestone::plugin {

// -------------------------------------------------------------- callbacks
namespace {

struct CallbackEntry {
    lua_State* L = nullptr;
    std::vector<int> refs; // REGISTRYINDEX refs this plugin owns.
};

struct CallbackStore {
    std::unordered_map<LuaPlugin*, CallbackEntry> byPlugin;
};

CallbackStore& callbacks() {
    static CallbackStore s;
    return s;
}

} // namespace

std::function<void()> makeCallback(lua_State* L, LuaPlugin* plugin, int idx) {
    if (!plugin || !lua_isfunction(L, idx))
        return {};
    luaL_checktype(L, idx, LUA_TFUNCTION);
    // Store the function in the registry; the plugin owns the ref.
    lua_pushvalue(L, idx);
    const int ref = luaL_ref(L, LUA_REGISTRYINDEX);
    callbacks().byPlugin[plugin].L = L;
    callbacks().byPlugin[plugin].refs.push_back(ref);

    // The closure: re-check the plugin is alive and enabled at every
    // fire — a task scheduled by a disabled plugin must not run its
    // body (and the ref is dropped wholesale on disable).
    return [plugin, ref]() {
        if (!plugin->isEnabled())
            return;
        lua_State* L2 = plugin->L();
        if (!L2)
            return;
        lua_rawgeti(L2, LUA_REGISTRYINDEX, ref);
        plugin->pcall(0, 0);
    };
}

void clearCallbacks(LuaPlugin* plugin) {
    auto it = callbacks().byPlugin.find(plugin);
    if (it == callbacks().byPlugin.end())
        return;
    // The plugin's lua_State is still open at disable time (it closes
    // at unload, after disable) — release the refs while the VM lives.
    if (it->second.L) {
        for (int ref : it->second.refs)
            luaL_unref(it->second.L, LUA_REGISTRYINDEX, ref);
    }
    callbacks().byPlugin.erase(it);
}

// ------------------------------------------------------------ capabilities
void registerGeneratedTable(lua_State* L, const char* metaName,
                            const luaL_Reg* trusted, const luaL_Reg* sandbox) {
    // luaL_newmetatable creates the metatable on first use (the
    // generated binder runs before any handle was ever pushed) and
    // pushes the existing one otherwise.
    if (luaL_newmetatable(L, metaName) == 0) {
        // Already existed: keep whatever manual __index it carries.
        lua_getfield(L, -1, "__index");
        if (!lua_istable(L, -1)) {
            lua_pop(L, 2);
            return; // nothing to merge into
        }
        lua_pop(L, 1);
    }
    // Merge straight into the live __index table — CREATING it when the
    // metatable is fresh (the generated binder runs before any handle
    // was ever pushed). The caller decides WHICH tables exist for this
    // VM (the capability split): a sandboxed plugin binds only the
    // sandbox table, so a Trusted method is HIDDEN — absent, not
    // stubbed. Generated names never collide with the manual surface:
    // the parity test guards that.
    lua_getfield(L, -1, "__index");
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        lua_newtable(L);
        lua_pushvalue(L, -1);
        lua_setfield(L, -3, "__index"); // meta.__index = the method table
    }
    if (trusted)
        luaL_setfuncs(L, trusted, 0);
    if (sandbox)
        luaL_setfuncs(L, sandbox, 0);
    lua_pop(L, 2); // __index + metatable

    // Record what THIS VM got, for the runtime parity walk
    // (csApiMethods["cs.world"]["name"] = true, ...).
    lua_getglobal(L, "csApiMethods");
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        lua_newtable(L);
        lua_setglobal(L, "csApiMethods");
        lua_getglobal(L, "csApiMethods");
    }
    lua_getfield(L, -1, metaName);
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        lua_newtable(L);
        lua_setfield(L, -2, metaName);
        lua_getfield(L, -1, metaName);
    }
    for (const luaL_Reg* t : {trusted, sandbox}) {
        for (const luaL_Reg* r = t; r && r->name; ++r) {
            lua_pushboolean(L, 1);
            lua_setfield(L, -2, r->name);
        }
    }
    lua_pop(L, 2); // methods table + csApiMethods (the global itself was fetched)
}

void registerDescriptorSurface(lua_State* L, const char* className,
                               const MethodInfo* methods) {
    lua_getglobal(L, "csApiDescriptor");
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        lua_newtable(L);
        lua_setglobal(L, "csApiDescriptor");
        lua_getglobal(L, "csApiDescriptor");
    }
    lua_newtable(L);
    int i = 1;
    for (const MethodInfo* m = methods; m->luaName; ++m) {
        lua_newtable(L);
        lua_pushstring(L, m->luaName);
        lua_setfield(L, -2, "name");
        lua_pushboolean(L, m->trustedOnly);
        lua_setfield(L, -2, "trustedOnly");
        lua_rawseti(L, -2, i++);
    }
    lua_setfield(L, -2, className);
    lua_pop(L, 1);
}

// ------------------------------------------------------------ globals
void registerGlobalApiTable(lua_State* L, const char* globalName,
                            const luaL_Reg* trusted, const luaL_Reg* sandbox) {
    // Create (or reuse) the global table, then merge the rows this VM's
    // capability set allows: a sandboxed plugin binds only the sandbox
    // table, so a Trusted row is HIDDEN — absent, not stubbed.
    lua_getglobal(L, globalName);
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        lua_newtable(L);
        lua_pushvalue(L, -1);
        lua_setglobal(L, globalName);
    }
    if (trusted)
        luaL_setfuncs(L, trusted, 0);
    if (sandbox)
        luaL_setfuncs(L, sandbox, 0);

    // Record what THIS VM got, for the runtime parity walk
    // (csApiMethods["log"]["info"] = true, ...).
    lua_getglobal(L, "csApiMethods");
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        lua_newtable(L);
        lua_setglobal(L, "csApiMethods");
        lua_getglobal(L, "csApiMethods");
    }
    lua_getfield(L, -1, globalName);
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        lua_newtable(L);
        lua_setfield(L, -2, globalName);
        lua_getfield(L, -1, globalName);
    }
    for (const luaL_Reg* t : {trusted, sandbox}) {
        for (const luaL_Reg* r = t; r && r->name; ++r) {
            lua_pushboolean(L, 1);
            lua_setfield(L, -2, r->name);
        }
    }
    lua_pop(L, 3); // methods table + csApiMethods + the global itself
}

void registerMethodKey(lua_State* L, const char* className, const char* key) {
    lua_getglobal(L, "csApiMethodKeys");
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        lua_newtable(L);
        lua_setglobal(L, "csApiMethodKeys");
        lua_getglobal(L, "csApiMethodKeys");
    }
    lua_pushstring(L, key);
    lua_setfield(L, -2, className);
    lua_pop(L, 1);
}

void linkLegacyAlias(lua_State* L, const char* legacyMeta, const char* genMeta) {
    // Chains the legacy metatable's __index to the generated one:
    // setmetatable(legacyIndex, {__index = genIndex}). Manual entries
    // are found first (the chain only fills the gaps); the generated
    // rows keep their own capability gating per VM.
    if (luaL_newmetatable(L, legacyMeta) != 0) {
        lua_pop(L, 1); // fresh metatable: the manual binder owns this surface
        return;
    }
    // [legacyMeta]
    lua_getfield(L, -1, "__index");
    if (!lua_istable(L, -1)) {
        lua_pop(L, 2); // no __index yet: nothing to chain
        return;
    }
    // [legacyMeta, legacyIndex]
    if (luaL_newmetatable(L, genMeta) != 0) {
        lua_pop(L, 3); // fresh gen metatable (no rows yet): bail
        return;
    }
    // [legacyMeta, legacyIndex, genMeta]
    lua_getfield(L, -1, "__index");
    if (!lua_istable(L, -1)) {
        lua_pop(L, 3);
        return;
    }
    // [legacyMeta, legacyIndex, genMeta, genIndex]
    lua_newtable(L);                // [.., genIndex, chain]
    lua_pushvalue(L, -2);           // [.., chain, genIndexCopy]
    lua_setfield(L, -2, "__index"); // chain.__index = genIndexCopy
    // [.., genIndex, chain]
    lua_setmetatable(L, -4);        // legacyIndex.metatable = chain (pops chain)
    // [legacyMeta, legacyIndex, genMeta, genIndex]
    lua_pop(L, 3);
}

} // namespace cursestone::plugin
