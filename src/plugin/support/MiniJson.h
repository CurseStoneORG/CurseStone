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
// MiniJson — JSON parser and serializer over lua_State.
//
// Used by the data.loadJson / data.saveJson API (plugin configs and
// structured data in data_pl/<plugin>/*.json).
//
// Like MiniYaml, the result is pushed DIRECTLY as Lua values:
//   object  -> table {key=value}
//   array   -> table {1=n, 2=m, ...}
//   string  -> string
//   number  -> integer when it has no fractional part, number otherwise
//   true/false/null -> boolean / nil
//
// Supports the FULL standard: \uXXXX escapes with surrogate pairs -> UTF-8.
#pragma once
#include <lua.hpp>
#include <string>

namespace cursestone::plugin::json {

// Parses `text` and pushes ONE value. Returns false and fills `err` if the JSON
// is invalid (with an approximate offset).
bool parseToLua(lua_State* L, const std::string& text, std::string& err);

// Serializes the value at `idx` to JSON. Tables with an array part
// (consecutive 1..n) come out as arrays; everything else as objects.
// Returns false and fills `err` on non-serializable values.
bool fromLua(lua_State* L, int idx, std::string& out, std::string& err);

} // namespace cursestone::plugin::json
