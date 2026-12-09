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

// Server — the PMMP-style entry object a plugin gets from
// cs::Plugin::getServer().
//
// It is a THIN FACADE over the real cursestone::Server singleton: every
// accessor hands back the real core object (PluginManager*, EventManager*,
// CommandMap*, ServerScheduler*) or the real game objects (World*,
// Player*) — no string-keyed shadow layer, no copies. A plugin keeps the
// pointer it got and calls the exported members of the real classes
// directly (they are CS_API-marked); deep access beyond this facade
// means including the core header of the class and calling it, which is
// supported on purpose ("no limits").
//
// All of it is main-thread only (plugin hooks already run there); the
// world accessors return borrowed pointers that die with the world.
#pragma once

#include "CsExport.h"
#include "Forward.h"

#include <string>
#include <vector>

namespace cs {

class Plugin;

/**
 * @brief A copied-out skin pair: the skin identifier plus the raw RGBA
 *        bytes the login packet decoded.
 *
 * @details Unlike cursestone::PlayerSkinView (a view into the player's
 *          own storage), both fields are value copies, so the result
 *          stays valid after the call without lifetime caveats.
 */
struct CS_API PlayerSkin {
    std::string id;   ///< The skin's identifier (e.g. "Standard_Custom").
    std::string data; ///< The raw RGBA skin bytes (64x32x4 or 64x64x4).
};

class CS_API Server {
  public:
    /** @brief Not constructed by plugins: Plugin::getServer() hands it out. */
    explicit Server(cursestone::Server* raw);

    // ---- managers ----
    /** @brief The live plugin manager (find/list plugins, reload). */
    cursestone::plugin::PluginManager* getPluginManager() const;
    /** @brief The main-thread server scheduler. */
    cursestone::scheduler::ServerScheduler* getScheduler() const;
    /** @brief The command map (register/override/dispatch). */
    cursestone::CommandMap* getCommandMap() const;
    /** @brief The server-wide event bus. */
    cursestone::event::EventManager* getEventManager() const;

    // ---- worlds (real objects, never strings) ----
    /** @brief The default (spawn) world, or nullptr before boot completes. */
    cursestone::world::World* getDefaultWorld() const;
    /** @brief Borrowed pointers to every loaded world. */
    std::vector<cursestone::world::World*> getWorlds() const;
    /** @brief The loaded world with that name, or nullptr. */
    cursestone::world::World* getWorld(const std::string& name) const;
    /**
     * @brief Loads (or returns the existing) world; registers it in the
     *        manifest so it reloads after restarts.
     * @return A borrowed world pointer, or nullptr on failure.
     */
    cursestone::world::World* loadWorld(const std::string& name,
                                        const std::string& generator, long long seed = 0);
    /** @brief Unloads a world (players move to the default one); false on failure. */
    bool unloadWorld(const std::string& name);

    // ---- players (real objects, never strings) ----
    /** @brief The online player with that exact name, or nullptr. */
    cursestone::Player* getPlayer(const std::string& name) const;
    /** @brief Snapshot of every online player (safe across ticks). */
    std::vector<cursestone::Player*> getOnlinePlayers() const;
    /**
     * @brief The online player's skin pair, copied out of the player's
     *        own storage so it stays valid after the call.
     * @param name Player name, matched case-insensitively like the Lua
     *        player surface.
     * @return The skin pair; both strings empty when no online player
     *         answers to that name.
     */
    PlayerSkin getSkin(const std::string& name) const;

    // ---- inter-plugin (F7) ----
    /** @brief The LIVE class-based plugin with that name (case-sensitive,
     *  the descriptor name), or nullptr. Lua and legacy C ABI plugins are
     *  not cs::Plugin objects — they are reachable through
     *  getPluginManager()->find(name) instead. */
    Plugin* getPlugin(const std::string& name) const;

    // ---- misc surface ----
    /** @brief Chat line to every connected player. */
    void broadcast(const std::string& msg) const;
    /** @brief Tip line to every connected player. */
    void broadcastTip(const std::string& msg) const;
    /** @brief Popup line to every connected player. */
    void broadcastPopup(const std::string& msg) const;
    /** @brief Runs "/line" as the console; false when the command failed. */
    bool dispatchCommand(const std::string& line) const;
    /** @brief Configured MOTD. */
    std::string getMotd() const;
    /** @brief The bind address the RakNet listener accepts on. */
    std::string getIp() const;
    /** @brief The UDP port the RakNet listener accepts on. */
    int getPort() const;
    /** @brief Configured maximum player count. */
    int getMaxPlayers() const;
    /** @brief Rolling TPS (0..20) and mean tick cost in milliseconds. */
    int getTps() const;
    double getMspt() const;
    /** @brief Server uptime in ticks (20 per second of running time). */
    unsigned long long getCurrentTick() const;
    /** @brief The world difficulty (0 peaceful .. 3 hard). */
    int getDifficulty() const;
    /** @brief Sets the world difficulty and re-syncs every connected client. */
    void setDifficulty(int difficulty) const;
    /** @brief The gamemode new players spawn into (0 survival .. 3 spectator). */
    int getDefaultGamemode() const;
    /** @brief Stops the server: players are disconnected and worlds saved. */
    void shutdown() const;

  private:
    cursestone::Server* raw_;
};

} // namespace cs
