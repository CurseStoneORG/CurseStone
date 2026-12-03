/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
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
// SPDX-License-Identifier: LGPL-3.0-or-later

// Plugin — the PMMP-style base class of a native CurseStone plugin.
//
// A plugin subclasses cs::Plugin, overrides the lifecycle hooks it
// needs, and stamps its metadata with the CS_PLUGIN macro:
//
//   class Teleport : public cs::Plugin {
//     public:
//       bool onLoad() override { getLogger().info("ready"); return true; }
//       bool onEnable() override { return true; }
//       void onDisable() override {}
//   };
//   CS_PLUGIN(Teleport, "Teleport", "1.0.0", "YourName")
//
// LIFECYCLE (mirrors PluginBase, single thread — the main thread):
//   onLoad()   descriptor ready, server pointer valid; false discards.
//   onEnable() after every onLoad() ran (dependencies first); false
//              disables and discards the plugin.
//   onDisable() before the library is unloaded; undo what onEnable did
//              (listeners, tasks, commands are NOT cleaned up for you —
//              the services you registered die with you, but anything
//              you allocated is yours to release).
//
// The hooks run in dependency order: a plugin with `depend` entries
// sees every dependency enabled before its own onLoad(). Callbacks that
// throw are caught by the core and logged; the server never unwinds.
#pragma once

#include "Config.h"
#include "PluginDescriptor.h"
#include "Server.h"
#include "CsExport.h"
#include "Forward.h"
#include "Logger.h"
#include "Version.h"

#include <initializer_list>
#include <string>

namespace cursestone {
namespace plugin {
class SdkPlugin;
}
}

namespace cs {

class CS_API Plugin {
  public:
    Plugin() = default;
    virtual ~Plugin();

    Plugin(const Plugin&) = delete;
    Plugin& operator=(const Plugin&) = delete;

    /** @brief Called once after the library loads, before enable. False discards. */
    virtual bool onLoad() {
        return true;
    }
    /** @brief Called when the plugin is enabled (after onLoad). False discards. */
    virtual bool onEnable() {
        return true;
    }
    /** @brief Called on disable (/plugins reload, shutdown). */
    virtual void onDisable() {}

    /** @brief The live server facade (real managers/worlds/players inside);
     *  valid for the whole plugin lifetime. */
    Server* getServer() const {
        return server_;
    }
    /** @brief The plugin's own "[Name]"-prefixed logger. */
    Logger& getLogger() const {
        return *logger_;
    }
    /** @brief The plugin's config.yml (created empty on first save). */
    Config& getConfig() const {
        return *config_;
    }
    /** @brief The plugin's private data folder (data_pl/<plugin>). */
    const std::string& getDataFolder() const {
        return dataFolder_;
    }

    /** @brief Descriptor name (file stem when the descriptor left it empty). */
    const std::string& getName() const {
        return name_;
    }
    /** @brief Descriptor version ("" when unset). */
    const std::string& getVersion() const {
        return version_;
    }
    /** @brief Descriptor author ("" when unset). */
    const std::string& getAuthor() const {
        return author_;
    }

    /** @brief True between successful onEnable() and onDisable(). */
    bool isEnabled() const {
        return enabled_;
    }

    /** @brief The PluginBase backend owning this object (registry owner tag). */
    void* getBackend() const {
        return backend_;
    }

  private:
    friend class ::cursestone::plugin::SdkPlugin;

    // The PluginBase backend that owns this object; the registries use
    // it as the CommandMap owner tag so reload/shutdown walk the same
    // pointer the PluginManager tracks.
    void* backend_ = nullptr;
    Server* server_ = nullptr;
    Logger* logger_ = nullptr;
    Config* config_ = nullptr;
    std::string dataFolder_;
    std::string name_;
    std::string version_;
    std::string author_;
    bool enabled_ = false;
};

} // namespace cs

// ---- registration macros ----
//
// CS_PLUGIN(Class, Name, Version, Author)
//   The plugin has no dependencies.
//
// CS_PLUGIN_DEPENDS(Class, Name, Version, Author, Depend, SoftDepend, LoadBefore)
//   Full form: the three dependency arguments are PARENTHESIZED lists of
//   plugin names (may be ()). The parentheses are what lets one argument
//   carry several names — a macro argument splits on top-level commas
//   only, and parens protect them (braces do NOT, which is why the old
//   braced form could only ever carry one name):
//
//     CS_PLUGIN_DEPENDS(Economy, "Economy", "2.1.0", "You",
//                       ("Teleport", "Bank"),    // hard: refuse without them
//                       ("ChatChannels"),        // soft: order when present
//                       ("Motd"))                // Motd loads after Economy
//
//   Each list becomes a cs::PluginStringList whose backing array has
//   static storage duration: the initializer_list binds to a static
//   object, which extends the backing array's lifetime exactly like a
//   bound reference ([dcl.init.list]) — the pointers the descriptor
//   stores stay valid for the program's lifetime, on every compiler
//   and every CRT configuration.
//
// Both macros export the two CS_API entry symbols the server looks up
// after dlopen (cursestone_plugin_desc / cursestone_plugin_create).
#define CS_DESC_LIST(LIT) CS_DESC_LIST_UNWRAP LIT
#define CS_DESC_LIST_UNWRAP(...)                                                           \
    [] {                                                                                   \
        static const std::initializer_list<const char*> cs_list_ = {__VA_ARGS__};          \
        return cs::PluginStringList{cs_list_.begin(), (uint32_t)cs_list_.size()};          \
    }()

#define CS_PLUGIN_INTERNAL(Class, Name, Version, Author, Depend, SoftDepend, LoadBefore)   \
    extern "C" CS_PLUGIN_EXPORT const cs::PluginDescriptor* cursestone_plugin_desc(void) { \
        static const cs::PluginDescriptor desc{                                            \
            Name, Version, Author, CURSESTONE_API, CS_DESC_LIST(Depend),                   \
            CS_DESC_LIST(SoftDepend), CS_DESC_LIST(LoadBefore),                            \
            CURSESTONE_ABI_HASH, CS_CRT_FLAGS};                                            \
        return &desc;                                                                      \
    }                                                                                      \
    extern "C" CS_PLUGIN_EXPORT cs::Plugin* cursestone_plugin_create(void) {               \
        return new Class();                                                                \
    }

#define CS_PLUGIN(Class, Name, Version, Author)                                            \
    CS_PLUGIN_INTERNAL(Class, Name, Version, Author, (), (), ())

#define CS_PLUGIN_DEPENDS(Class, Name, Version, Author, Depend, SoftDepend, LoadBefore)    \
    CS_PLUGIN_INTERNAL(Class, Name, Version, Author, Depend, SoftDepend, LoadBefore)
