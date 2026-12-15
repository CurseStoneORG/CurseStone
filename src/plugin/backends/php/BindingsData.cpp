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
// PHP bindings: the data API. Everything resolves inside the plugin's
// own data_pl/<plugin>/ folder (PathSafe rules, exactly like the Lua
// surface): raw bytes through read/write/exists/delete/list, structured
// data through loadYml/saveYml (the shared internal YAML parser).
// loadJson/saveJson live in the glue over json_decode/json_encode — the
// engine always carries the JSON extension.
#include "plugin/backends/php/PhpBindings.h"
#include "plugin/backends/php/PhpPlugin.h"
#include "plugin/support/MiniYaml.h"
#include "plugin/support/PathSafe.h"
#include "plugin/backends/php/PhpEngine.h"
#include <Zend/zend_API.h>
#include <Zend/zend_exceptions.h>
#include <filesystem>
#include <fstream>
#include <lua.hpp>

namespace cursestone::plugin {
namespace csphpdetail {

namespace {

namespace fs = std::filesystem;

#define CS_ARGINFO_BLOCK \
    CS_AI(ai0, 0) \
    CS_AI(ai1, 1) \
    CS_AI(ai2, 2)

CS_ARGINFO_BLOCK

PhpPlugin* needPlugin() {
    PhpPlugin* pl = csphp::plugin();
    if (!pl) {
        zend_throw_error(nullptr, "cs_* API called without an active PHP plugin context");
        return nullptr;
    }
    return pl;
}

// Validates the caller's relative path and joins it onto the plugin's
// data folder.
std::string resolveDataPath(const std::string& rel) {
    PhpPlugin* pl = needPlugin();
    if (!pl)
        return {};
    std::string relSan;
    if (!sanitizeRelPath(rel, relSan)) {
        zend_argument_value_error(
            1, "invalid path (use paths relative to your data folder, no '..')");
        return {};
    }
    return pl->dataDir() + "/" + relSan;
}

bool readWholeFile(const std::string& path, std::string& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return false;
    out.assign((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return in.good() || in.eof();
}

bool writeWholeFile(const std::string& path, const std::string& data) {
    std::error_code ec;
    fs::create_directories(fs::path(path).parent_path(), ec);
    ec.clear();
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out)
        return false;
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
    return out.good();
}

} // namespace

static PHP_FUNCTION(cs_data_read) {
    char* rel = nullptr;
    size_t len = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(rel, len)
    ZEND_PARSE_PARAMETERS_END();
    const std::string path = resolveDataPath(std::string(rel, len));
    if (EG(exception))
        RETURN_THROWS();
    std::string content;
    if (!readWholeFile(path, content)) {
        ZVAL_NULL(return_value);
        return;
    }
    ZVAL_STRINGL(return_value, content.data(), content.size());
}

static PHP_FUNCTION(cs_data_write) {
    char* rel = nullptr;
    size_t len = 0;
    char* data = nullptr;
    size_t dlen = 0;
    ZEND_PARSE_PARAMETERS_START(2, 2)
    Z_PARAM_STRING(rel, len)
    Z_PARAM_STRING(data, dlen)
    ZEND_PARSE_PARAMETERS_END();
    const std::string path = resolveDataPath(std::string(rel, len));
    if (EG(exception))
        RETURN_THROWS();
    ZVAL_BOOL(return_value,
              writeWholeFile(path, std::string(data, dlen)) ? 1 : 0);
}

static PHP_FUNCTION(cs_data_exists) {
    char* rel = nullptr;
    size_t len = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(rel, len)
    ZEND_PARSE_PARAMETERS_END();
    const std::string path = resolveDataPath(std::string(rel, len));
    if (EG(exception))
        RETURN_THROWS();
    std::error_code ec;
    ZVAL_BOOL(return_value, fs::exists(path, ec) ? 1 : 0);
}

static PHP_FUNCTION(cs_data_delete) {
    char* rel = nullptr;
    size_t len = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(rel, len)
    ZEND_PARSE_PARAMETERS_END();
    const std::string path = resolveDataPath(std::string(rel, len));
    if (EG(exception))
        RETURN_THROWS();
    std::error_code ec;
    const bool ok = fs::remove(path, ec);
    ZVAL_BOOL(return_value, ok && !ec ? 1 : 0);
}

static PHP_FUNCTION(cs_data_list) {
    ZEND_PARSE_PARAMETERS_NONE();
    PhpPlugin* pl = needPlugin();
    if (!pl)
        RETURN_THROWS();
    array_init(return_value);
    std::error_code ec;
    fs::directory_iterator it(pl->dataDir(), ec);
    if (!ec) {
        for (const auto& e : it)
            add_next_index_string(return_value,
                                  const_cast<char*>(e.path().filename().string().c_str()));
    }
}

static PHP_FUNCTION(cs_data_loadYml) {
    char* rel = nullptr;
    size_t len = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(rel, len)
    ZEND_PARSE_PARAMETERS_END();
    const std::string path = resolveDataPath(std::string(rel, len));
    if (EG(exception))
        RETURN_THROWS();
    std::string content;
    if (!readWholeFile(path, content)) {
        ZVAL_NULL(return_value);
        return;
    }
    lua_State* L = luaL_newstate();
    if (!L) {
        ZVAL_NULL(return_value);
        return;
    }
    std::string err;
    if (!yaml::parseToLua(L, content, err)) {
        lua_close(L);
        ZVAL_NULL(return_value);
        return;
    }
    *return_value = csphp::luaToZval(L, -1);
    lua_pop(L, lua_gettop(L));
    lua_close(L);
}

static PHP_FUNCTION(cs_data_saveYml) {
    char* rel = nullptr;
    size_t len = 0;
    zval* value = nullptr;
    ZEND_PARSE_PARAMETERS_START(2, 2)
    Z_PARAM_STRING(rel, len)
    Z_PARAM_ZVAL(value)
    ZEND_PARSE_PARAMETERS_END();
    const std::string path = resolveDataPath(std::string(rel, len));
    if (EG(exception))
        RETURN_THROWS();
    lua_State* L = luaL_newstate();
    if (!L) {
        ZVAL_NULL(return_value);
        return;
    }
    csphp::zvalToLua(value, L);
    std::string text, err;
    const bool ok = yaml::fromLua(L, -1, text, err) && writeWholeFile(path, text);
    lua_pop(L, lua_gettop(L));
    lua_close(L);
    if (!ok) {
        ZVAL_NULL(return_value);
        return;
    }
    ZVAL_BOOL(return_value, 1);
}

void appendDataFunctions(std::vector<zend_function_entry>& out) {
    out.insert(out.end(), {
        zend_function_entry{"cs_data_read", ZEND_FN(cs_data_read), ai1, 1, 0},
        zend_function_entry{"cs_data_write", ZEND_FN(cs_data_write), ai2, 2, 0},
        zend_function_entry{"cs_data_exists", ZEND_FN(cs_data_exists), ai1, 1, 0},
        zend_function_entry{"cs_data_delete", ZEND_FN(cs_data_delete), ai1, 1, 0},
        zend_function_entry{"cs_data_list", ZEND_FN(cs_data_list), ai0, 0, 0},
        zend_function_entry{"cs_data_loadYml", ZEND_FN(cs_data_loadYml), ai1, 1, 0},
        zend_function_entry{"cs_data_saveYml", ZEND_FN(cs_data_saveYml), ai2, 2, 0},
    });
}

} // namespace csphpdetail
} // namespace cursestone::plugin
