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
// PhpCommand — a chat command registered from PHP through
// Commands::register(). Same thread contract as LuaCommand: execute()
// may run on the console reader thread, so it never calls into PHP
// directly — it copies the sender data, enqueues a CallbackTask and the
// callable runs next tick on the main thread (PHP state is main-thread
// only, exactly like the Lua states).
//
// PERMISSIONS (the commands.register `permission` option):
//   PUBLIC ("default"/absent) -> anyone
//   OP     ("op"/"admin")     -> ops, console, or cursestone.command.<name>
//   NODE   (anything else)    -> holders of that node or ops
#pragma once
#include "cursestone/CsExport.h"
#include "command/Command.h"
#include "plugin/backends/php/PhpPlugin.h"
#include <string>

namespace cursestone::plugin {

class CS_API PhpCommand : public Command {
  public:
    enum class PermMode { PUBLIC, OP, NODE };

    PhpCommand(PhpPlugin* plugin, size_t callbackSlot, std::string name,
               std::string description, std::string usage, PermMode mode, std::string node)
        : Command(std::move(name), std::move(description), std::move(usage), ""),
          plugin_(plugin), callbackSlot_(callbackSlot), mode_(mode),
          node_(std::move(node)) {}

    bool canUse(CommandSender* sender) const override;

    // Owner for unregisterByOwner: /plugins reload removes the plugin's
    // commands before its PHP callables die.
    void* owner() const override {
        return plugin_;
    }

    bool execute(CommandSender* sender, const std::string& label,
                 const std::vector<std::string>& args) override;

  private:
    PhpPlugin* plugin_;
    size_t callbackSlot_;
    PermMode mode_;
    std::string node_;
};

} // namespace cursestone::plugin
