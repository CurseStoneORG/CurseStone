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

// TestEvents — plugin_api test plugin (F4): priorities, cancellation,
// ignoreCancelled and a plugin-defined custom event.
//
// The driver greps the log lines; every assertion the harness makes is
// printed here as a marker.
#include "cursestone/Plugin.h"
#include "event/EventManager.h"
#include "event/EventPriority.h"
#include "event/Cancellable.h"
#include "event/plugin/PluginEnableEvent.h"

namespace {

// A plugin-defined event: derives from the real Event base and rides
// the same type-dispatched bus as every core event.
struct PingEvent : public cursestone::event::Event {
    int counter = 0;
    bool cancelledByLowest = false;
    const std::string& eventName() const override {
        static std::string n = "PingEvent";
        return n;
    }
};

// A cancellable plugin-defined event for the ignoreCancelled probe.
struct CancellablePing : public cursestone::event::Event,
                         public cursestone::event::Cancellable {
    const std::string& eventName() const override {
        static std::string n = "CancellablePing";
        return n;
    }
};

class TestEventsPlugin : public cs::Plugin {
  public:
    bool onLoad() override {
        auto& em = cursestone::event::EventManager::get();
        using cursestone::event::EventPriority;

        // Priority ladder on the custom event: LOWEST runs first and
        // increments; HIGH must observe that LOWEST already ran; MONITOR
        // must observe both.
        em.listen<PingEvent>(this,
                             [this](PingEvent& e) {
                                 e.counter += 1;
                                 getLogger().info("lowest saw counter=%d", e.counter);
                             },
                             EventPriority::LOWEST);
        em.listen<PingEvent>(
            this,
            [this](PingEvent& e) {
                getLogger().info("high saw counter=%d (expected 1)", e.counter);
                highSawLowest_ = (e.counter == 1);
                e.counter += 10;
            },
            EventPriority::HIGH);
        em.listen<PingEvent>(
            this,
            [this](PingEvent& e) {
                getLogger().info("monitor saw final=%d (expected 11)", e.counter);
                monitorSawFinal_ = (e.counter == 11);
            },
            EventPriority::MONITOR);

        // ignoreCancelled probe: LOWEST cancels, the ignoreCancelled
        // listener must never run.
        em.listen<CancellablePing>(
            this,
            [](CancellablePing& e) { e.setCancelled(); },
            EventPriority::LOWEST);
        em.listen<CancellablePing>(
            this,
            [this](CancellablePing&) { ignoreSkipped_ = false; },
            EventPriority::HIGH, /*ignoreCancelled=*/true);
        ignoreSkipped_ = true;

        // Core lifecycle events ride the same bus: watch the other test
        // plugin enable and log it (order proof for the driver).
        em.listen<cursestone::event::plugin::PluginEnableEvent>(
            this,
            [this](cursestone::event::plugin::PluginEnableEvent& e) {
                getLogger().info("saw PluginEnable: %s (%s)", e.name.c_str(), e.kind);
                if (e.name == "TestDep")
                    sawDepEnable_ = true;
            },
            EventPriority::MONITOR);
        return true;
    }

    bool onEnable() override {
        // Fire the custom events through the same bus the core uses.
        PingEvent ping;
        cursestone::event::EventManager::get().call(ping);
        getLogger().info("custom event done: high=%d monitor=%d", highSawLowest_ ? 1 : 0,
                         monitorSawFinal_ ? 1 : 0);

        CancellablePing cp;
        cursestone::event::EventManager::get().call(cp);
        getLogger().info("ignoreCancelled held=%d", ignoreSkipped_ ? 1 : 0);
        return true;
    }

    void onDisable() override {
        getLogger().info("disabled");
    }

  private:
    bool highSawLowest_ = false;
    bool monitorSawFinal_ = false;
    bool ignoreSkipped_ = true;
    bool sawDepEnable_ = false;
};

} // namespace

CS_PLUGIN_DEPENDS(TestEventsPlugin, "TestEvents", "1.0.0", "CurseStoneCI", {}, {}, {"TestDep"})
