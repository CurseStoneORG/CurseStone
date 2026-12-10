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
#include "CommandMap.h"
#include <string>
#include <unordered_map>
#include <vector>
#include <memory>
namespace cursestone {
class CS_API SimpleCommandMap : public CommandMap {
  public:
    // Owns its commands through unique_ptr containers, so a copy is never
    // valid. MSVC generates the exported implicit copy assignment of a
    // dllexport class and rejects the body it instantiates (C2280), so the
    // copy operations are closed here and moving stays available.
    SimpleCommandMap() = default;
    SimpleCommandMap(const SimpleCommandMap&) = delete;
    SimpleCommandMap& operator=(const SimpleCommandMap&) = delete;
    SimpleCommandMap(SimpleCommandMap&&) = default;
    SimpleCommandMap& operator=(SimpleCommandMap&&) = default;

    bool registerCommand(std::unique_ptr<Command> cmd) override;
    // Replaces an existing command with this one (or registers it
    // normally if the name did not exist). The displaced command is
    // kept as a fallback in overridden_ and unregisterByOwner()
    // restores it when the plugin that displaced it is unloaded — a
    // /plugins reload always leaves the core with its original
    // commands. Returns false only if cmd is null.
    bool overrideCommand(std::unique_ptr<Command> cmd) override;
    // Registers an alias: typing /alias dispatches /target. target may
    // carry prefixed arguments ("gamemode 1"), and the arguments the
    // sender types are APPENDED at the end. Real commands always win:
    // a name taken by a command cannot be an alias, and alias lookup
    // is only attempted when the exact-name search fails.
    bool registerAlias(const std::string& alias, const std::string& target,
                       void* owner) override;
    // Removes ONE alias registered by the same owner (nullptr = the
    // software's native aliases). A plugin can never drop another
    // plugin's or a native alias through this path. true if it existed
    // and is now gone.
    bool unregisterAlias(const std::string& alias, void* owner) override;
    bool dispatch(CommandSender* sender, const std::string& cmd_line) override;
    Command* getCommand(const std::string& name) const override;
    std::vector<Command*> allCommands() const override;
    std::vector<std::string> aliasesOf(const std::string& name) const override;
    // Removes every command whose Command::owner() == owner (a plugin's
    // LuaCommands, before /plugins reload destroys their lua_State)
    // and their aliases too. If a removed command had displaced
    // another (override), the displaced one is restored in place.
    // Returns how many commands and aliases were removed.
    size_t unregisterByOwner(void* owner) override;
    size_t size() const {
        return commands_.size();
    }

  private:
    std::unordered_map<std::string, std::unique_ptr<Command>> commands_;
    // commands displaced by an override: name -> the original command
    // (core or another plugin's) that comes back when the displacing
    // one goes away.
    std::unordered_map<std::string, std::unique_ptr<Command>> overridden_;
    // alias -> target line ("command [prefixed arguments]") + owner
    // (nullptr = the software: native aliases). Resolved in dispatch()
    // only when the exact name is not a command.
    struct AliasEntry {
        std::string target;
        void* owner;
    };
    std::unordered_map<std::string, AliasEntry> aliases_;
};
} // namespace
