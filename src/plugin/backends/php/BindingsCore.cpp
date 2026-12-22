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
// PHP bindings: log, server, the name-keyed player API, the scheduler
// and the plugin block (metadata, include path, resources). The bodies
// mirror the Lua bridge bodies one to one; the value model differs
// (multi-returns become assoc arrays, nil becomes null).
#include "plugin/backends/php/PhpBindings.h"
#include "plugin/backends/php/PhpPlugin.h"
#include "plugin/backends/php/PhpRuntime.h"
#include "plugin/backends/lua/LuaBindings.h" // pluginLogText()
#include "plugin/support/PathSafe.h"
#include "inventory/PlayerInventory.h"
#include "item/ItemDurability.h"
#include "item/ItemNbt.h"
#include "network/protocol/MovePlayerPacket.h"
#include "network/protocol/SetEntityMotionPacket.h"
#include "plugin/PluginManager.h"
#include "scheduler/CallbackTask.h"
#include "scheduler/ServerScheduler.h"
#include "Server.h"
#include "Player.h"
#include "cursestone/Effects.h"
#include "command/ConsoleCommandSender.h"
#include "command/SimpleCommandMap.h"
#include "world/World.h"
#include "plugin/backends/php/PhpEngine.h"
#include <Zend/zend_API.h>
#include <Zend/zend_exceptions.h>
#include <filesystem>
#include <fstream>
#include <memory>

