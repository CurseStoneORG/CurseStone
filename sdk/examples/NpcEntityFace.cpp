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

// NpcEntityFace — the two NPC wire faces from a native plugin.
//
//   sh build.sh examples/NpcEntityFace.cpp -o NpcEntityFace.so
//   build.bat examples\NpcEntityFace.cpp -o NpcEntityFace.dll
//
// A "Guard" spawns through the PLAYER face (the protocol-84 burst:
// PlayerList ADD feeds the skin cache, AddPlayerPacket draws the body,
// PlayerList REMOVE retires the pause-menu row) — the only channel that
// renders a remote human with a CUSTOM skin. A "Sentinel" spawns
// through the ENTITY face (one plain AddEntityPacket with the zombie
// model — never a PlayerListPacket, never an AddPlayerPacket, so the
// pause menu is untouched by construction; the texture is the client's
// fixed zombie one). Both are real persistent entities: nametag, NoAI,
// damage and the chunk-roster restore all work identically. The full
// protocol analysis lives in docs/plugin-api/npc-wire-modes.md.
#include "cursestone/Plugin.h"
#include "cursestone/core/world/World.h"

namespace {
// mobs::Villager::kId is the entity-face default; 32 is the zombie.
constexpr int32_t kZombieFace = 32;
} // namespace

class NpcEntityFacePlugin : public cs::Plugin {
  public:
    bool onEnable() override {
        auto* world = getServer()->getDefaultWorld();
        if (!world) {
            getLogger().warn("no default world yet; spawn one NPC later");
            return true;
        }
        const double x = 8.5, y = 64.0, z = 8.5;

        // The player face: a skinned human look-alike. The skin pair is
        // RESOLVED at the spawn (an odd-sized blob swaps for the
        // canonical default — an empty one in the player-list ADD entry
        // crashes the 0.15.10 client).
        guard_ = world->spawnHuman(x, y, z, "Guard",
                                   "Standard_Custom", "", /*noAi=*/true);
        if (guard_ > 0)
            getLogger().info("player-face NPC spawned: eid=%lld", (long long)guard_);

        // The entity face: the same contract, zero player-list traffic.
        // Blank or non-renderable types resolve to the villager.
        sentinel_ = world->spawnHumanEntityFace(x + 2.0, y, z, "Sentinel",
                                                /*noAi=*/true, kZombieFace);
        if (sentinel_ > 0) {
            world->setEntityNameTag(sentinel_, "The Sentinel");
            getLogger().info("entity-face NPC spawned: eid=%lld",
                             (long long)sentinel_);
        }
        return true;
    }

    void onDisable() override {
        auto* world = getServer()->getDefaultWorld();
        if (!world)
            return;
        // Both faces despawn the same way; the player face also retires
        // its list row, the entity face has none to retire.
        if (guard_ > 0)
            world->removeMob(guard_);
        if (sentinel_ > 0)
            world->removeMob(sentinel_);
    }

  private:
    int64_t guard_ = -1;
    int64_t sentinel_ = -1;
};

CS_PLUGIN(NpcEntityFacePlugin, "NpcEntityFace", "1.0.0", "Dr1xyDev")
