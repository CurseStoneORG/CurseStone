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

// SdkPlugin — the loader backend for class-based native plugins: a bare
// .so/.dll in plugins/ that exports the CS_API pair
//
//   const cs::PluginDescriptor* cursestone_plugin_desc(void);
//   cs::Plugin* cursestone_plugin_create(void);
//
// (the CS_PLUGIN macro stamps both). The descriptor is the manifest and
// carries the dependency lists the PluginManager orders loads by.
//
// LIFECYCLE: load() opens the library, validates the api claim, builds
// the plugin object and injects its context (server pointer, logger,
// config, data folder) before calling onLoad. enable()/disable()/dtor
// drive onEnable/onDisable; the dtor deletes the plugin object and
// dlclose()s the library.
//
// SAFETY: opened with RTLD_LOCAL like NativePlugin (plugins stay
// symbol-isolated from each other); every hook runs on the main thread.
#pragma once
#include "PluginBase.h"
#include "cursestone/Plugin.h"
#include <memory>
#include <string>

namespace cursestone::plugin {

class SdkPlugin : public PluginBase {
  public:
    SdkPlugin(std::string libPath, std::string dataRoot);
    ~SdkPlugin() override;

    bool load() override;    // dlopen, desc, create, inject context, onLoad.
    bool enable() override;  // cs::Plugin::onEnable.
    void disable() override; // cs::Plugin::onDisable.

    const std::string& name() const override {
        return name_;
    }
    const std::string& version() const override {
        return version_;
    }
    const std::string& author() const override {
        return author_;
    }
    bool isEnabled() const override {
        return enabled_;
    }
    const char* kind() const override {
        return "native";
    }

    /** @brief The per-plugin data folder (data_pl/<stem>). */
    const std::string& dataDir() const {
        return dataDir_;
    }

    /** @brief The plugins-folder file backing this plugin, as scanned. */
    const std::string& libPath() const {
        return libPath_;
    }

    /** @brief The live plugin object, or nullptr before load() succeeds. */
    cs::Plugin* instance() {
        return instance_.get();
    }

    // Loads and reads ONLY the descriptor of a candidate library without
    // constructing the plugin (dlopen RTLD_LAZY + dlclose). Returns false
    // when the library is not a class-based plugin (no desc symbol) or
    // cannot be opened at all. classApi distinguishes the two native
    // ABIs: true = class-based (this file), false = legacy C vtable.
    struct Peek {
        bool ok = false;
        bool classApi = false;
        std::string name;
        std::vector<std::string> depend;
        std::vector<std::string> softdepend;
        std::vector<std::string> loadBefore;
    };
    static Peek peek(const std::string& libPath);

  private:
    std::string libPath_;
    std::string stem_;
    std::string pluginsDir_;
    std::string dataRoot_;
    std::string dataDir_;
    std::string name_;
    std::string version_ = "?";
    std::string author_;

    void* lib_ = nullptr;
    const cs::PluginDescriptor* desc_ = nullptr;
    std::unique_ptr<cs::Plugin> instance_;
    std::unique_ptr<cs::Logger> logger_;
    std::unique_ptr<cs::Config> config_;
    bool enabled_ = false;
};

} // namespace cursestone::plugin
