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
// BindingsData — data and config API for Lua plugins.
//
// Each plugin has its OWN folder: data_pl/<pluginFolder>/ (created
// when the plugin is loaded). This ENTIRE API restricts paths to that
// folder with sanitizeRelPath(): no "..", no absolute paths, no
// backslashes — a plugin CANNOT read or write outside its folder.
//
//   data.folder                  path of the data folder (string)
//   data.read(file)              raw content (binary-safe) or nil+err
//   data.write(file, txt)        writes raw (creates/overwrites); ok|nil+err
//   data.exists(file)            exists?
//   data.delete(file)            deletes (false if it did not exist)
//   data.list()                  names of the folder's entries
//   data.loadYml(file)           parses YAML -> table | nil+err
//   data.saveYml(file, tbl)      table -> YAML (overwrites); ok|nil+err
//   data.loadJson(file)          parses JSON -> table | nil+err
//   data.saveJson(file, tbl)     table -> JSON; ok|nil+err
//
// read/write store binary .dat files (the Lua 5.4 string is binary-
// safe: it may contain \0). loadYml/saveYml/loadJson/saveJson
// store configs and structured data with any extension.
#include "plugin/backends/lua/LuaBindings.h"
#include "plugin/backends/lua/LuaPlugin.h"
#include "plugin/support/PathSafe.h"
#include "plugin/support/MiniYaml.h"
#include "plugin/support/MiniJson.h"
#include <filesystem>
#include <fstream>

namespace cursestone::plugin {

namespace {

namespace fs = std::filesystem;

// Resolves <dataDir>/<rel> safely. Raises a Lua error if the path is
// invalid (absolute, containing "..", a backslash, or empty).
std::string resolveDataPath(lua_State* L, int idx) {
    const char* req = luaL_checkstring(L, idx);
    std::string rel;
    if (!sanitizeRelPath(req, rel)) {
        luaL_error(L, "data: invalid path '%s' (use paths relative to your data folder, no '..')",
                   req);
    }
    return LuaPlugin::from(L)->dataDir() + "/" + rel;
}

bool readWholeFile(const std::string& path, std::string& out, std::string& err) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        err = "could not open '" + path + "'";
        return false;
    }
    out.assign((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (in.bad()) {
        err = "read error on '" + path + "'";
        return false;
    }
    return true;
}

bool writeWholeFile(const std::string& path, const std::string& data, std::string& err) {
    // Subfolders inside data_pl: create the parent path if missing
    // (the path was already sanitized, so it cannot escape dataDir).
    std::error_code ec;
    fs::create_directories(fs::path(path).parent_path(), ec);
    ec.clear();
    std::ofstream outF(path, std::ios::binary | std::ios::trunc);
    if (!outF) {
        err = "could not open for writing '" + path + "'";
        return false;
    }
    outF.write(data.data(), (std::streamsize)data.size());
    if (!outF) {
        err = "write error on '" + path + "'";
        return false;
    }
    return true;
}

// data.read(file) -> content | nil, err
} // namespace

namespace csbridge {

int data_read(lua_State* L) {
    std::string content, err;
    if (!readWholeFile(resolveDataPath(L, 1), content, err)) {
        lua_pushnil(L);
        lua_pushstring(L, err.c_str());
        return 2;
    }
    lua_pushlstring(L, content.data(), content.size());
    return 1;
}

// data.write(file, content) -> true | nil, err
int data_write(lua_State* L) {
    size_t len = 0;
    const char* data = luaL_checklstring(L, 2, &len);
    std::string err;
    if (!writeWholeFile(resolveDataPath(L, 1), std::string(data, len), err)) {
        lua_pushnil(L);
        lua_pushstring(L, err.c_str());
        return 2;
    }
    lua_pushboolean(L, 1);
    return 1;
}

// data.exists(file) -> bool
int data_exists(lua_State* L) {
    std::error_code ec;
    lua_pushboolean(L, fs::exists(resolveDataPath(L, 1), ec) ? 1 : 0);
    return 1;
}

// data.delete(file) -> bool (false if it did not exist or failed)
int data_delete(lua_State* L) {
    std::error_code ec;
    bool ok = fs::remove(resolveDataPath(L, 1), ec);
    lua_pushboolean(L, (ok && !ec) ? 1 : 0);
    return 1;
}

// data.list() -> { names... } (files and subfolders, flat)
int data_list(lua_State* L) {
    std::string dir = LuaPlugin::from(L)->dataDir();
    lua_createtable(L, 0, 0);
    int i = 1;
    std::error_code ec;
    fs::directory_iterator it(dir, ec);
    if (!ec) {
        for (const auto& e : it) {
            lua_pushstring(L, e.path().filename().string().c_str());
            lua_rawseti(L, -2, i++);
        }
    }
    return 1;
}

// data.loadYml(file) -> value | nil, err
int data_loadYml(lua_State* L) {
    std::string content, err;
    if (!readWholeFile(resolveDataPath(L, 1), content, err)) {
        lua_pushnil(L);
        lua_pushstring(L, err.c_str());
        return 2;
    }
    if (!yaml::parseToLua(L, content, err)) {
        lua_pushnil(L);
        lua_pushstring(L, err.c_str());
        return 2;
    }
    return 1;
}

// data.saveYml(file, value) -> true | nil, err
// (accepts a nested table or a root scalar; non-string keys error out)
int data_saveYml(lua_State* L) {
    resolveDataPath(L, 1); // validate the path first
    std::string text, err;
    if (!yaml::fromLua(L, 2, text, err)) {
        lua_pushnil(L);
        lua_pushstring(L, err.c_str());
        return 2;
    }
    if (!writeWholeFile(resolveDataPath(L, 1), text, err)) {
        lua_pushnil(L);
        lua_pushstring(L, err.c_str());
        return 2;
    }
    lua_pushboolean(L, 1);
    return 1;
}

// data.loadJson(file) -> value | nil, err
int data_loadJson(lua_State* L) {
    std::string content, err;
    if (!readWholeFile(resolveDataPath(L, 1), content, err)) {
        lua_pushnil(L);
        lua_pushstring(L, err.c_str());
        return 2;
    }
    if (!json::parseToLua(L, content, err)) {
        lua_pushnil(L);
        lua_pushstring(L, err.c_str());
        return 2;
    }
    return 1;
}

// data.saveJson(file, table) -> true | nil, err
int data_saveJson(lua_State* L) {
    resolveDataPath(L, 1); // validate the path first
    std::string text, err;
    if (!json::fromLua(L, 2, text, err)) {
        lua_pushnil(L);
        lua_pushstring(L, err.c_str());
        return 2;
    }
    if (!writeWholeFile(resolveDataPath(L, 1), text, err)) {
        lua_pushnil(L);
        lua_pushstring(L, err.c_str());
        return 2;
    }
    lua_pushboolean(L, 1);
    return 1;
}

} // namespace csbridge

void bindData(lua_State* L) {
    // G4: data.* is descriptor-created (DataApi bridges); nothing to
    // register by hand here anymore.
    (void)L;
}

} // namespace cursestone::plugin
