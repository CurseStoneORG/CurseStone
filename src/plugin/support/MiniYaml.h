/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
| |   | | | | '__/ __|/ _ \`--. \ __/ _ \| '_ \ / _ \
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
// MiniYaml — YAML (subset) parser and serializer over lua_State.
//
// Used for TWO things:
//   1. Reading each plugin's plugin.yml manifest.
//   2. The data.loadYml / data.saveYml API (plugin configs).
//
// The result is pushed DIRECTLY as Lua values (nested tables,
// strings, numbers, booleans, nil): no intermediate types.
//
// SUPPORTED SUBSET (documented in PLUGINS.md):
//
//   # comment
//   api: "1.0.0"            # quoted string
//   name: Hello             # bare string
//   enabled: true           # boolean
//   max: 10                 # integer
//   ratio: 0.5              # float
//   empty: null             # null / ~ -> nil (the key is omitted in Lua)
//   list:                   # list of scalars
//     - one
//     - "two: with a colon"
//   map:                    # nested map via indentation (2+ spaces)
//     sub: value
//   items:                  # list of maps:
//     - name: a             #   first key attached to the "-"
//       extra: 1            #   following keys aligned
//
//   {} -> empty table, [] -> empty list
//
// NOT supported: anchors (&/*), multi-line (| >), full nested flow,
// indentation tabs (clear error).
#pragma once
#include <lua.hpp>
#include <string>

namespace cursestone::plugin::yaml {

// Parses `text` and pushes ONE value (usually a table) onto L's stack.
// Returns false and fills `err` on a syntax error.
bool parseToLua(lua_State* L, const std::string& text, std::string& err);

// Serializes the table at `idx` to YAML text. Also accepts scalars at
// the root (single-value document). Returns false and fills `err` when
// the value is not serializable (weird mixed table, functions, etc.).
bool fromLua(lua_State* L, int idx, std::string& out, std::string& err);

} // namespace cursestone::plugin::yaml
