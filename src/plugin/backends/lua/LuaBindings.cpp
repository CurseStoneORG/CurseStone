/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
| |   | | | | '__/ __|/ _ \`--. \ __/ _ \| '_ \ / _ \
| \__/\ |_| | |  \__ \  __/\__/ / || (_) | | | |  __/
 \____/\__,_|_|  |___/\___\____/ \__\___/|_| |_|\___|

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
// LuaBindings — implementation of the API registration.
// registerApi() is flame from LuaPlugin::load() justo after abrir
// the allowed standard libraries and before running main.lua,
// modo that the script already finds everything the entorno montado.
#include "plugin/backends/lua/LuaBindings.h"
#include "plugin/backends/lua/LuaPlugin.h"
#include "plugin/api/BindRuntime.h"
#include <cstdio>
#include <cstdlib>

namespace cursestone::plugin {

// ---- shared plugin log prefixing ----
// Prepends "[Name] " UNLESS the message already carries it (plugins that
// write their own tag would otherwise render "[Coords] [Coords] ...").
// Comparison is case-insensitive; both sides ASCII-only so locale settings
// never change the decision.
static bool iascii_starts_with(const std::string& msg, const std::string& prefix) {
    if (msg.size() < prefix.size())
        return false;
    auto lower = [](char c) {
        return (char)((c >= 'A' && c <= 'Z') ? c - 'A' + 'a' : c);
    };
    for (size_t i = 0; i < prefix.size(); ++i)
        if (lower(msg[i]) != lower(prefix[i]))
            return false;
    return true;
}

std::string pluginLogText(const std::string& pluginName, const std::string& msg) {
    const std::string tag = "[" + pluginName + "]";
    if (pluginName.empty() || iascii_starts_with(msg, tag))
        return msg;
    return tag + " " + msg;
}

// ---- Compatibilidad of versions of API ("X.and.Z") ----
// Reglas:
//   - invalid format (not 3 numbers)               -> incompatible.
//   - Major different                                  -> incompatible (breaks).
//   - minor of the server < minor of the plugin           -> incompatible
//     (the plugin needs a API more new that this).
//   - rest (minor mayor or igual, patch any)   -> compatible.
// `exact` remains true only if matches exactly (for warn with warn).
static bool parseSemver(const std::string& s, int out[3]) {
    int vals[3] = {0, 0, 0};
    int idx = 0, n = 0;
    for (char c : s) {
        if (c == '.') {
            if (n == 0)
                return false; // ".x" or ".."
            if (++idx > 2)
                return false; // more of 3 componentes
            n = 0;
            continue;
        }
        if (c < '0' || c > '9')
            return false;
        vals[idx] = vals[idx] * 10 + (c - '0');
        ++n;
    }
    if (n == 0)
        return false; // termina in "." or empty
    out[0] = vals[0];
    out[1] = vals[1];
    out[2] = vals[2];
    return true;
}

bool apiCompatible(const std::string& pluginApi, bool* exact) {
    if (exact)
        *exact = false;
    int pl[3] = {0, 0, 0}, sv[3] = {0, 0, 0};
    if (!parseSemver(pluginApi, pl))
        return false;
    if (!parseSemver(CURSESTONE_API, sv))
        return false;
    if (pl[0] != sv[0])
        return false; // major different: breaks
    if (pl[1] > sv[1])
        return false; // plugin requires minor more new
    if (exact)
        *exact = (pl[0] == sv[0] && pl[1] == sv[1] && pl[2] == sv[2]);
    return true;
}

void registerApi(lua_State* L, LuaPlugin* pl) {
    bindCore(L);     // log, server, player, scheduler + tabla plugin
    bindWorld(L);    // server.worlds/getWorld/loadWorld/defaultWorld + object world
    bindData(L);     // data.read/write/exists/delete/list + loadYml/saveYml/loadJson/saveJson
    bindCommands(L); // commands.register / commands.reply
    bindEvents(L);   // events.on / events.fire
    bindRegistries(L); // registries.registerEntity/registerItem/registerEffect
    // F11: the descriptor-generated surface (handle classes + the
    // migrated singleton globals, capability split by trusted). Runs
    // LAST: it merges into the metatables the manual binders just
    // created and creates the global tables it owns.
    bindGenerated(L, pl ? pl->isTrusted() : false);
    // G2: the per-plugin `plugin` metadata fields ride the descriptor-
    // created table (the fields are state, not methods, so they stay
    // hand-stamped).
    bindPluginFields(L);
}

} // namespace cursestone::plugin
