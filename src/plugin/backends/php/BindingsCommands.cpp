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
// PHP bindings: the command API. commands.register() stores the callable
// in the plugin's callback store and hands the slot to a PhpCommand
// (console-thread safety: the body runs next tick on the main thread).
// The permission/override option set mirrors the Lua surface.
#include "plugin/backends/php/PhpBindings.h"
#include "plugin/backends/php/PhpCommand.h"
#include "plugin/backends/php/PhpPlugin.h"
#include "plugin/backends/lua/LuaBindings.h" // pluginLogText
#include "command/SimpleCommandMap.h"
#include "Server.h"
#include "Player.h"
#include "utils/MainLogger.hpp"
#include "utils/Utils.hpp"
#include "plugin/backends/php/PhpEngine.h"
#include <Zend/zend_API.h>
#include <Zend/zend_exceptions.h>
#include <string>

namespace cursestone::plugin {
namespace csphpdetail {

namespace {

#define CS_ARGINFO_BLOCK \
    CS_AI(ai0, 0) \
    CS_AI(ai1, 1) \
    CS_AI(ai2, 2) \
    CS_AI(ai3, 3)

CS_ARGINFO_BLOCK

PhpPlugin* needPlugin() {
    PhpPlugin* pl = csphp::plugin();
    if (!pl) {
        zend_throw_error(nullptr, "cs_* API called without an active PHP plugin context");
        return nullptr;
    }
    return pl;
}

} // namespace

static PHP_FUNCTION(cs_commands_register) {
    char* name = nullptr;
    size_t len = 0;
    zval* opts = nullptr;
    zval* callable = nullptr;
    ZEND_PARSE_PARAMETERS_START(3, 3)
    Z_PARAM_STRING(name, len)
    Z_PARAM_ARRAY(opts)
    Z_PARAM_OBJECT(callable)
    ZEND_PARSE_PARAMETERS_END();
    PhpPlugin* pl = needPlugin();
    if (!pl)
        RETURN_THROWS();
    const std::string loweredName = cursestone::utils::toLower(std::string(name, len));

    std::string description, usage, node;
    PhpCommand::PermMode mode = PhpCommand::PermMode::PUBLIC;
    bool overrideCmd = false;
    {
        zval* v = zend_hash_str_find(Z_ARRVAL_P(opts), "description", 11);
        if (v && Z_TYPE_P(v) == IS_STRING)
            description.assign(Z_STRVAL_P(v), Z_STRLEN_P(v));
        v = zend_hash_str_find(Z_ARRVAL_P(opts), "usage", 5);
        if (v && Z_TYPE_P(v) == IS_STRING)
            usage.assign(Z_STRVAL_P(v), Z_STRLEN_P(v));
        v = zend_hash_str_find(Z_ARRVAL_P(opts), "override", 8);
        if (v && (Z_TYPE_P(v) == IS_TRUE))
            overrideCmd = true;
        v = zend_hash_str_find(Z_ARRVAL_P(opts), "permission", 10);
        if (v && Z_TYPE_P(v) == IS_STRING) {
            std::string p(Z_STRVAL_P(v), Z_STRLEN_P(v));
            const std::string lower = cursestone::utils::toLower(p);
            if (lower == "op" || lower == "admin") {
                mode = PhpCommand::PermMode::OP;
            } else if (lower != "default" && lower != "all" && lower != "public" &&
                       lower != "everyone" && lower != "todos") {
                mode = PhpCommand::PermMode::NODE;
                node = p;
            }
        }
    }

    // The callback slot is added first (PhpCommand carries the index); a
    // rejected registration leaves the dead slot behind — harmless, the
    // plugin's disable() drops every slot anyway.
    pl->addCallback(callable);
    const size_t slot = pl->callbacksSize() - 1;

    auto cmd = std::make_unique<PhpCommand>(pl, slot, loweredName, description, usage, mode, node);
    bool ok = false;
    if (overrideCmd) {
        auto* map = Server::getInstance().getCommandMap();
        Command* displaced = map->getCommand(loweredName);
        ok = map->overrideCommand(std::move(cmd));
        if (ok && displaced)
            utils::MainLogger::get().info("[" + pl->name() + "] overrode command /" + loweredName +
                                          " (original cancelled, restored on plugin unload)");
    } else {
        ok = Server::getInstance().getCommandMap()->registerCommand(std::move(cmd));
    }
    if (!ok) {
        utils::MainLogger::get().warn("[" + pl->name() + "] command '" + loweredName +
                                      "' already exists");
        ZVAL_BOOL(return_value, 0);
        return;
    }
    ZVAL_BOOL(return_value, 1);
}

static PHP_FUNCTION(cs_commands_registerAlias) {
    char* alias = nullptr;
    size_t alen = 0;
    char* target = nullptr;
    size_t tlen = 0;
    ZEND_PARSE_PARAMETERS_START(2, 2)
    Z_PARAM_STRING(alias, alen)
    Z_PARAM_STRING(target, tlen)
    ZEND_PARSE_PARAMETERS_END();
    PhpPlugin* pl = needPlugin();
    if (!pl)
        RETURN_THROWS();
    const std::string a(alias, alen);
    const std::string t(target, tlen);
    const bool ok = Server::getInstance().getCommandMap()->registerAlias(a, t, pl);
    if (ok) {
        const std::string lowered = cursestone::utils::toLower(t);
        const std::string tName = lowered.substr(0, lowered.find(' '));
        if (!Server::getInstance().getCommandMap()->getCommand(tName))
            utils::MainLogger::get().warn("[" + pl->name() + "] alias '/" + a + "' -> '/" +
                                          tName + "' (target not registered yet)");
    } else {
        utils::MainLogger::get().warn("[" + pl->name() + "] alias '/" + a +
                                      "' rejected (name taken, empty, or self-targeted)");
    }
    ZVAL_BOOL(return_value, ok ? 1 : 0);
}

static PHP_FUNCTION(cs_commands_unregisterAlias) {
    char* alias = nullptr;
    size_t alen = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(alias, alen)
    ZEND_PARSE_PARAMETERS_END();
    PhpPlugin* pl = needPlugin();
    if (!pl)
        RETURN_THROWS();
    ZVAL_BOOL(return_value,
              Server::getInstance().getCommandMap()->unregisterAlias(std::string(alias, alen), pl)
                  ? 1
                  : 0);
}

static PHP_FUNCTION(cs_commands_reply) {
    zval* sender = nullptr;
    char* msg = nullptr;
    size_t len = 0;
    ZEND_PARSE_PARAMETERS_START(2, 2)
    Z_PARAM_ARRAY(sender)
    Z_PARAM_STRING(msg, len)
    ZEND_PARSE_PARAMETERS_END();
    zval* isConsole = zend_hash_str_find(Z_ARRVAL_P(sender), "isConsole", 9);
    if (isConsole && Z_TYPE_P(isConsole) == IS_TRUE) {
        utils::MainLogger::get().info(std::string(msg, len));
        return;
    }
    zval* name = zend_hash_str_find(Z_ARRVAL_P(sender), "name", 4);
    if (name && Z_TYPE_P(name) == IS_STRING) {
        Player* p = Server::getInstance().getPlayerExact(std::string(Z_STRVAL_P(name), Z_STRLEN_P(name)));
        if (p)
            p->sendMessage(std::string(msg, len));
    }
}

void appendCommandsFunctions(std::vector<zend_function_entry>& out) {
    out.insert(out.end(), {
        zend_function_entry{"cs_commands_register", ZEND_FN(cs_commands_register), ai3, 3, 0},
        zend_function_entry{"cs_commands_registerAlias", ZEND_FN(cs_commands_registerAlias), ai2, 2, 0},
        zend_function_entry{"cs_commands_unregisterAlias", ZEND_FN(cs_commands_unregisterAlias), ai1, 1, 0},
        zend_function_entry{"cs_commands_reply", ZEND_FN(cs_commands_reply), ai2, 2, 0},
    });
}

} // namespace csphpdetail
} // namespace cursestone::plugin
