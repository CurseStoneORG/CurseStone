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
#pragma once
#include "cursestone/CsExport.h"
#include "Command.h"
#include <string>
#include <vector>
namespace cursestone {
class CS_API CommandMap {
  public:
    virtual ~CommandMap() = default;
    virtual bool registerCommand(std::unique_ptr<Command> cmd) = 0;
    // Plugin override of an EXISTING command (core or another plugin's):
    // the new command takes over the name and the displaced one is kept
    // as a fallback — when the overriding plugin is unloaded
    // (unregisterByOwner) the original comes back automatically, so a
    // /plugins reload never leaves the core without /kick etc. Returns
    // false when the map does not support overrides.
    virtual bool overrideCommand(std::unique_ptr<Command> /*cmd*/) {
        return false;
    }
    // Registers a shortcut: typing /alias dispatches /target. target may
    // carry fixed arguments ("gamemode 1") and whatever the sender typed
    // is appended. Real commands always win — a name taken by a command
    // cannot become an alias, and the alias table is consulted only when
    // the exact lookup misses. owner (a plugin pointer, nullptr for
    // CurseStone's own built-in aliases) dies with unregisterByOwner.
    // Returns false when the map does not support aliases or the
    // name/target is rejected.
    virtual bool registerAlias(const std::string& /*alias*/, const std::string& /*target*/,
                               void* /*owner*/) {
        return false;
    }
    // Removes ONE alias previously registered by the same owner (nullptr
    // = the software's native aliases). A plugin can never drop a foreign
    // or native alias this way, and a real command beats an alias anyway.
    // Returns true when an owned alias existed and is now gone.
    virtual bool unregisterAlias(const std::string& /*alias*/, void* /*owner*/) {
        return false;
    }
    virtual bool dispatch(CommandSender* sender, const std::string& cmd_line) = 0;
    virtual Command* getCommand(const std::string& name) const = 0;
    // All registered commands (for the dynamic /help). Aliases are NOT
    // Command objects and stay out of this list — they resolve through
    // dispatch() to the command they point at.
    virtual std::vector<Command*> allCommands() const {
        return {};
    }
    // Alias names that resolve to the given command (its first word, with
    // any fixed-argument tail ignored). The 1.1.x client autocomplete and
    // command registry read them from the command's JSON "aliases" array.
    virtual std::vector<std::string> aliasesOf(const std::string& /*name*/) const {
        return {};
    }
    // Removes every command whose Command::owner() == owner (a plugin's
    // LuaCommand objects, right before /plugins reload destroys their
    // lua_State) and every alias the owner registered. Returns how many
    // commands and aliases were removed. The default is a no-op so
    // lightweight/mock maps don't have to care.
    virtual size_t unregisterByOwner(void* owner) {
        (void)owner;
        return 0;
    }
};
} // namespace
