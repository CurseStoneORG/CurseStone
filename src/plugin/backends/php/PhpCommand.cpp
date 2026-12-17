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
// PhpCommand — console-thread -> main-thread bridge (see the header).
#include "plugin/backends/php/PhpCommand.h"
#include "plugin/backends/php/PhpEngine.h"
#include <Zend/zend_API.h>
#include "plugin/PluginManager.h"
#include "scheduler/CallbackTask.h"
#include "scheduler/ServerScheduler.h"
#include <memory>

namespace cursestone::plugin {

bool PhpCommand::canUse(CommandSender* sender) const {
    switch (mode_) {
    case PermMode::PUBLIC:
        return true;
    case PermMode::OP:
        return sender->isOp() || sender->hasPermission("cursestone.command." + name());
    case PermMode::NODE:
        return sender->hasPermission(node_) || sender->isOp();
    }
    return false;
}

bool PhpCommand::execute(CommandSender* sender, const std::string&,
                         const std::vector<std::string>& args) {
    // The sender pointer does not survive the enqueue (on console it is
    // a CommandReader local); copy the data the callback needs.
    std::string senderName = sender->getName();
    bool isConsole = (senderName == "CONSOLE");
    bool isOp = sender->isOp();

    if (!plugin_->isEnabled()) {
        sender->sendMessage("That plugin is disabled.");
        return true;
    }

    // The PhpPlugin* is not captured either: a /plugins reload between
    // ticks destroys it. Resolve by name next tick instead.
    const std::string pluginName = plugin_->name();
    const size_t slot = callbackSlot_;
    auto task = std::make_shared<scheduler::CallbackTask>(
        [pluginName, slot, senderName, isConsole, isOp, args]() {
            auto* plugin = PluginManager::get().find(pluginName);
            if (!plugin || plugin->kind()[0] != 'p' || !plugin->isEnabled())
                return;
            auto* php = static_cast<PhpPlugin*>(plugin);
            if (slot >= php->callbacksSize())
                return; // slot from a previous load (after a reload)
            // sender: { name, isConsole, isOp } — the same shape the Lua
            // surface passes; args: list of strings without the name.
            zval senderArr, argsArr, params[2];
            array_init(&senderArr);
            add_assoc_string(&senderArr, "name", const_cast<char*>(senderName.c_str()));
            add_assoc_bool(&senderArr, "isConsole", isConsole ? 1 : 0);
            add_assoc_bool(&senderArr, "isOp", isOp ? 1 : 0);
            array_init(&argsArr);
            for (const auto& a : args)
                add_next_index_string(&argsArr, const_cast<char*>(a.c_str()));
            params[0] = senderArr;
            params[1] = argsArr;
            php->invokeSlot(slot, 2, params);
            zval_ptr_dtor(&params[0]);
            zval_ptr_dtor(&params[1]);
        });
    scheduler::ServerScheduler::get().scheduleSync(task, 0, 0);
    return true;
}

} // namespace cursestone::plugin
