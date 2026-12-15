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
// PhpPlugin — PluginBase implementation for the PHP backend.
//
// Manifest: plugin.yml with the PMMP/Aquamarine field set (name, version,
// author, api, main). `main` is the ENTRY CLASS name — the loader runs
// the matching file (src/<Class/Path>.php inside the plugin folder or
// phar://.../src/<Class/Path>.php for a .phar archive), then instantiates
// the class. The class must extend CurseStone\PluginBase (the embedded
// glue class); onEnable()/onDisable() are the lifecycle hooks.
//
// Accepts two container shapes:
//   FOLDER — plugins/<Name>/ with plugin.yml + src/
//   PHAR   — plugins/<Name>.phar carrying plugin.yml + src/ (the
//            manifest is parsed by the loader-side PharFile reader; the
//            entry file executes through the phar:// stream wrapper)
//
// CALLBACKS: event handlers, scheduler tasks and command bodies are PHP
// callables stored as zvals owned by the plugin (the Lua backend stores
// registry refs). disable() drops every ref and cancels every task, so
// nothing fires past the plugin's life. Invocations check
// isEnabled() first and count consecutive failures (E1012 auto-disable
// breaker, same model as the Lua plugin breaker).
#pragma once
#include "cursestone/CsExport.h"
#include "plugin/core/PluginBase.h"
#include "plugin/support/PharFile.h"
#include "plugin/backends/php/PhpEngine.h"
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace cursestone::plugin {

class CS_API PhpPlugin : public PluginBase {
  public:
    /** @brief Maximum consecutive failed invocations before the plugin
     *  auto-disables (the Lua backend's plugin-max-errors default). */
    static constexpr int kMaxErrors = 10;

    // path is the plugin folder or the .phar file; dataRoot the shared
    // plugin-data directory.
    PhpPlugin(std::string path, std::string dataRoot);
    ~PhpPlugin() override;

    bool load() override;   // Manifest + engine + main class instance.
    bool enable() override; // Runs onEnable().
    void disable() override; // Runs onDisable(), drops listeners/tasks/callbacks.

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
        return "php";
    }

    // Folder path (folder plugins) or archive path (phar plugins).
    const std::string& path() const {
        return path_;
    }
    bool isPhar() const {
        return isPhar_;
    }
    const PharFile& phar() const {
        return phar_;
    }
    const std::string& dataDir() const {
        return dataDir_;
    }
    const std::string& resourcesDir() const {
        return resourcesDir_;
    }
    const std::string& apiVersion() const {
        return api_;
    }

    // Callback storage (ownership mirrors the Lua registry refs).
    void addCallback(zval* callable);
    void dropCallbacks();
    size_t callbacksSize() const {
        return callbacks_.size();
    }
    /** @brief Invokes one stored callable; false on a failure (the
     *  error is already logged and counted). */
    bool invoke(zval* callable);
    /** @brief Copies @p callable and invokes the copy. */
    bool invokeCopy(zval* callable);
    /** @brief Invokes the stored callable at @p slot with arguments. */
    void invokeSlot(size_t slot, uint32_t nargs, zval* params);

    // Scheduler task bookkeeping (task id -> callback slot).
    void addTask(uint64_t id, size_t callbackSlot);
    void cancelTask(uint64_t id);
    void cancelAllTasks();

  private:
    bool loadManifest();
    bool ensureDataDir();
    bool executeMain();
    bool callHook(const char* method, bool reportDiag);
    bool invokeCallable(zval* callable, uint32_t nargs, zval* params);

    std::string path_;         // folder or archive path
    std::string folderKey_;    // data_pl identity (folder or file stem)
    std::string dataRoot_;
    std::string dataDir_;
    std::string resourcesDir_;
    std::string name_;
    std::string version_ = "?";
    std::string author_;
    std::string api_;
    std::string mainClass_;
    bool isPhar_ = false;
    PharFile phar_;
    bool enabled_ = false;
    bool engineAcquired_ = false;

    zval mainObject_{};
    std::vector<zval> callbacks_;
    std::unordered_map<uint64_t, size_t> tasks_;
    int consecutiveErrors_ = 0;
    bool breakerTripped_ = false;
    bool inDisable_ = false;
};

} // namespace cursestone::plugin
