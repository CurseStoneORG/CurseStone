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

// TestDep — plugin_api test plugin with a HARD dependency on TestBase.
// Exports a named service (F7) other plugins look up.
//
// The dependency-ordering proof: this plugin sits alphabetically BEFORE
// TestBase.so in the scan order, so "TestDep enabled" landing after
// "TestBase enabled" in the server log can only come from the
// dependency graph, not from the alphabetical default.
#include "cursestone/Plugin.h"
#include "cursestone/Registries.h"
#include <memory>

namespace {
class TestDepPlugin : public cs::Plugin {
  public:
    bool onLoad() override {
        // Runs only when the graph resolved TestBase first.
        getLogger().info("onLoad: dependency TestBase resolved");
        // Export a service (F7): an int answer, type-erased on the wire.
        auto answer = std::make_shared<int>(42);
        bool ok = cs::registries::registerService(this, "testdep.answer", answer);
        getLogger().info("service exported=%d", ok ? 1 : 0);
        return true;
    }

    bool onEnable() override {
        getLogger().info("enabled after dependency");
        return true;
    }

    void onDisable() override {
        getLogger().info("disabled");
    }
};
} // namespace

// Multi-entry softdepend proves the paren-list form carries several
// names in one argument; neither plugin exists, so ordering is a no-op.
CS_PLUGIN_DEPENDS(TestDepPlugin, "TestDep", "1.0.0", "CurseStoneCI", ("TestBase"),
                  ("NoSuchPlugin", "AlsoMissing"), ())
