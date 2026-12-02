// SPDX-License-Identifier: LGPL-3.0-or-later
/*
 _____                     _____ _
/  __ \                   /  ___| |
| |   | | | '__/ __|/ _ \`--. \ __/ _ \| '_ \ / _ \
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
// BindRuntime — the F11 runtime the generated Lua trampolines call.
// Hand-written once, shared by every descriptor class:
//
//   - TypeTraits<T>: Lua <-> C++ conversions for the descriptor
//     vocabulary (string, integers, floats, bool, Vector3, handles,
//     optional, vector, DamageApply, callbacks). One specialization
//     per type; hot-path conversions do no string lookups and no
//     allocations beyond the Lua value itself.
//   - Handles<T>: shared_ptr-backed userdata handles WITH GENERATION —
//     every live object gets a generation counter bumped on despawn /
//     quit / unload; a Lua call on an expired handle is a clean error,
//     never a dangling dereference. The userdata keeps the shared_ptr
//     alive, so a handle can never outlive its object either.
//   - Callbacks: Lua functions convert to std::function via a registry
//     ref owned by the PLUGIN; LuaPlugin::disable drops every ref, so
//     nothing holds a reference past the plugin's life (and each
//     invocation re-checks the plugin is still enabled).
//   - Capabilities: each descriptor class registers two method tables
//     (trusted / sandbox); a sandbox plugin binds the reduced one — a
//     capability it lacks HIDES the method instead of erroring.
//
// THREADING (docs/THREADING.md): the whole Lua surface runs on the
// main thread (plugin hooks already do); no lock is taken here.
#pragma once
#include "cursestone/CsExport.h"
#include "cursestone/Plugin.h"
#include <lua.hpp>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

struct CS_API lua_State;
namespace cursestone {
namespace entity {
class CS_API Entity;
}
namespace world {
class CS_API World;
}
} // namespace cursestone
namespace cursestone::entity {
enum class DamageApply : int;
}

namespace cursestone::plugin {
class CS_API LuaPlugin;

// ---------------------------------------------------------------- handles
// One generation counter per live object address, per class. makeHandle
// stamps the current generation into the userdata; invalidate() bumps it
// (world unload, entity despawn, player quit). A mismatch = expired.
template <typename T>
class Handles {
  public:
    static Handles& get() {
        static Handles<T> h;
        return h;
    }

    /** @brief Records the object (idempotent) and returns its generation. */
    uint64_t generation(const T* raw) {
        auto& g = generations_[const_cast<T*>(raw)];
        return g ? g : (g = 1);
    }

    /** @brief Bumps the generation: every existing Lua handle expires. */
    void invalidate(const T* raw) {
        auto it = generations_.find(const_cast<T*>(raw));
        if (it != generations_.end())
            ++it->second;
    }

    /** @brief Forgets an object entirely (it left the registry). */
    void erase(const T* raw) {
        generations_.erase(const_cast<T*>(raw));
    }

  private:
    std::unordered_map<T*, uint64_t> generations_;
};

/** @brief The userdata layout for one generated handle: shared_ptr +
 *  generation, destroyed by __gc. Never a bare pointer. */
template <typename T>
struct HandleBox {
    std::shared_ptr<T> obj;
    uint64_t generation = 0;
};



/** @brief Marks every existing handle of @p raw expired. The world /
 *  entity / player teardown paths call this. */
template <typename T>
void invalidateHandles(const T* raw) {
    Handles<T>::get().invalidate(raw);
}

// ---- inline template bodies ------------------------------------------------

template <typename T>
void pushHandle(lua_State* L, const std::shared_ptr<T>& obj, const char* meta) {
    if (!obj) {
        lua_pushnil(L);
        return;
    }
    auto* box = static_cast<HandleBox<T>*>(lua_newuserdata(L, sizeof(HandleBox<T>)));
    new (box) HandleBox<T>();
    box->obj = obj;
    box->generation = Handles<T>::get().generation(obj.get());
    luaL_getmetatable(L, meta);
    lua_setmetatable(L, -2);
}

