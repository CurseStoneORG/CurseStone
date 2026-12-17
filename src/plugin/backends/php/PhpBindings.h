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
// PhpBindings — the cs_* primitives the embedded PHP glue calls. The
// surface mirrors the descriptor one-to-one: every Lua global (log,
// server, player, scheduler, plugin, data, commands, registries, events,
// sounds, effects) and handle class (cs.World/cs.Player/cs.Entity) has
// its PHP counterpart through the CurseStone\* glue classes
// (PhpGlue.h). Bridge bodies live next to the surface they serve, in
// the Bindings*.cpp files; PhpBindings.cpp owns registration and the
// shared zval helpers.
//
// Convention: multi-return Lua values come back as ASSOC arrays with
// named keys ("getPosition(name)" -> ['x'=>..,'y'=>..,'z'=>..]); nil is
// null; false stays false. A stale world/player handle answers
// null/false — never an error (the legacy name-keyed handle semantics).
#pragma once
#include "cursestone/CsExport.h"
#include "plugin/backends/php/PhpEngine.h"
#include <cstdint>
#include <string>
#include <vector>

struct lua_State;
// zend_types.h knows zend_class_entry; the function-entry typedef lives
// in zend_API.h, so it is mirrored here (identical typedefs are legal).
struct _zend_function_entry;
typedef struct _zend_function_entry zend_function_entry;

namespace cursestone {
class Player;
namespace world {
class World;
}
namespace entity {
class Entity;
}
} // namespace cursestone

namespace cursestone::plugin {

class PhpPlugin;

// Arity-only arginfo stubs: types live in the PHP glue signatures, but
// every parameter still gets a row (zero type mask). zend_register_functions
// probes arg_info[num_args] for a variadic declaration, so the rows after
// the info row must be owned by this array — leaving them out made the
// probe read unrelated rodata and crash the registration.
#define CS_AI(name, n)                                                                          \
    ZEND_BEGIN_ARG_INFO_EX(name, 0, 0, n)                                                       \
    CS_AI_ROWS_##n()                                                                            \
    ZEND_END_ARG_INFO()

#define CS_ARG_ROW() ZEND_ARG_INFO(0, arg)
#define CS_AI_ROWS_0()
#define CS_AI_ROWS_1() CS_ARG_ROW() CS_AI_ROWS_0()
#define CS_AI_ROWS_2() CS_ARG_ROW() CS_AI_ROWS_1()
#define CS_AI_ROWS_3() CS_ARG_ROW() CS_AI_ROWS_2()
#define CS_AI_ROWS_4() CS_ARG_ROW() CS_AI_ROWS_3()
#define CS_AI_ROWS_5() CS_ARG_ROW() CS_AI_ROWS_4()
#define CS_AI_ROWS_6() CS_ARG_ROW() CS_AI_ROWS_5()
#define CS_AI_ROWS_7() CS_ARG_ROW() CS_AI_ROWS_6()
#define CS_AI_ROWS_8() CS_ARG_ROW() CS_AI_ROWS_7()

// One registration block per Bindings*.cpp file; PhpBindings::functions()
// assembles the final table from them.
namespace csphpdetail {
void appendCoreFunctions(std::vector<zend_function_entry>& out);
void appendDataFunctions(std::vector<zend_function_entry>& out);
void appendCommandsFunctions(std::vector<zend_function_entry>& out);
void appendEventsFunctions(std::vector<zend_function_entry>& out);
void appendWorldFunctions(std::vector<zend_function_entry>& out);
} // namespace csphpdetail

class CS_API PhpBindings {
  public:
    /** @brief The full cs_* function table (terminated with PHP_FE_END),
     *  assembled once per engine start. The caller owns nothing: the
     *  table is static. */
    static const zend_function_entry* functions();

    /** @brief Stamps the per-engine glue state (events CAUSE constants). */
    static void stampGlueState();

    /** @brief The CurseStone\PluginBase class entry from the glue
     *  (null before stampGlueState/the engine ran). */
    static zend_class_entry* pluginBaseCe();

    /** @brief The CurseStone\Event class entry from the glue. */
    static zend_class_entry* eventCe();

    /** @brief Drops the per-plugin custom-event registrations
     *  (PhpPlugin::disable calls it). */
    static void onPluginDisabled(PhpPlugin* plugin);
};

// ---- helpers shared by the bridge bodies (csphp namespace) ------------
namespace csphp {

/** @brief The plugin whose code is executing; null when no PHP context
 *  is active (the glue never calls cs_* outside plugin code). */
PhpPlugin* plugin();

/** @brief Resolves a world by name; null when not loaded (callers answer
 *  null/false, never an error). */
world::World* resolveWorld(const std::string& name);

/** @brief Case-insensitive exact player lookup (the name-keyed surface's
 *  resolution). */
Player* findPlayerExact(const std::string& name);

/** @brief Block-construction coordinate: any number floors toward -inf;
 *  non-finite or out-of-int32 values throw a Zend argument error. */
int64_t cellCoord(double value);

/** @brief Reads an optional string argument (null -> not present). */
bool argString(const zval* v, std::string& out);

/** @brief Builds zvals. Each takes an UNINITIALIZED zval. */
void setString(zval* z, const std::string& s);
void newArray(zval* z);
void addAssocString(zval* arr, const char* key, const std::string& s);
void addAssocDouble(zval* arr, const char* key, double v);
void addAssocLong(zval* arr, const char* key, int64_t v);
void addAssocBool(zval* arr, const char* key, bool v);
void addAssocZval(zval* arr, const char* key, zval* v);

/** @brief Lua <-> zval for the YAML subset (data.loadYml/saveYml rides
 *  the same internal parser as the Lua backend). The zval side owns the
 *  produced value; the Lua side only pushes and is popped by the caller. */
zval luaToZval(lua_State* L, int idx);
void zvalToLua(const zval* v, lua_State* L);

// ---- plugin-defined custom events (the unknown-name branch of
// events.on / the events.fire dispatch, VM-local like the Lua backend) --
void registerCustomEvent(PhpPlugin* plugin, const std::string& name, zval* callable);
void fireCustomEvent(PhpPlugin* plugin, const std::string& name, zval* data);
void clearCustomEvents(PhpPlugin* plugin);

} // namespace csphp
} // namespace cursestone::plugin