namespace cursestone::plugin {
namespace csphpdetail {

namespace {

using cursestone::Player;
using cursestone::Server;
using cursestone::plugin::csphp::plugin;

// The plugin context; cs_* calls outside plugin code are a glue bug.
PhpPlugin* needPlugin() {
    PhpPlugin* pl = plugin();
    if (!pl) {
        zend_throw_error(nullptr, "cs_* API called without an active PHP plugin context");
        return nullptr;
    }
    return pl;
}

// Shared arginfo stubs: arity only (types live in the PHP glue
// signatures); every cs_* entry references the row for its ZPP minimum.
#define CS_ARGINFO_BLOCK \
    CS_AI(ai0, 0) \
    CS_AI(ai1, 1) \
    CS_AI(ai2, 2) \
    CS_AI(ai3, 3) \
    CS_AI(ai4, 4) \
    CS_AI(ai5, 5) \
    CS_AI(ai6, 6) \
    CS_AI(ai7, 7) \
    CS_AI(ai8, 8)

CS_ARGINFO_BLOCK

} // namespace

// ---- log ---------------------------------------------------------------

static PHP_FUNCTION(cs_log_info) {
    char* msg = nullptr;
    size_t len = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(msg, len)
    ZEND_PARSE_PARAMETERS_END();
    PhpPlugin* pl = needPlugin();
    if (!pl)
        RETURN_THROWS();
    utils::MainLogger::get().info(
        pluginLogText(pl->name(), std::string(msg, len)));
}

static PHP_FUNCTION(cs_log_warn) {
    char* msg = nullptr;
    size_t len = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(msg, len)
    ZEND_PARSE_PARAMETERS_END();
    PhpPlugin* pl = needPlugin();
    if (!pl)
        RETURN_THROWS();
    utils::MainLogger::get().warn(
        pluginLogText(pl->name(), std::string(msg, len)));
}

static PHP_FUNCTION(cs_log_error) {
    char* msg = nullptr;
    size_t len = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(msg, len)
    ZEND_PARSE_PARAMETERS_END();
    PhpPlugin* pl = needPlugin();
    if (!pl)
        RETURN_THROWS();
    utils::MainLogger::get().error(
        pluginLogText(pl->name(), std::string(msg, len)));
}

// ---- server ------------------------------------------------------------

static PHP_FUNCTION(cs_server_broadcast) {
    char* msg = nullptr;
    size_t len = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(msg, len)
    ZEND_PARSE_PARAMETERS_END();
    Server::getInstance().broadcastMessage(std::string(msg, len));
}

static PHP_FUNCTION(cs_server_players) {
    ZEND_PARSE_PARAMETERS_NONE();
    auto list = Server::getInstance().playersSnapshot();
    array_init(return_value);
    for (const auto& p : list)
        add_next_index_string(return_value, const_cast<char*>(p->getName().c_str()));
}

static PHP_FUNCTION(cs_server_getplayer) {
    char* name = nullptr;
    size_t len = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(name, len)
    ZEND_PARSE_PARAMETERS_END();
    Player* p = Server::getInstance().getPlayerExact(std::string(name, len));
    if (!p) {
        ZVAL_NULL(return_value);
        return;
    }
    ZVAL_STRING(return_value, const_cast<char*>(p->getName().c_str()));
}

static PHP_FUNCTION(cs_server_worlds) {
    ZEND_PARSE_PARAMETERS_NONE();
    array_init(return_value);
    for (world::World* w : Server::getInstance().getWorlds())
        add_next_index_string(return_value, const_cast<char*>(w->name().c_str()));
}

static PHP_FUNCTION(cs_server_getworld) {
    char* name = nullptr;
    size_t len = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(name, len)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = Server::getInstance().getWorldByName(std::string(name, len));
    if (!w) {
        ZVAL_NULL(return_value);
        return;
    }
    ZVAL_STRING(return_value, const_cast<char*>(w->name().c_str()));
}

static PHP_FUNCTION(cs_server_defaultworld) {
    ZEND_PARSE_PARAMETERS_NONE();
    world::World* w = Server::getInstance().getDefaultWorld();
    if (!w) {
        ZVAL_NULL(return_value);
        return;
    }
    ZVAL_STRING(return_value, const_cast<char*>(w->name().c_str()));
}

static PHP_FUNCTION(cs_server_loadworld) {
    char* name = nullptr;
    size_t len = 0;
    char* gen = nullptr;
    size_t genLen = 0;
    zend_long seed = 0;
    ZEND_PARSE_PARAMETERS_START(1, 3)
    Z_PARAM_STRING(name, len)
    Z_PARAM_OPTIONAL
    Z_PARAM_STRING(gen, genLen)
    Z_PARAM_LONG(seed)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = Server::getInstance().loadWorld(
        std::string(name, len), gen ? std::string(gen, genLen) : "normal", (int64_t)seed);
    if (!w) {
        ZVAL_NULL(return_value);
        return;
    }
    ZVAL_STRING(return_value, const_cast<char*>(w->name().c_str()));
}

static PHP_FUNCTION(cs_server_unloadworld) {
    char* name = nullptr;
    size_t len = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(name, len)
    ZEND_PARSE_PARAMETERS_END();
    ZVAL_BOOL(return_value,
              Server::getInstance().unloadWorld(std::string(name, len)) ? 1 : 0);
}

static PHP_FUNCTION(cs_server_isworldloaded) {
    char* name = nullptr;
    size_t len = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(name, len)
    ZEND_PARSE_PARAMETERS_END();
    ZVAL_BOOL(return_value,
              Server::getInstance().getWorldByName(std::string(name, len)) != nullptr ? 1 : 0);
}

static PHP_FUNCTION(cs_server_ip) {
    ZEND_PARSE_PARAMETERS_NONE();
    ZVAL_STRING(return_value, const_cast<char*>(Server::getInstance().ip().c_str()));
}

static PHP_FUNCTION(cs_server_port) {
    ZEND_PARSE_PARAMETERS_NONE();
    ZVAL_LONG(return_value, Server::getInstance().port());
}

static PHP_FUNCTION(cs_server_motd) {
    ZEND_PARSE_PARAMETERS_NONE();
    ZVAL_STRING(return_value, const_cast<char*>(Server::getInstance().getMotd().c_str()));
}

static PHP_FUNCTION(cs_server_maxplayers) {
    ZEND_PARSE_PARAMETERS_NONE();
    ZVAL_LONG(return_value, Server::getInstance().maxPlayers());
}

static PHP_FUNCTION(cs_server_tps) {
    ZEND_PARSE_PARAMETERS_NONE();
    ZVAL_LONG(return_value, Server::getInstance().getTPS());
}

static PHP_FUNCTION(cs_server_mspt) {
    ZEND_PARSE_PARAMETERS_NONE();
    ZVAL_DOUBLE(return_value, Server::getInstance().getMSPT());
}

static PHP_FUNCTION(cs_server_currenttick) {
    ZEND_PARSE_PARAMETERS_NONE();
    ZVAL_LONG(return_value, static_cast<zend_long>(Server::getInstance().getCurrentTick()));
}

static PHP_FUNCTION(cs_server_dispatch) {
    char* line = nullptr;
    size_t len = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(line, len)
    ZEND_PARSE_PARAMETERS_END();
    std::string cmd(line, len);
    if (cmd.empty()) {
        ZVAL_BOOL(return_value, 0);
        return;
    }
    cursestone::ConsoleCommandSender sender;
    cursestone::CommandMap* map = Server::getInstance().getCommandMap();
    ZVAL_BOOL(return_value, map && map->dispatch(&sender, cmd) ? 1 : 0);
}

static PHP_FUNCTION(cs_server_broadcasttip) {
    char* msg = nullptr;
    size_t len = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(msg, len)
    ZEND_PARSE_PARAMETERS_END();
    for (const auto& p : Server::getInstance().playersSnapshot())
        p->sendTip(std::string(msg, len));
}

static PHP_FUNCTION(cs_server_broadcastpopup) {
    char* msg = nullptr;
    size_t len = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(msg, len)
    ZEND_PARSE_PARAMETERS_END();
    for (const auto& p : Server::getInstance().playersSnapshot())
        p->sendPopup(std::string(msg, len));
}

static PHP_FUNCTION(cs_server_shutdown) {
    ZEND_PARSE_PARAMETERS_NONE();
    Server::getInstance().shutdown();
}

static PHP_FUNCTION(cs_server_getdifficulty) {
    ZEND_PARSE_PARAMETERS_NONE();
    ZVAL_LONG(return_value, Server::getInstance().difficulty());
}

static PHP_FUNCTION(cs_server_setdifficulty) {
    zend_long diff = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_LONG(diff)
    ZEND_PARSE_PARAMETERS_END();
    Server::getInstance().setDifficulty(static_cast<int>(diff));
}

static PHP_FUNCTION(cs_server_getdefaultgamemode) {
    ZEND_PARSE_PARAMETERS_NONE();
    ZVAL_LONG(return_value, Server::getInstance().gamemode());
}

static PHP_FUNCTION(cs_server_plugins) {
    ZEND_PARSE_PARAMETERS_NONE();
    auto list = PluginManager::get().list();
    array_init(return_value);
    for (const auto& info : list) {
        zval row;
        array_init(&row);
        csphp::addAssocString(&row, "name", info.name);
        csphp::addAssocString(&row, "author", info.author);
        csphp::addAssocString(&row, "version", info.version);
        csphp::addAssocString(&row, "kind", info.kind);
        csphp::addAssocBool(&row, "enabled", info.enabled);
        // The list takes the row's reference; no dtor here.
        add_next_index_zval(return_value, &row);
    }
}

// ---- name-keyed player API ---------------------------------------------

static PHP_FUNCTION(cs_player_online) {
    char* name = nullptr;
    size_t len = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(name, len)
    ZEND_PARSE_PARAMETERS_END();
    ZVAL_BOOL(return_value, csphp::findPlayerExact(std::string(name, len)) ? 1 : 0);
}

static PHP_FUNCTION(cs_player_message) {
    char* name = nullptr;
    size_t nlen = 0;
    char* msg = nullptr;
    size_t mlen = 0;
    ZEND_PARSE_PARAMETERS_START(2, 2)
    Z_PARAM_STRING(name, nlen)
    Z_PARAM_STRING(msg, mlen)
    ZEND_PARSE_PARAMETERS_END();
    Player* p = csphp::findPlayerExact(std::string(name, nlen));
    if (!p) {
        ZVAL_BOOL(return_value, 0);
        return;
    }
    p->sendMessage(std::string(msg, mlen));
    ZVAL_BOOL(return_value, 1);
}

static PHP_FUNCTION(cs_player_tip) {
    char* name = nullptr;
    size_t nlen = 0;
    char* msg = nullptr;
    size_t mlen = 0;
    ZEND_PARSE_PARAMETERS_START(2, 2)
    Z_PARAM_STRING(name, nlen)
    Z_PARAM_STRING(msg, mlen)
    ZEND_PARSE_PARAMETERS_END();
    Player* p = csphp::findPlayerExact(std::string(name, nlen));
    if (!p) {
        ZVAL_BOOL(return_value, 0);
        return;
    }
    p->sendTip(std::string(msg, mlen));
    ZVAL_BOOL(return_value, 1);
}

static PHP_FUNCTION(cs_player_popup) {
    char* name = nullptr;
    size_t nlen = 0;
    char* msg = nullptr;
    size_t mlen = 0;
    ZEND_PARSE_PARAMETERS_START(2, 2)
    Z_PARAM_STRING(name, nlen)
    Z_PARAM_STRING(msg, mlen)
    ZEND_PARSE_PARAMETERS_END();
    Player* p = csphp::findPlayerExact(std::string(name, nlen));
    if (!p) {
        ZVAL_BOOL(return_value, 0);
        return;
    }
    p->sendPopup(std::string(msg, mlen));
    ZVAL_BOOL(return_value, 1);
}

static PHP_FUNCTION(cs_player_kick) {
    char* name = nullptr;
    size_t nlen = 0;
    char* reason = nullptr;
    size_t rlen = 0;
    ZEND_PARSE_PARAMETERS_START(1, 2)
    Z_PARAM_STRING(name, nlen)
    Z_PARAM_OPTIONAL
    Z_PARAM_STRING(reason, rlen)
    ZEND_PARSE_PARAMETERS_END();
    Player* p = csphp::findPlayerExact(std::string(name, nlen));
    if (!p) {
        ZVAL_BOOL(return_value, 0);
        return;
    }
    // The same default reason the name-keyed Lua surface uses.
    p->kick(reason ? std::string(reason, rlen) : std::string("Expulsado"));
    ZVAL_BOOL(return_value, 1);
}

static PHP_FUNCTION(cs_player_teleport) {
    char* name = nullptr;
    size_t nlen = 0;
    double x = 0, y = 0, z = 0;
    ZEND_PARSE_PARAMETERS_START(4, 4)
    Z_PARAM_STRING(name, nlen)
    Z_PARAM_DOUBLE(x)
    Z_PARAM_DOUBLE(y)
    Z_PARAM_DOUBLE(z)
    ZEND_PARSE_PARAMETERS_END();
    Player* p = csphp::findPlayerExact(std::string(name, nlen));
    if (!p) {
        ZVAL_BOOL(return_value, 0);
        return;
    }
    p->teleport(x, y, z);
    ZVAL_BOOL(return_value, 1);
}

static PHP_FUNCTION(cs_player_teleportWorld) {
    char* name = nullptr;
    size_t nlen = 0;
    char* worldName = nullptr;
    size_t wlen = 0;
    double x = 0, y = 0, z = 0;
    ZEND_PARSE_PARAMETERS_START(5, 5)
    Z_PARAM_STRING(name, nlen)
    Z_PARAM_STRING(worldName, wlen)
    Z_PARAM_DOUBLE(x)
    Z_PARAM_DOUBLE(y)
    Z_PARAM_DOUBLE(z)
    ZEND_PARSE_PARAMETERS_END();
    Player* p = csphp::findPlayerExact(std::string(name, nlen));
    world::World* target = Server::getInstance().getWorldByName(std::string(worldName, wlen));
    if (!p || !target) {
        ZVAL_BOOL(return_value, 0);
        return;
    }
    ZVAL_BOOL(return_value, p->switchWorld(target, x, y, z, false) ? 1 : 0);
}

static PHP_FUNCTION(cs_player_getWorld) {
    char* name = nullptr;
    size_t nlen = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(name, nlen)
    ZEND_PARSE_PARAMETERS_END();
    Player* p = csphp::findPlayerExact(std::string(name, nlen));
    if (!p || !p->getWorld()) {
        ZVAL_NULL(return_value);
        return;
    }
    ZVAL_STRING(return_value, const_cast<char*>(p->getWorld()->name().c_str()));
}

static PHP_FUNCTION(cs_player_isOp) {
    char* name = nullptr;
    size_t nlen = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(name, nlen)
    ZEND_PARSE_PARAMETERS_END();
    Player* p = csphp::findPlayerExact(std::string(name, nlen));
    ZVAL_BOOL(return_value, p ? p->isOp() : 0);
}

static PHP_FUNCTION(cs_player_getHealth) {
    char* name = nullptr;
    size_t nlen = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(name, nlen)
    ZEND_PARSE_PARAMETERS_END();
    Player* p = csphp::findPlayerExact(std::string(name, nlen));
    ZVAL_DOUBLE(return_value, p ? p->health() : 0.0);
}

static PHP_FUNCTION(cs_player_setHealth) {
    char* name = nullptr;
    size_t nlen = 0;
    double hp = 0;
    ZEND_PARSE_PARAMETERS_START(2, 2)
    Z_PARAM_STRING(name, nlen)
    Z_PARAM_DOUBLE(hp)
    ZEND_PARSE_PARAMETERS_END();
    Player* p = csphp::findPlayerExact(std::string(name, nlen));
    if (p)
        p->setHealth(static_cast<int>(hp));
}

static PHP_FUNCTION(cs_player_setPermission) {
    char* name = nullptr;
    size_t nlen = 0;
    char* node = nullptr;
    size_t olen = 0;
    zend_bool value = 0;
    ZEND_PARSE_PARAMETERS_START(3, 3)
    Z_PARAM_STRING(name, nlen)
    Z_PARAM_STRING(node, olen)
    Z_PARAM_BOOL(value)
    ZEND_PARSE_PARAMETERS_END();
    Player* p = csphp::findPlayerExact(std::string(name, nlen));
    if (!p) {
        ZVAL_BOOL(return_value, 0);
        return;
    }
    p->setPermission(std::string(node, olen), value != 0);
    ZVAL_BOOL(return_value, 1);
}

static PHP_FUNCTION(cs_player_hasPermission) {
    char* name = nullptr;
    size_t nlen = 0;
    char* node = nullptr;
    size_t olen = 0;
    ZEND_PARSE_PARAMETERS_START(2, 2)
    Z_PARAM_STRING(name, nlen)
    Z_PARAM_STRING(node, olen)
    ZEND_PARSE_PARAMETERS_END();
    Player* p = csphp::findPlayerExact(std::string(name, nlen));
    ZVAL_BOOL(return_value, p ? p->hasPermission(std::string(node, olen)) : 0);
}

static PHP_FUNCTION(cs_player_giveItem) {
    char* name = nullptr;
    size_t nlen = 0;
    zend_long id = 0, count = 1, meta = 0;
    char* customName = nullptr;
    size_t clen = 0;
    bool haveCustom = false;
    ZEND_PARSE_PARAMETERS_START(2, 5)
    Z_PARAM_STRING(name, nlen)
    Z_PARAM_LONG(id)
    Z_PARAM_OPTIONAL
    Z_PARAM_LONG(count)
    Z_PARAM_LONG(meta)
    Z_PARAM_STRING_OR_NULL(customName, clen)
    ZEND_PARSE_PARAMETERS_END();
    Player* p = csphp::findPlayerExact(std::string(name, nlen));
    if (!p || !p->getInventory() || id <= 0 || id > 65535 || count < 1) {
        ZVAL_BOOL(return_value, 0);
        return;
    }
    if (count > 2304)
        count = 2304; // 36 slots * 64
    item::ItemStack st;
    st.id = static_cast<uint16_t>(id);
    st.count = static_cast<int>(count);
    st.meta = static_cast<uint16_t>(meta & 0x7FFF);
    if (customName && clen > 0)
        st.nbt = item::buildDisplayNbt(std::string(customName, clen));
    auto leftovers = p->getInventory()->addItem({st});
    const bool fit = leftovers.empty() || leftovers[0].isEmpty() || leftovers[0].count < count;
    p->sendInventory();
    ZVAL_BOOL(return_value, fit ? 1 : 0);
}

static PHP_FUNCTION(cs_player_gethelditem) {
    char* name = nullptr;
    size_t nlen = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(name, nlen)
    ZEND_PARSE_PARAMETERS_END();
    Player* p = csphp::findPlayerExact(std::string(name, nlen));
    if (!p || !p->getInventory()) {
        ZVAL_NULL(return_value);
        return;
    }
    item::ItemStack held = p->getInventory()->getHeldItem();
    array_init(return_value);
    csphp::addAssocLong(return_value, "id", held.id);
    csphp::addAssocLong(return_value, "meta", held.meta);
    csphp::addAssocLong(return_value, "count", held.count);
    std::string custom = item::readDisplayName(held.nbt);
    if (custom.empty())
        csphp::addAssocString(return_value, "customName", "");
    else
        csphp::addAssocString(return_value, "customName", custom);
}

static PHP_FUNCTION(cs_player_getdurability) {
    char* name = nullptr;
    size_t nlen = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(name, nlen)
    ZEND_PARSE_PARAMETERS_END();
    Player* p = csphp::findPlayerExact(std::string(name, nlen));
    ZVAL_LONG(return_value, p ? item::heldDurability(p) : -1);
}

static PHP_FUNCTION(cs_player_getmaxdurability) {
    char* name = nullptr;
    size_t nlen = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(name, nlen)
    ZEND_PARSE_PARAMETERS_END();
    Player* p = csphp::findPlayerExact(std::string(name, nlen));
    ZVAL_LONG(return_value, p ? item::heldMaxDurability(p) : 0);
}

static PHP_FUNCTION(cs_player_setdurability) {
    char* name = nullptr;
    size_t nlen = 0;
    zend_long durability = 0;
    ZEND_PARSE_PARAMETERS_START(2, 2)
    Z_PARAM_STRING(name, nlen)
    Z_PARAM_LONG(durability)
    ZEND_PARSE_PARAMETERS_END();
    Player* p = csphp::findPlayerExact(std::string(name, nlen));
    ZVAL_BOOL(return_value, p ? item::setHeldDurability(p, (int)durability) : 0);
}

static PHP_FUNCTION(cs_player_setNameTag) {
    char* name = nullptr;
    size_t nlen = 0;
    char* tag = nullptr;
    size_t tlen = 0;
    ZEND_PARSE_PARAMETERS_START(2, 2)
    Z_PARAM_STRING(name, nlen)
    Z_PARAM_STRING(tag, tlen)
    ZEND_PARSE_PARAMETERS_END();
    Player* p = csphp::findPlayerExact(std::string(name, nlen));
    if (!p) {
        ZVAL_BOOL(return_value, 0);
        return;
    }
    p->setNameTag(std::string(tag, tlen));
    ZVAL_BOOL(return_value, 1);
}

static PHP_FUNCTION(cs_player_getNameTag) {
    char* name = nullptr;
    size_t nlen = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(name, nlen)
    ZEND_PARSE_PARAMETERS_END();
    Player* p = csphp::findPlayerExact(std::string(name, nlen));
    if (!p) {
        ZVAL_NULL(return_value);
        return;
    }
    ZVAL_STRING(return_value, const_cast<char*>(p->getNameTag().c_str()));
}

static PHP_FUNCTION(cs_player_setDisplayName) {
    char* name = nullptr;
    size_t nlen = 0;
    char* dn = nullptr;
    size_t dlen = 0;
    ZEND_PARSE_PARAMETERS_START(2, 2)
    Z_PARAM_STRING(name, nlen)
    Z_PARAM_STRING(dn, dlen)
    ZEND_PARSE_PARAMETERS_END();
    Player* p = csphp::findPlayerExact(std::string(name, nlen));
    if (!p) {
        ZVAL_BOOL(return_value, 0);
        return;
    }
    p->setDisplayName(std::string(dn, dlen));
    ZVAL_BOOL(return_value, 1);
}

static PHP_FUNCTION(cs_player_getDisplayName) {
    char* name = nullptr;
    size_t nlen = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(name, nlen)
    ZEND_PARSE_PARAMETERS_END();
    Player* p = csphp::findPlayerExact(std::string(name, nlen));
    if (!p) {
        ZVAL_NULL(return_value);
        return;
    }
    ZVAL_STRING(return_value, const_cast<char*>(p->getDisplayName().c_str()));
}

static PHP_FUNCTION(cs_player_getPosition) {
    char* name = nullptr;
    size_t nlen = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(name, nlen)
    ZEND_PARSE_PARAMETERS_END();
    Player* p = csphp::findPlayerExact(std::string(name, nlen));
    if (!p) {
        ZVAL_NULL(return_value);
        return;
    }
    const math::Vector3& pos = p->getNextPosition();
    array_init(return_value);
    csphp::addAssocDouble(return_value, "x", pos.x);
    csphp::addAssocDouble(return_value, "y", pos.y);
    csphp::addAssocDouble(return_value, "z", pos.z);
}

static PHP_FUNCTION(cs_player_getRotation) {
    char* name = nullptr;
    size_t nlen = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(name, nlen)
    ZEND_PARSE_PARAMETERS_END();
    Player* p = csphp::findPlayerExact(std::string(name, nlen));
    if (!p) {
        ZVAL_NULL(return_value);
        return;
    }
    array_init(return_value);
    csphp::addAssocDouble(return_value, "yaw", p->yaw());
    csphp::addAssocDouble(return_value, "pitch", p->pitch());
}

static PHP_FUNCTION(cs_player_setRotation) {
    char* name = nullptr;
    size_t nlen = 0;
    double yaw = 0, pitch = 0;
    ZEND_PARSE_PARAMETERS_START(3, 3)
    Z_PARAM_STRING(name, nlen)
    Z_PARAM_DOUBLE(yaw)
    Z_PARAM_DOUBLE(pitch)
    ZEND_PARSE_PARAMETERS_END();
    Player* p = csphp::findPlayerExact(std::string(name, nlen));
    if (!p) {
        ZVAL_BOOL(return_value, 0);
        return;
    }
    p->setRotation(static_cast<float>(yaw), static_cast<float>(pitch));
    const math::Vector3& pos = p->getNextPosition();
    p->sendPosition(pos.x, pos.y, pos.z, yaw, pitch,
                    network::protocol::MovePlayerPacket::MODE_RESET);
    ZVAL_BOOL(return_value, 1);
}

static PHP_FUNCTION(cs_player_setMotion) {
    char* name = nullptr;
    size_t nlen = 0;
    double mx = 0, my = 0, mz = 0;
    ZEND_PARSE_PARAMETERS_START(4, 4)
    Z_PARAM_STRING(name, nlen)
    Z_PARAM_DOUBLE(mx)
    Z_PARAM_DOUBLE(my)
    Z_PARAM_DOUBLE(mz)
    ZEND_PARSE_PARAMETERS_END();
    Player* p = csphp::findPlayerExact(std::string(name, nlen));
    if (!p) {
        ZVAL_BOOL(return_value, 0);
        return;
    }
    p->setMotion(math::Vector3{mx, my, mz});
    auto pk = std::make_shared<network::protocol::SetEntityMotionPacket>();
    pk->entities.push_back({0, static_cast<float>(mx), static_cast<float>(my),
                            static_cast<float>(mz)});
    p->sendPacket(pk);
    ZVAL_BOOL(return_value, 1);
}

static PHP_FUNCTION(cs_player_playSound) {
    char* name = nullptr;
    size_t nlen = 0;
    char* sound = nullptr;
    size_t slen = 0;
    double x = 0, y = 0, z = 0, pitch = 0;
    ZEND_PARSE_PARAMETERS_START(5, 6)
    Z_PARAM_STRING(name, nlen)
    Z_PARAM_STRING(sound, slen)
    Z_PARAM_DOUBLE(x)
    Z_PARAM_DOUBLE(y)
    Z_PARAM_DOUBLE(z)
    Z_PARAM_OPTIONAL
    Z_PARAM_DOUBLE(pitch)
    ZEND_PARSE_PARAMETERS_END();
    Player* p = csphp::findPlayerExact(std::string(name, nlen));
    if (!p) {
        ZVAL_BOOL(return_value, 0);
        return;
    }
    ZVAL_BOOL(return_value, p->playSound(std::string(sound, slen), x, y, z,
                                         static_cast<float>(pitch))
                                  ? 1
                                  : 0);
}

static PHP_FUNCTION(cs_player_kill) {
    char* name = nullptr;
    size_t nlen = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(name, nlen)
    ZEND_PARSE_PARAMETERS_END();
    Player* p = csphp::findPlayerExact(std::string(name, nlen));
    if (!p || p->isDead()) {
        ZVAL_BOOL(return_value, 0);
        return;
    }
    p->setHealth(0);
    ZVAL_BOOL(return_value, 1);
}

static PHP_FUNCTION(cs_player_getSkin) {
    char* name = nullptr;
    size_t nlen = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(name, nlen)
    ZEND_PARSE_PARAMETERS_END();
    Player* p = csphp::findPlayerExact(std::string(name, nlen));
    if (!p) {
        ZVAL_NULL(return_value);
        return;
    }
    const auto skin = p->getPlayerSkin();
    array_init(return_value);
    add_assoc_stringl(return_value, "id", const_cast<char*>(skin.id.data()), skin.id.size());
    add_assoc_stringl(return_value, "data", const_cast<char*>(skin.data.data()),
                      skin.data.size());
}

static PHP_FUNCTION(cs_player_getaddress) {
    char* name = nullptr;
    size_t nlen = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(name, nlen)
    ZEND_PARSE_PARAMETERS_END();
    Player* p = csphp::findPlayerExact(std::string(name, nlen));
    if (!p) {
        ZVAL_NULL(return_value);
        return;
    }
    ZVAL_STRING(return_value, const_cast<char*>(p->getAddress().c_str()));
}

static PHP_FUNCTION(cs_player_getport) {
    char* name = nullptr;
    size_t nlen = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(name, nlen)
    ZEND_PARSE_PARAMETERS_END();
    Player* p = csphp::findPlayerExact(std::string(name, nlen));
    if (!p) {
        ZVAL_NULL(return_value);
        return;
    }
    ZVAL_LONG(return_value, p->port());
}

static PHP_FUNCTION(cs_player_getping) {
    char* name = nullptr;
    size_t nlen = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(name, nlen)
    ZEND_PARSE_PARAMETERS_END();
    Player* p = csphp::findPlayerExact(std::string(name, nlen));
    if (!p) {
        ZVAL_NULL(return_value);
        return;
    }
    ZVAL_LONG(return_value, p->getPing());
}

static PHP_FUNCTION(cs_player_getuniqueid) {
    char* name = nullptr;
    size_t nlen = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(name, nlen)
    ZEND_PARSE_PARAMETERS_END();
    Player* p = csphp::findPlayerExact(std::string(name, nlen));
    if (!p) {
        ZVAL_NULL(return_value);
        return;
    }
    ZVAL_STRING(return_value, const_cast<char*>(p->getUniqueId().c_str()));
}

static PHP_FUNCTION(cs_player_getgamemode) {
    char* name = nullptr;
    size_t nlen = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(name, nlen)
    ZEND_PARSE_PARAMETERS_END();
    Player* p = csphp::findPlayerExact(std::string(name, nlen));
    if (!p) {
        ZVAL_NULL(return_value);
        return;
    }
    ZVAL_LONG(return_value, p->gamemode());
}

static PHP_FUNCTION(cs_player_setgamemode) {
    char* name = nullptr;
    size_t nlen = 0;
    zend_long gm = 0;
    ZEND_PARSE_PARAMETERS_START(2, 2)
    Z_PARAM_STRING(name, nlen)
    Z_PARAM_LONG(gm)
    ZEND_PARSE_PARAMETERS_END();
    Player* p = csphp::findPlayerExact(std::string(name, nlen));
    if (!p) {
        ZVAL_BOOL(return_value, 0);
        return;
    }
    p->setGamemode(static_cast<int>(gm));
    ZVAL_BOOL(return_value, 1);
}

static PHP_FUNCTION(cs_player_addEffect) {
    char* name = nullptr;
    size_t nlen = 0;
    zend_long id = 0, ticks = 0, amplifier = 0;
    ZEND_PARSE_PARAMETERS_START(3, 4)
    Z_PARAM_STRING(name, nlen)
    Z_PARAM_LONG(id)
    Z_PARAM_LONG(ticks)
    Z_PARAM_OPTIONAL
    Z_PARAM_LONG(amplifier)
    ZEND_PARSE_PARAMETERS_END();
    Player* p = csphp::findPlayerExact(std::string(name, nlen));
    auto effect = cs::effects::create(static_cast<int32_t>(id),
                                      static_cast<int32_t>(ticks),
                                      static_cast<int32_t>(amplifier));
    if (!p || !effect) {
        ZVAL_BOOL(return_value, 0);
        return;
    }
    ZVAL_BOOL(return_value, p->addEffect(std::move(effect)) ? 1 : 0);
}

static PHP_FUNCTION(cs_player_removeEffect) {
    char* name = nullptr;
    size_t nlen = 0;
    zend_long id = 0;
    ZEND_PARSE_PARAMETERS_START(2, 2)
    Z_PARAM_STRING(name, nlen)
    Z_PARAM_LONG(id)
    ZEND_PARSE_PARAMETERS_END();
    Player* p = csphp::findPlayerExact(std::string(name, nlen));
    const uint8_t eid = static_cast<uint8_t>(id >= 1 && id <= 255 ? id : 0);
    if (!p || !p->hasEffect(eid)) {
        ZVAL_BOOL(return_value, 0);
        return;
    }
    p->removeEffect(eid);
    ZVAL_BOOL(return_value, 1);
}

static PHP_FUNCTION(cs_player_hasEffect) {
    char* name = nullptr;
    size_t nlen = 0;
    zend_long id = 0;
    ZEND_PARSE_PARAMETERS_START(2, 2)
    Z_PARAM_STRING(name, nlen)
    Z_PARAM_LONG(id)
    ZEND_PARSE_PARAMETERS_END();
    Player* p = csphp::findPlayerExact(std::string(name, nlen));
    const uint8_t eid = static_cast<uint8_t>(id >= 1 && id <= 255 ? id : 0);
    ZVAL_BOOL(return_value, p && p->hasEffect(eid) ? 1 : 0);
}

static void pushActiveEffect(zval* out, const entity::Effect& e) {
    array_init(out);
    csphp::addAssocLong(out, "id", static_cast<int64_t>(e.id()));
    csphp::addAssocString(out, "name", std::string(e.name()));
    csphp::addAssocLong(out, "duration", e.duration());
    csphp::addAssocLong(out, "amplifier", e.amplifier());
}

static PHP_FUNCTION(cs_player_getEffect) {
    char* name = nullptr;
    size_t nlen = 0;
    zend_long id = 0;
    ZEND_PARSE_PARAMETERS_START(2, 2)
    Z_PARAM_STRING(name, nlen)
    Z_PARAM_LONG(id)
    ZEND_PARSE_PARAMETERS_END();
    Player* p = csphp::findPlayerExact(std::string(name, nlen));
    const uint8_t eid = static_cast<uint8_t>(id >= 1 && id <= 255 ? id : 0);
    const entity::Effect* e = p ? p->getEffect(eid) : nullptr;
    if (!e) {
        ZVAL_NULL(return_value);
        return;
    }
    pushActiveEffect(return_value, *e);
}

static PHP_FUNCTION(cs_player_getEffects) {
    char* name = nullptr;
    size_t nlen = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(name, nlen)
    ZEND_PARSE_PARAMETERS_END();
    Player* p = csphp::findPlayerExact(std::string(name, nlen));
    if (!p) {
        ZVAL_NULL(return_value);
        return;
    }
    array_init(return_value);
    for (const auto& e : p->effects()) {
        zval row;
        pushActiveEffect(&row, *e);
        // The list takes the row's reference; no dtor here.
        add_next_index_zval(return_value, &row);
    }
}

static PHP_FUNCTION(cs_player_clearEffects) {
    char* name = nullptr;
    size_t nlen = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(name, nlen)
    ZEND_PARSE_PARAMETERS_END();
    Player* p = csphp::findPlayerExact(std::string(name, nlen));
    if (!p) {
        ZVAL_BOOL(return_value, 0);
        return;
    }
    p->removeAllEffects();
    ZVAL_BOOL(return_value, 1);
}

// ---- scheduler -----------------------------------------------------------

static PHP_FUNCTION(cs_scheduler_later) {
    zend_long ticks = 0;
    zend_object* callable = nullptr;
    ZEND_PARSE_PARAMETERS_START(2, 2)
    Z_PARAM_LONG(ticks)
    Z_PARAM_OBJ(callable)
    ZEND_PARSE_PARAMETERS_END();
    PhpPlugin* pl = needPlugin();
    if (!pl)
        RETURN_THROWS();
    if (ticks < 1)
        ticks = 1;
    zval fn;
    ZVAL_OBJ(&fn, callable);
    pl->addCallback(&fn);
    const size_t slot = pl->callbacksSize() - 1;
    auto task = std::make_shared<scheduler::CallbackTask>([pl, slot]() {
        if (pl->isEnabled())
            pl->invokeSlot(slot, 0, nullptr);
    });
    const uint64_t id = scheduler::ServerScheduler::get().scheduleSync(
        std::move(task), static_cast<int>(ticks), 0);
    pl->addTask(id, slot);
    ZVAL_LONG(return_value, static_cast<zend_long>(id));
}

static PHP_FUNCTION(cs_scheduler_every) {
    zend_long ticks = 0;
    zend_object* callable = nullptr;
    ZEND_PARSE_PARAMETERS_START(2, 2)
    Z_PARAM_LONG(ticks)
    Z_PARAM_OBJ(callable)
    ZEND_PARSE_PARAMETERS_END();
    PhpPlugin* pl = needPlugin();
    if (!pl)
        RETURN_THROWS();
    if (ticks < 1)
        ticks = 1;
    zval fn;
    ZVAL_OBJ(&fn, callable);
    pl->addCallback(&fn);
    const size_t slot = pl->callbacksSize() - 1;
    auto task = std::make_shared<scheduler::CallbackTask>([pl, slot]() {
        if (pl->isEnabled())
            pl->invokeSlot(slot, 0, nullptr);
    });
    const uint64_t id = scheduler::ServerScheduler::get().scheduleSync(
        std::move(task), static_cast<int>(ticks), static_cast<int>(ticks));
    pl->addTask(id, slot);
    ZVAL_LONG(return_value, static_cast<zend_long>(id));
}

static PHP_FUNCTION(cs_scheduler_cancel) {
    zend_long id = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_LONG(id)
    ZEND_PARSE_PARAMETERS_END();
    PhpPlugin* pl = needPlugin();
    if (!pl)
        RETURN_THROWS();
    pl->cancelTask(static_cast<uint64_t>(id));
}

// ---- plugin block ---------------------------------------------------------

static PHP_FUNCTION(cs_plugin_meta) {
    ZEND_PARSE_PARAMETERS_NONE();
    PhpPlugin* pl = needPlugin();
    if (!pl)
        RETURN_THROWS();
    array_init(return_value);
    csphp::addAssocString(return_value, "name", pl->name());
    csphp::addAssocString(return_value, "version", pl->version());
    csphp::addAssocString(return_value, "author", pl->author());
    csphp::addAssocString(return_value, "api", pl->apiVersion());
    csphp::addAssocString(return_value, "dataFolder", pl->dataDir());
    csphp::addAssocString(return_value, "resourcesFolder", pl->resourcesDir());
}

// Resolves a plugin-relative path to an absolute one (validated against
// escaping the plugin container); the glue runs it through include_once
// so PHP's own load cache applies.
static PHP_FUNCTION(cs_plugin_path) {
    char* rel = nullptr;
    size_t len = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(rel, len)
    ZEND_PARSE_PARAMETERS_END();
    PhpPlugin* pl = needPlugin();
    if (!pl)
        RETURN_THROWS();
    std::string relSan;
    if (!sanitizeRelPath(std::string(rel, len), relSan)) {
        zend_argument_value_error(1,
                                  "invalid path (only relative paths inside the plugin, no '..')");
        return;
    }
    std::string full;
    if (pl->isPhar()) {
        std::filesystem::path p = std::filesystem::absolute(pl->path());
        full = "phar://" + p.string() + "/" + relSan;
        if (!pl->phar().ok() || !pl->phar().entry(relSan)) {
            zend_throw_error(nullptr, "plugin.include: '%s' does not exist in the archive",
                             relSan.c_str());
            return;
        }
    } else {
        full = pl->path() + "/" + relSan;
        std::error_code ec;
        if (!std::filesystem::exists(full, ec)) {
            zend_throw_error(nullptr, "plugin.include: '%s' does not exist", relSan.c_str());
            return;
        }
    }
    ZVAL_STRING(return_value, const_cast<char*>(full.c_str()));
}

static PHP_FUNCTION(cs_plugin_resource_path) {
    char* rel = nullptr;
    size_t len = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(rel, len)
    ZEND_PARSE_PARAMETERS_END();
    PhpPlugin* pl = needPlugin();
    if (!pl)
        RETURN_THROWS();
    std::string relSan;
    if (!sanitizeRelPath(std::string(rel, len), relSan)) {
        zend_argument_value_error(1,
                                  "invalid path (only relative paths inside resources/, no '..')");
        return;
    }
    std::string full;
    if (pl->isPhar()) {
        if (!pl->phar().ok() || !pl->phar().entry("resources/" + relSan)) {
            ZVAL_NULL(return_value);
            return;
        }
        std::filesystem::path p = std::filesystem::absolute(pl->path());
        full = "phar://" + p.string() + "/resources/" + relSan;
    } else {
        full = pl->resourcesDir() + "/" + relSan;
        std::error_code ec;
        if (!std::filesystem::exists(full, ec)) {
            ZVAL_NULL(return_value);
            return;
        }
    }
    ZVAL_STRING(return_value, const_cast<char*>(full.c_str()));
}

void appendCoreFunctions(std::vector<zend_function_entry>& out) {
    out.insert(out.end(), {
        zend_function_entry{"cs_log_info", ZEND_FN(cs_log_info), ai1, 1, 0},
        zend_function_entry{"cs_log_warn", ZEND_FN(cs_log_warn), ai1, 1, 0},
        zend_function_entry{"cs_log_error", ZEND_FN(cs_log_error), ai1, 1, 0},
        zend_function_entry{"cs_server_broadcast", ZEND_FN(cs_server_broadcast), ai1, 1, 0},
        zend_function_entry{"cs_server_players", ZEND_FN(cs_server_players), ai0, 0, 0},
        zend_function_entry{"cs_server_getplayer", ZEND_FN(cs_server_getplayer), ai1, 1, 0},
        zend_function_entry{"cs_server_worlds", ZEND_FN(cs_server_worlds), ai0, 0, 0},
        zend_function_entry{"cs_server_getworld", ZEND_FN(cs_server_getworld), ai1, 1, 0},
        zend_function_entry{"cs_server_defaultworld", ZEND_FN(cs_server_defaultworld), ai0, 0, 0},
        zend_function_entry{"cs_server_loadworld", ZEND_FN(cs_server_loadworld), ai1, 1, 0},
        zend_function_entry{"cs_server_unloadworld", ZEND_FN(cs_server_unloadworld), ai1, 1, 0},
        zend_function_entry{"cs_server_isworldloaded", ZEND_FN(cs_server_isworldloaded), ai1, 1, 0},
        zend_function_entry{"cs_server_ip", ZEND_FN(cs_server_ip), ai0, 0, 0},
        zend_function_entry{"cs_server_port", ZEND_FN(cs_server_port), ai0, 0, 0},
        zend_function_entry{"cs_server_motd", ZEND_FN(cs_server_motd), ai0, 0, 0},
        zend_function_entry{"cs_server_maxplayers", ZEND_FN(cs_server_maxplayers), ai0, 0, 0},
        zend_function_entry{"cs_server_tps", ZEND_FN(cs_server_tps), ai0, 0, 0},
        zend_function_entry{"cs_server_mspt", ZEND_FN(cs_server_mspt), ai0, 0, 0},
        zend_function_entry{"cs_server_currenttick", ZEND_FN(cs_server_currenttick), ai0, 0, 0},
        zend_function_entry{"cs_server_dispatch", ZEND_FN(cs_server_dispatch), ai1, 1, 0},
        zend_function_entry{"cs_server_broadcasttip", ZEND_FN(cs_server_broadcasttip), ai1, 1, 0},
        zend_function_entry{"cs_server_broadcastpopup", ZEND_FN(cs_server_broadcastpopup), ai1, 1, 0},
        zend_function_entry{"cs_server_shutdown", ZEND_FN(cs_server_shutdown), ai0, 0, 0},
        zend_function_entry{"cs_server_getdifficulty", ZEND_FN(cs_server_getdifficulty), ai0, 0, 0},
        zend_function_entry{"cs_server_setdifficulty", ZEND_FN(cs_server_setdifficulty), ai1, 1, 0},
        zend_function_entry{"cs_server_getdefaultgamemode", ZEND_FN(cs_server_getdefaultgamemode), ai0, 0, 0},
        zend_function_entry{"cs_server_plugins", ZEND_FN(cs_server_plugins), ai0, 0, 0},
        zend_function_entry{"cs_player_online", ZEND_FN(cs_player_online), ai1, 1, 0},
        zend_function_entry{"cs_player_message", ZEND_FN(cs_player_message), ai2, 2, 0},
        zend_function_entry{"cs_player_tip", ZEND_FN(cs_player_tip), ai2, 2, 0},
        zend_function_entry{"cs_player_popup", ZEND_FN(cs_player_popup), ai2, 2, 0},
        zend_function_entry{"cs_player_kick", ZEND_FN(cs_player_kick), ai1, 1, 0},
        zend_function_entry{"cs_player_teleport", ZEND_FN(cs_player_teleport), ai4, 4, 0},
        zend_function_entry{"cs_player_teleportWorld", ZEND_FN(cs_player_teleportWorld), ai5, 5, 0},
        zend_function_entry{"cs_player_getWorld", ZEND_FN(cs_player_getWorld), ai1, 1, 0},
        zend_function_entry{"cs_player_isOp", ZEND_FN(cs_player_isOp), ai1, 1, 0},
        zend_function_entry{"cs_player_getHealth", ZEND_FN(cs_player_getHealth), ai1, 1, 0},
        zend_function_entry{"cs_player_setHealth", ZEND_FN(cs_player_setHealth), ai2, 2, 0},
        zend_function_entry{"cs_player_setPermission", ZEND_FN(cs_player_setPermission), ai3, 3, 0},
        zend_function_entry{"cs_player_hasPermission", ZEND_FN(cs_player_hasPermission), ai2, 2, 0},
        zend_function_entry{"cs_player_giveItem", ZEND_FN(cs_player_giveItem), ai2, 2, 0},
        zend_function_entry{"cs_player_gethelditem", ZEND_FN(cs_player_gethelditem), ai1, 1, 0},
        zend_function_entry{"cs_player_getdurability", ZEND_FN(cs_player_getdurability), ai1, 1, 0},
        zend_function_entry{"cs_player_getmaxdurability", ZEND_FN(cs_player_getmaxdurability), ai1, 1, 0},
        zend_function_entry{"cs_player_setdurability", ZEND_FN(cs_player_setdurability), ai2, 2, 0},
        zend_function_entry{"cs_player_setNameTag", ZEND_FN(cs_player_setNameTag), ai2, 2, 0},
        zend_function_entry{"cs_player_getNameTag", ZEND_FN(cs_player_getNameTag), ai1, 1, 0},
        zend_function_entry{"cs_player_setDisplayName", ZEND_FN(cs_player_setDisplayName), ai2, 2, 0},
        zend_function_entry{"cs_player_getDisplayName", ZEND_FN(cs_player_getDisplayName), ai1, 1, 0},
        zend_function_entry{"cs_player_getPosition", ZEND_FN(cs_player_getPosition), ai1, 1, 0},
        zend_function_entry{"cs_player_getRotation", ZEND_FN(cs_player_getRotation), ai1, 1, 0},
        zend_function_entry{"cs_player_setRotation", ZEND_FN(cs_player_setRotation), ai3, 3, 0},
        zend_function_entry{"cs_player_setMotion", ZEND_FN(cs_player_setMotion), ai4, 4, 0},
        zend_function_entry{"cs_player_playSound", ZEND_FN(cs_player_playSound), ai5, 5, 0},
        zend_function_entry{"cs_player_kill", ZEND_FN(cs_player_kill), ai1, 1, 0},
        zend_function_entry{"cs_player_getSkin", ZEND_FN(cs_player_getSkin), ai1, 1, 0},
        zend_function_entry{"cs_player_getaddress", ZEND_FN(cs_player_getaddress), ai1, 1, 0},
        zend_function_entry{"cs_player_getport", ZEND_FN(cs_player_getport), ai1, 1, 0},
        zend_function_entry{"cs_player_getping", ZEND_FN(cs_player_getping), ai1, 1, 0},
        zend_function_entry{"cs_player_getuniqueid", ZEND_FN(cs_player_getuniqueid), ai1, 1, 0},
        zend_function_entry{"cs_player_getgamemode", ZEND_FN(cs_player_getgamemode), ai1, 1, 0},
        zend_function_entry{"cs_player_setgamemode", ZEND_FN(cs_player_setgamemode), ai2, 2, 0},
        zend_function_entry{"cs_player_addEffect", ZEND_FN(cs_player_addEffect), ai3, 3, 0},
        zend_function_entry{"cs_player_removeEffect", ZEND_FN(cs_player_removeEffect), ai2, 2, 0},
        zend_function_entry{"cs_player_hasEffect", ZEND_FN(cs_player_hasEffect), ai2, 2, 0},
        zend_function_entry{"cs_player_getEffect", ZEND_FN(cs_player_getEffect), ai2, 2, 0},
        zend_function_entry{"cs_player_getEffects", ZEND_FN(cs_player_getEffects), ai1, 1, 0},
        zend_function_entry{"cs_player_clearEffects", ZEND_FN(cs_player_clearEffects), ai1, 1, 0},
        zend_function_entry{"cs_scheduler_later", ZEND_FN(cs_scheduler_later), ai2, 2, 0},
        zend_function_entry{"cs_scheduler_every", ZEND_FN(cs_scheduler_every), ai2, 2, 0},
        zend_function_entry{"cs_scheduler_cancel", ZEND_FN(cs_scheduler_cancel), ai1, 1, 0},
        zend_function_entry{"cs_plugin_meta", ZEND_FN(cs_plugin_meta), ai0, 0, 0},
        zend_function_entry{"cs_plugin_path", ZEND_FN(cs_plugin_path), ai1, 1, 0},
        zend_function_entry{"cs_plugin_resource_path", ZEND_FN(cs_plugin_resource_path), ai1, 1, 0},
    });
}

} // namespace csphpdetail
} // namespace cursestone::plugin
