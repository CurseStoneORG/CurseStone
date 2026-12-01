/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
| |   | | | '__/ __|/ _ \`--. \ __/ _ \| '_ \ / _ \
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

// FloatingText — the Genisys-style floating text from a native plugin.
//
//   sh build.sh examples/FloatingText.cpp -o FloatingText.so
//   build.bat examples\FloatingText.cpp -o FloatingText.dll
//
// One floating text is one invisible fake-player carrier: an
// AddPlayerPacket with the title as username plus a SetEntityDataPacket
// INVISIBLE/nametag face — never a PlayerListPacket, so the pause menu
// never shows it. Every mutation costs exactly one packet: a re-text is
// one metadata resync, a move one MovePlayerPacket. The first line is
// the title, the '\n'-separated rest is the body the client stacks below
// it. A ttlTicks > 0 spawn schedules its own removal. The full protocol
// analysis lives in docs/plugin-api/floating-text.md.
#include "cursestone/Plugin.h"
#include "cursestone/core/world/World.h"

class FloatingTextPlugin : public cs::Plugin {
  public:
    bool onEnable() override {
        auto* world = getServer()->getDefaultWorld();
        if (!world) {
            getLogger().warn("no default world yet; spawn one tag later");
            return true;
        }
        const double x = 8.5, y = 70.0, z = 8.5;

        // The hub tag: title on top, body below, forever until removed
        // (ttlTicks 0 = no self-removal).
        hub_ = world->spawnFloatingText(x, y, z, "The Hub\n§7welcome in", 0);
        if (hub_ > 0)
            getLogger().info("floating text spawned: id=%lld", (long long)hub_);

        // A timed tag that removes itself after ten seconds (200 ticks).
        const int64_t notice = world->spawnFloatingText(
            x + 2.0, y, z, "§eBreaking news\n§7this tag fades in 10s", 200);
        (void)notice; // auto-removed by the world scheduler

        // One metadata packet resyncs every viewer: title-only edits ride
        // setFloatingTextTitle, body-only edits setFloatingTextBody.
        world->setFloatingTextBody(hub_, "§7welcome in — §aopen 24/7");
        return true;
    }

    void onDisable() override {
        auto* world = getServer()->getDefaultWorld();
        if (!world)
            return;
        // Ids are runtime handles: one call despawns the carrier from
        // every viewer. (Ids do not survive a restart.)
        if (hub_ > 0)
            world->removeFloatingText(hub_);
    }

  private:
    int64_t hub_ = -1;
};

CS_PLUGIN(FloatingTextPlugin, "FloatingText", "1.0.0", "Dr1xyDev")
