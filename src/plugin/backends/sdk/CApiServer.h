// SPDX-License-Identifier: LGPL-3.0-or-later
/*
 _____                     _____ _
/  __ \                   /  ___| |
| |   | | | '__/ __|/ _ \`--. \ __/ _ \| '_ \ /  ___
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
// CApiServer — server-side implementation of the pure C plugin API
// (include/cursestone/cursestone_api.h).
//
// cApiServerTable() builds the ONE static CsServerApi: size stamped with
// sizeof of this header set, versionMajor/versionMinor parsed from
// CURSESTONE_API, and every field a trampoline into the real server
// classes. Trampolines run on the main thread and guard every call with
// try/catch, so a plugin exception never unwinds the server.
//
// Handles: CsPlayer*/CsWorld* point at small generation-stamped boxes
// owned by the plugin's CApiContext. Generations come from
// plugin::Handles<T> — the same registry the Lua surface uses — so the
// teardown invalidation wired into the core (player quit, world unload,
// entity despawn) expires C-API handles as well.
//
// CApiContext is the per-plugin state; the CsPlugin* plugins receive is
// this object, opaque on their side. It owns the lifecycle callbacks and
// serves as the owner tag for event listeners. Commands register with
// the owning SdkPlugin so PluginManager's owner-based cleanup finds
// them.
#pragma once
#include "cursestone/cursestone_api.h"
#include "cursestone/Logger.h"
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

namespace cursestone {
class Player;
namespace world {
class World;
}
} // namespace cursestone

namespace cursestone::plugin {

class SdkPlugin;

/** @brief What cursestone_plugin_entry() answered when invoked. */
enum class CApiEntryResult {
    Accepted,      /**< Callbacks were filled; the API major matched. */
    MajorMismatch, /**< The entry rejected this server's API major. */
    Failed         /**< The entry threw or could not be called. */
};

/** @brief The server-side payload behind one player or world handle:
 *  the raw object pointer plus the generation recorded when the handle
 *  was handed out. A generation mismatch on the next use means the
 *  object is gone. */
template <typename T>
struct CsHandleBox {
    T* raw = nullptr;
    uint64_t generation = 0;
};

/** @brief The server-side state of one C-API plugin: lifecycle
 *  callbacks from the entry point, tracked scheduler tasks and the
 *  handle boxes this plugin handed out. */
class CApiContext {
  public:
    CApiContext(SdkPlugin* owner, std::string name);
    ~CApiContext();

    CApiContext(const CApiContext&) = delete;
    CApiContext& operator=(const CApiContext&) = delete;

    /**
     * @brief Calls the plugin's cursestone_plugin_entry and stores the
     *        callbacks it fills.
     *
     * @param entrySym The address of the plugin's cursestone_plugin_entry.
     * @return Accepted when the callbacks were filled, MajorMismatch
     *         when the entry returned 0, Failed when it threw or the
     *         symbol was missing.
     */
    CApiEntryResult invokeEntry(const void* entrySym);

    /**
     * @brief Runs the plugin's onLoad callback.
     *
     * @return True when the hook is absent or returned nonzero.
     */
    bool runOnLoad();

    /**
     * @brief Runs the plugin's onEnable callback.
     *
     * @return True when the hook is absent or returned nonzero.
     */
    bool runOnEnable();

    /** @brief Runs the plugin's onDisable callback and cancels every
     *  task this plugin still owns. */
    void runOnDisable();

    /** @brief Records a scheduled task id owned by this plugin. */
    void addTask(uint64_t id);

    /** @brief Cancels one scheduled task and stops tracking it. */
    void cancelTask(uint64_t id);

    SdkPlugin* owner() const {
        return owner_;
    }
    const std::string& name() const {
        return name_;
    }
    cs::Logger* logger() const {
        return logger_.get();
    }

    /**
     * @brief Returns the plugin's handle box for the player, creating
     *        it when this player was not handed out before.
     *
     * @param raw The live player object.
     * @return The box carrying the raw pointer and its current
     *         generation.
     */
    CsHandleBox<Player>* playerHandle(Player* raw);

    /**
     * @brief Returns the plugin's handle box for the world, creating
     *        it when this world was not handed out before.
     *
     * @param raw The live world object.
     * @return The box carrying the raw pointer and its current
     *         generation.
     */
    CsHandleBox<cursestone::world::World>* worldHandle(cursestone::world::World* raw);

  private:
    SdkPlugin* owner_;
    std::string name_;
    std::unique_ptr<cs::Logger> logger_;
    CsPluginCallbacks cb_{};
    std::unordered_set<uint64_t> tasks_;
    std::vector<std::unique_ptr<CsHandleBox<Player>>> players_;
    std::vector<std::unique_ptr<CsHandleBox<cursestone::world::World>>> worlds_;
};

/** @brief The one static CsServerApi table every C plugin receives:
 *  versioned, append-only, every field a trampoline into the real
 *  server classes. */
const CsServerApi* cApiServerTable();

} // namespace cursestone::plugin
