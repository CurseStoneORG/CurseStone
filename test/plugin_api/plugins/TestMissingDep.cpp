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

// TestMissingDep — plugin_api test plugin whose hard dependency does
// not exist. The loader must refuse it with the code-1009 diagnostic
// and never run any of its hooks.
#include "cursestone/Plugin.h"

namespace {
class TestMissingDepPlugin : public cs::Plugin {
  public:
    bool onLoad() override {
        // MUST NOT reach the log: the missing-dependency refusal happens
        // before any hook runs.
        getLogger().info("onLoad MUST NOT HAPPEN");
        return false;
    }
};
} // namespace

CS_PLUGIN_DEPENDS(TestMissingDepPlugin, "TestMissingDep", "1.0.0", "CurseStoneCI",
                  ("NoSuchPlugin"), (), ())