template <typename T>
T* checkHandle(lua_State* L, int idx, const char* meta) {
    auto* box = static_cast<HandleBox<T>*>(luaL_testudata(L, idx, meta));
    if (!box)
        luaL_error(L, "bad argument #%d: expected a %s handle", idx, meta);
    const uint64_t now = Handles<T>::get().generation(box->obj.get());
    if (box->generation != now)
        // lua_pushfstring has no "ll" length modifier (the same reason
        // BindingsEvents composes eid strings by hand) — compose the
        // counters as strings or the diagnostic itself would throw.
        luaL_error(L, "stale %s handle: the object was despawned, unloaded or "
                      "the player quit (handle generation %s, live %s)",
                   meta, std::to_string(box->generation).c_str(),
                   std::to_string(now).c_str());
    if (!box->obj)
        luaL_error(L, "stale %s handle: the object is gone", meta);
    return box->obj.get();
}

// -------------------------------------------------------------- callbacks
/** @brief Converts the Lua function at @p idx into a std::function owned
 *  by @p plugin. The returned closure refuses to fire once the plugin
 *  disabled; the registry unrefs on disable, so no reference outlives
 *  the plugin (no dangling refs past its lifetime). */
CS_API std::function<void()> makeCallback(lua_State* L, LuaPlugin* plugin, int idx);

/** @brief Drops every Lua reference @p plugin created. Called from
 *  LuaPlugin's disable path. */
CS_API void clearCallbacks(LuaPlugin* plugin);

// ------------------------------------------------------------ capabilities
/** @brief Registers the generated method tables for one descriptor
 *  class. @p trusted receives every method; @p sandbox only the
 *  Sandbox-capability ones (hidden, not stubbed). Called from the
 *  generated binder. */
CS_API void registerGeneratedTable(lua_State* L, const char* metaName,
                                   const luaL_Reg* trusted, const luaL_Reg* sandbox);

/** @brief The descriptor surface as data for the parity test: one
 *  array of {class, luaName, capability} per class, ending with a null
 *  name. Registered by the generated binder; read by TestLuaSurface. */
struct CS_API MethodInfo {
    const char* luaName;
    int trustedOnly; // 1 = Trusted capability
};
CS_API void registerDescriptorSurface(lua_State* L, const char* className,
                                      const MethodInfo* methods);

/** @brief Registers one descriptor class that is a SINGLETON Lua
 *  global (log/server/scheduler/...): creates the global table when
 *  missing, merges the given rows and records them under
 *  csApiMethods[globalName] for the parity walk. A capability the VM
 *  lacks HIDES the row (the sandbox binder passes nullptr for the
 *  trusted table). */
CS_API void registerGlobalApiTable(lua_State* L, const char* globalName,
                                   const luaL_Reg* trusted, const luaL_Reg* sandbox);

/** @brief Records which Lua table holds class @p className's methods
 *  (the global table name for singleton classes, "cs.<class>" for
 *  handle classes) so the parity test can walk the descriptor
 *  generically: csApiMethodKeys[className] = key. */
CS_API void registerMethodKey(lua_State* L, const char* className, const char* key);

/** @brief HANDLE-class alias: chains the legacy manual metatable's
 *  __index to the generated one (manual entries win, generated fills
 *  the rest), so old name-keyed handles keep every descriptor method.
 *  No-op when either metatable does not exist yet. */
CS_API void linkLegacyAlias(lua_State* L, const char* legacyMeta, const char* genMeta);

/** @brief The generated binder (defined in the generated
 *  CsGeneratedBindings.cpp): merges the descriptor method tables into
 *  the manual metatables per capability and registers the csApi handle
 *  getters + the descriptor surface for the parity test. */
CS_API void bindGenerated(lua_State* L, bool trusted);

} // namespace cursestone::plugin
