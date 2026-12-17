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
// PhpRuntime — the process-wide PHP 8.3 engine behind the PHP plugin
// backend (sapi/embed, linked statically into the core).
//
// The engine is shared by every PHP plugin (one Zend runtime, like the
// PMMP/Aquamarine plugin family) while every PLUGIN keeps its own
// context object, mirroring the Lua backend's per-plugin lua_State
// lifecycle where it matters: engine startup follows the first PHP
// plugin load, shutdown follows the last release (/plugins reload and
// server shutdown recycle it cleanly).
//
// THREADING: the whole PHP surface runs on the main thread — the same
// contract the Lua surface and the C API already follow. No lock here.
//
// SANDBOX: PHP plugins run with the runtime's normal capabilities (the
// PMMP trust model): a plugin author ships executable code, so the
// operator trusts the .phar/.folder like a native plugin. The data.*
// and plugin resource paths stay sanitized server-side; raw PHP file
// functions are unrestricted.
#pragma once
#include "cursestone/CsExport.h"
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>

namespace cursestone {
namespace entity {
class Entity;
}
} // namespace cursestone

namespace cursestone::plugin {

class PhpPlugin;

class CS_API PhpRuntime {
  public:
    static PhpRuntime& get();

    PhpRuntime(const PhpRuntime&) = delete;
    PhpRuntime& operator=(const PhpRuntime&) = delete;

    /** @brief Acquires the engine for one more PHP plugin; starts it on
     *  the first acquisition. False leaves @p err with the reason. */
    bool acquire(std::string& err);

    /** @brief Releases one plugin's engine reference; shuts the engine
     *  down when the count reaches zero. */
    void release();

    bool running() const {
        return users_ > 0;
    }

    /** @brief The plugin whose code is executing right now (the context
     *  the cs_* primitives resolve). */
    PhpPlugin* current() const {
        return current_;
    }
    void setCurrent(PhpPlugin* plugin) {
        current_ = plugin;
    }

    /** @brief Registers an Entity object under a generation-stamped
     *  integer handle (the PHP side never sees raw pointers). */
    int64_t makeEntityHandle(const std::shared_ptr<entity::Entity>& entity);

    /** @brief Resolves an entity handle; null when stale or unknown (the
     *  same generation registry the Lua handles use). */
    std::shared_ptr<entity::Entity> entityFromHandle(int64_t handle);

  private:
    PhpRuntime() = default;

    bool startEngine(std::string& err);
    void stopEngine();

    int users_ = 0;
    PhpPlugin* current_ = nullptr;
    struct EntityBox {
        std::shared_ptr<entity::Entity> obj;
        uint64_t generation = 0;
    };
    std::unordered_map<int64_t, EntityBox> entities_;
    int64_t nextEntityId_ = 0;
};

} // namespace cursestone::plugin
