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

// TestThrow — F15.3 cross-boundary exception test.
//
// Proves that the C++ exception machinery (unwinding, std::exception
// typeinfo matching, std::function closure state) works between the
// server core and an external plugin — in the monolithic build the core
// lives INSIDE the CurseStone executable and every SDK symbol the plugin
// references resolves against the executable at dlopen time.
//
// Three markers the driver greps:
//   1. a plugin listener throws std::runtime_error; the exception unwinds
//      through the CORE's HandlerList::dispatch frame (inside the
//      executable) and the core's catch (const std::exception&) matches
//      it — typeinfo consistency across the boundary;
//   2. the listeners AFTER the throwing one still ran (the core's
//      per-listener isolation held);
//   3. the plugin's own onEnable then throws, and the SERVER's
//      SdkPlugin::enable catch matches it too (hook boundary), after
//      which the plugin is discarded — it must never reach "enabled".
//
// Note (documented in progress.md): the core never throws by design
// (zero throw statements in src/**.cpp — hooks and listeners never
// propagate), so the "server throws into a plugin catch" direction has
// no real trigger; both catch SITES that receive plugin-thrown
// exceptions are exercised instead, plus plugin-side RTTI against core
// classes (dynamic_cast on the core Cancellable base).
#include "cursestone/Plugin.h"
#include "event/EventManager.h"
#include "event/EventPriority.h"
#include "event/Cancellable.h"

#include <stdexcept>

namespace {

// A plugin-defined event that also rides the core's Cancellable
// interface: the core's dispatch dynamic_casts every event to
// Cancellable, and this listener dynamic_casts it back — both sides of
// the RTTI boundary in one struct.
struct ThrowEvent : public cursestone::event::Event,
                    public cursestone::event::Cancellable {
    const std::string& eventName() const override {
        static std::string n = "ThrowEvent";
        return n;
    }
};

class TestThrowPlugin : public cs::Plugin {
  public:
    bool onLoad() override {
        auto& em = cursestone::event::EventManager::get();
        using cursestone::event::EventPriority;

        // Runs first: proves plugin-side RTTI against a CORE class (the
        // typeinfo for cursestone::event::Cancellable lives in the
        // server; the plugin's reference must resolve to it).
        em.listen<ThrowEvent>(
            this,
            [](ThrowEvent& e) {
                bool cancellable = dynamic_cast<cursestone::event::Cancellable*>(&e) != nullptr;
                getLoggerStatic().info("throw-listener before-boom ran cancellable=%d",
                                       cancellable ? 1 : 0);
            },
            EventPriority::LOWEST);

        // The thrower: unwinds out of this lambda through the core's
        // dispatch frame (inside the executable in monolithic mode).
        em.listen<ThrowEvent>(
            this,
            [](ThrowEvent&) {
                throw std::runtime_error("cross-boundary-boom");
            },
            EventPriority::HIGH);

        // Runs last: proves the core's per-listener isolation kept the
        // rest of the chain alive after the exception.
        em.listen<ThrowEvent>(
            this,
            [](ThrowEvent&) {
                getLoggerStatic().info("throw-listener after-boom ran");
            },
            EventPriority::MONITOR);
        return true;
    }

    bool onEnable() override {
        // 1. The exception crosses the boundary: thrown in plugin code,
        //    caught by the core's HandlerList (the log line is the core
        //    catch's own message naming the plugin's what()).
        ThrowEvent ev;
        cursestone::event::EventManager::get().call(ev);
        getLogger().info("plugin saw dispatch return (core isolated the throw)");

        // 2. Vice boundary: the hook itself throws, the SERVER's
        //    SdkPlugin::enable catch receives it, logs the actionable
        //    line and discards this plugin. Nothing after this runs.
        throw std::runtime_error("hook-boom");
    }

    static cs::Logger& getLoggerStatic() {
        // The listeners have no instance pointer (they are stateless
        // lambdas): route through the singleton facade's logger of the
        // plugin registered under this name.
        static cs::Logger log("TestThrow");
        return log;
    }
};

} // namespace

CS_PLUGIN(TestThrowPlugin, "TestThrow", "1.0.0", "CurseStoneCI")
