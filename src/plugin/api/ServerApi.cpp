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

// ServerApi — implementation of the cs::Server facade. One delegation
// per method to the real cursestone::Server singleton; nothing is
// cached, so a /worlds command or a plugin-driven load shows up here
// immediately.
#include "cursestone/Server.h"
#include "Player.h"
#include "Server.h"
#include "command/CommandMap.h"
#include "command/ConsoleCommandSender.h"
#include "event/EventManager.h"
#include "plugin/PluginManager.h"
#include "plugin/backends/sdk/SdkPlugin.h"
#include "scheduler/ServerScheduler.h"
#include "world/World.h"

namespace cs {

Server::Server(cursestone::Server* raw) : raw_(raw) {}

cursestone::plugin::PluginManager* Server::getPluginManager() const {
    return &cursestone::plugin::PluginManager::get();
}

cursestone::scheduler::ServerScheduler* Server::getScheduler() const {
    return &cursestone::scheduler::ServerScheduler::get();
}

cursestone::CommandMap* Server::getCommandMap() const {
    return raw_->getCommandMap();
}

cursestone::event::EventManager* Server::getEventManager() const {
    return &cursestone::event::EventManager::get();
}

cursestone::world::World* Server::getDefaultWorld() const {
    return raw_->getDefaultWorld();
}

std::vector<cursestone::world::World*> Server::getWorlds() const {
    return raw_->getWorlds();
}

cursestone::world::World* Server::getWorld(const std::string& name) const {
    return raw_->getWorldByName(name);
}

cursestone::world::World* Server::loadWorld(const std::string& name,
                                            const std::string& generator, long long seed) {
    return raw_->loadWorld(name, generator, seed);
}

bool Server::unloadWorld(const std::string& name) {
    return raw_->unloadWorld(name);
}

cursestone::Player* Server::getPlayer(const std::string& name) const {
    return raw_->getPlayer(name);
}

std::vector<cursestone::Player*> Server::getOnlinePlayers() const {
    // Main-thread callers could use playersSnapshotRef(), but a plugin
    // hook is not guaranteed to sit in the broadcast/iteration paths, so
    // the thread-safe snapshot is the honest default.
    auto owned = raw_->playersSnapshot();
    std::vector<cursestone::Player*> out;
    out.reserve(owned.size());
    for (const auto& p : owned)
        out.push_back(p.get());
    return out;
}

PlayerSkin Server::getSkin(const std::string& name) const {
    // Case-insensitive resolution (getPlayerExact) keeps the facade on
    // the same lookup the Lua player surface is defined on; the pair is
    // copied so the result outlives the player object without the
    // lifetime caveats of cursestone::PlayerSkinView.
    cursestone::Player* p = raw_->getPlayerExact(name);
    if (!p)
        return PlayerSkin{};
    const auto skin = p->getPlayerSkin();
    return PlayerSkin{std::string(skin.id), std::string(skin.data)};
}

void Server::broadcast(const std::string& msg) const {
    raw_->broadcastMessage(msg);
}

void Server::broadcastTip(const std::string& msg) const {
    for (const auto& p : raw_->playersSnapshot())
        p->sendTip(msg);
}

void Server::broadcastPopup(const std::string& msg) const {
    for (const auto& p : raw_->playersSnapshot())
        p->sendPopup(msg);
}

bool Server::dispatchCommand(const std::string& line) const {
    if (line.empty())
        return false;
    cursestone::ConsoleCommandSender sender;
    cursestone::CommandMap* map = raw_->getCommandMap();
    if (!map)
        return false;
    return map->dispatch(&sender, line);
}

Plugin* Server::getPlugin(const std::string& name) const {
    // Only class-based plugins are cs::Plugin objects; the manager's
    // find() answers for every backend, the downcast narrows to the
    // class-based family and instance() hands the live object out.
    auto* base = cursestone::plugin::PluginManager::get().find(name);
    if (!base)
        return nullptr;
    auto* sdk = dynamic_cast<cursestone::plugin::SdkPlugin*>(base);
    return sdk ? sdk->instance() : nullptr;
}

std::string Server::getMotd() const {
    return raw_->getMotd();
}

std::string Server::getIp() const {
    return raw_->ip();
}

int Server::getPort() const {
    return (int)raw_->port();
}

int Server::getMaxPlayers() const {
    return raw_->maxPlayers();
}

int Server::getTps() const {
    return raw_->getTPS();
}

double Server::getMspt() const {
    return raw_->getMSPT();
}

unsigned long long Server::getCurrentTick() const {
    return raw_->getCurrentTick();
}

int Server::getDifficulty() const {
    return raw_->difficulty();
}

void Server::setDifficulty(int difficulty) const {
    raw_->setDifficulty(difficulty);
}

int Server::getDefaultGamemode() const {
    return raw_->gamemode();
}

void Server::shutdown() const {
    raw_->shutdown();
}

} // namespace cs
