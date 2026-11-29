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

// TestWrongHash — plugin_api test plugin stamped with a WRONG ABI hash.
// The loader must refuse it with the code-1010 diagnostic and never run
// any hook (the driver asserts both).
#define CURSESTONE_ABI_HASH "deadbeefdeadbeefdeadbeefdeadbeef"
#include "cursestone/Plugin.h"

namespace {
class TestWrongHashPlugin : public cs::Plugin {
  public:
    bool onLoad() override {
        // MUST NOT reach the log: the hash mismatch refuses the load
        // before any hook runs.
        getLogger().info("onLoad MUST NOT HAPPEN");
        return false;
    }
};
} // namespace

CS_PLUGIN(TestWrongHashPlugin, "TestWrongHash", "1.0.0", "CurseStoneCI")
