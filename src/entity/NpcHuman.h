/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
| |   | | | | '__/ __|/ _ \`--. \ __/ _ \| '_ \ / _ \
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
// Human — base class for human entities (Players and NPC villagers).
// Holds inventory, armor, food, experience, and the skin the client
// renders. Player subclass adds network session handling.
// SPDX-License-Identifier: LGPL-3.0-or-later
// NpcHuman — the core-provided plugin NPC: a Human body the world
// presents through the player-list + AddPlayerPacket face, carrying a
// name, a skin pair and (by default) NoAI. This is the object behind
// World::spawnHuman — the Lua and SDK path for "an NPC" without a C++
// subclass. Plugins that want behavior subclass Human directly and
// register a factory instead.
#pragma once
#include "Human.h"
namespace cursestone::entity {
class CS_API NpcHuman : public Human {
  public:
    NpcHuman(int64_t rid, std::shared_ptr<World> lvl);
    ~NpcHuman() override = default;
};
} // namespace
