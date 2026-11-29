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

// HelloCpp — the class-based successor of HelloNative (the legacy C ABI
// v1 example). Same feature set, PMMP-style surface:
//
//   - lifecycle hooks on a cs::Plugin subclass
//   - events through the real EventManager (priority + ignoreCancelled)
//   - a subclassed Command registered through cs::registries
//   - a custom entity type through the shared registry
//   - a repeating scheduler task through the real ServerScheduler
//
// Build: the cursestone-example-cpp target (or any plugin project that
// links cursestone::sdk). Drop the produced HelloCpp.so into plugins/.
#include "cursestone/Plugin.h"
#include "cursestone/Registries.h"
#include "cursestone/core/event/EventManager.h"
#include "cursestone/core/event/EventPriority.h"
#include "cursestone/core/event/player/PlayerJoinEvent.h"
#include "cursestone/core/event/player/PlayerChatEvent.h"
#include "cursestone/core/event/plugin/PluginEnableEvent.h"
#include "cursestone/core/scheduler/ServerScheduler.h"
#include "cursestone/core/scheduler/CallbackTask.h"
#include "cursestone/core/command/Command.h"
#include "cursestone/core/command/CommandSender.h"
#include "cursestone/core/Player.h"
#include <cstdio>
#include <memory>

namespace {

// The class-based migration example: every hook logs a marker the
// plugin_api driver greps, so the example doubles as a live check.
class HelloCppPlugin : public cs::Plugin {
  public:
    bool onLoad() override {
        getLogger().info("onLoad: server API %s, data dir %s", CURSESTONE_API,
                         getDataFolder().c_str());

        // Custom entity type through the shared registry (consulted by
        // spawnMob AND the Lua world:spawnEntity path).
        cs::registries::registerEntityType(this, 92, "hellocpp_bot", {}, 30.0f);

        // Events through the real bus. MONITOR observers see the final
        // state of every event.
        auto* em = getServer()->getEventManager();
        em->listen<cursestone::event::player::PlayerJoinEvent>(
            this,
            [this](cursestone::event::player::PlayerJoinEvent& ev) {
                getLogger().info("PlayerJoin: %s",
                                 ev.player ? ev.player->getName().c_str() : "");
            },
            cursestone::event::EventPriority::MONITOR);
        em->listen<cursestone::event::player::PlayerChatEvent>(
            this,
            [this](cursestone::event::player::PlayerChatEvent& ev) {
                getLogger().info("PlayerChat: %s said \"%s\"",
                                 ev.player ? ev.player->getName().c_str() : "",
                                 ev.message.c_str());
            },
            cursestone::event::EventPriority::MONITOR);
        em->listen<cursestone::event::plugin::PluginEnableEvent>(
            this,
            [this](cursestone::event::plugin::PluginEnableEvent& ev) {
                getLogger().debug("PluginEnable: %s (%s)", ev.name.c_str(), ev.kind);
            },
            cursestone::event::EventPriority::MONITOR);
        return true;
    }

    bool onEnable() override {
        // A subclassed command through the registries surface.
        class StatusCommand : public cursestone::Command {
          public:
            explicit StatusCommand(cs::Plugin* owner)
                : Command("hcpp", "HelloCpp status", "/hcpp"), owner_(owner) {
            }
            bool execute(cursestone::CommandSender* sender, const std::string&,
                         const std::vector<std::string>&) override {
                auto* srv = owner_->getServer();
                char buf[192];
                std::snprintf(buf, sizeof(buf), "TPS %d | MSPT %.2f | tick %llu",
                              srv->getTps(), srv->getMspt(), srv->getCurrentTick());
                sender->sendMessage(buf);
                return true;
            }

          private:
            cs::Plugin* owner_;
        };
        cs::registries::registerCommand(this, std::make_unique<StatusCommand>(this));

        // Repeating heartbeat (100 ticks = 5 s) through the real
        // scheduler; onDisable cancels it because the plugin owns the id.
        heartbeatId_ = getServer()->getScheduler()->scheduleSync(
            std::make_shared<cursestone::scheduler::CallbackTask>([this] { heartbeat(); }), 0, 100);
        getLogger().info("enabled: /hcpp is live");
        return true;
    }

    void onDisable() override {
        if (heartbeatId_)
            getServer()->getScheduler()->cancel(heartbeatId_);
        getLogger().info("disabled");
    }

  private:
    void heartbeat() {
        char buf[160];
        std::snprintf(buf, sizeof(buf), "heartbeat: TPS %d MSPT %.2f", getServer()->getTps(),
                      getServer()->getMspt());
        getLogger().debug("%s", buf);
    }

    uint64_t heartbeatId_ = 0;
};

} // namespace

CS_PLUGIN(HelloCppPlugin, "HelloCpp", "1.0.0", "CurseStoneORG")
