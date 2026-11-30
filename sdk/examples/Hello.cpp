/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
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

// Hello — the portable-SDK example (F16). The minimal shape of a native
// CurseStone plugin: subclass cs::Plugin, override the hooks you need,
// stamp the descriptor with CS_PLUGIN. Build it from the SDK folder
// with one command and NO CMake:
//
//   sh build.sh examples/Hello.cpp -o Hello.so     (Linux / Termux)
//   build.bat examples\Hello.cpp -o Hello.dll      (Windows)
//
// Drop the produced binary into the server's plugins/ folder.
#include "cursestone/Plugin.h"
#include "cursestone/core/world/World.h"

class HelloPlugin : public cs::Plugin {
  public:
    bool onLoad() override {
        getLogger().info("onLoad: built from the portable SDK (server API %s)",
                         CURSESTONE_API);
        return true;
    }

    bool onEnable() override {
        auto* world = getServer()->getDefaultWorld();
        getLogger().info("enabled: default world is %s",
                         world ? world->name().c_str() : "(none)");
        return true;
    }

    void onDisable() override {
        getLogger().info("disabled");
    }
};

CS_PLUGIN(HelloPlugin, "Hello", "1.0.0", "CurseStoneORG")
