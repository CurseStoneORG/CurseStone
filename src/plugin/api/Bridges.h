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
//     values they return (docs/THREADING.md: main thread only).
#pragma once
#include <lua.hpp>

namespace cursestone::plugin {
namespace csbridge {

// ---- Log (global `log`) ------------------------------------------------
int log_info(lua_State* L);
int log_warn(lua_State* L);
int log_error(lua_State* L);

} // namespace csbridge
} // namespace cursestone::plugin
