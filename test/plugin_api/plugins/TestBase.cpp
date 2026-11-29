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

// TestBase — plugin_api test plugin, no dependencies.
//
// The loader's marker lines make its lifecycle observable from the
// server log (the test driver greps them). Exercises the base class
// surface from F2 (logger, config, data folder) and the F3 facade
// (real world object, manager pointers).
#include "cursestone/Plugin.h"
#include "world/World.h" // deep access: World::name() on the real object

namespace {
class TestBasePlugin : public cs::Plugin {
  public:
    bool onLoad() override {
        getLogger().info("onLoad: dataFolder=%s", getDataFolder().c_str());
        getConfig().set("greeting", "hello from the base plugin");
        getConfig().setInt("answer", 42);
        getConfig().setBool("flag", true);
        if (!getConfig().save())
            getLogger().warn("config.yml save failed");
        return true;
    }

    bool onEnable() override {
        // Round-trip: read back what onLoad stored (fresh load of the
        // file, not the in-memory map) and log it for the driver.
        getConfig().reload();
        getLogger().info("enabled: config.greeting=%s answer=%d flag=%d",
                         getConfig().get("greeting", "?").c_str(),
                         getConfig().getInt("answer", -1),
                         getConfig().getBool("flag", false) ? 1 : 0);
        // F3 surface: the facade hands out REAL objects. The default
        // world pointer proves world access without strings; the manager
        // pointers prove the manager surface resolves.
        if (auto* w = getServer()->getDefaultWorld())
            getLogger().info("f3: defaultWorld=%s worlds=%zu",
                             w->name().c_str(), getServer()->getWorlds().size());
        getLogger().info("f3: tps=%d tick=%llu players=%zu",
                         getServer()->getTps(), getServer()->getCurrentTick(),
                         getServer()->getOnlinePlayers().size());
        return true;
    }

    void onDisable() override {
        getLogger().info("disabled");
    }
};
} // namespace

CS_PLUGIN(TestBasePlugin, "TestBase", "1.0.0", "CurseStoneCI")
