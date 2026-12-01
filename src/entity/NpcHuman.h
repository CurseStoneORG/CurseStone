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
// NpcHuman — the core-provided plugin NPC: a Human body the world draws
// through one of two wire faces:
//
//   - the PLAYER face (default): the protocol-84 player-list burst —
//     PlayerListPacket ADD, AddPlayerPacket, metadata, armor, PlayerList
//     REMOVE. The only channel on this protocol that renders a remote
//     human with a CUSTOM skin; the trailing REMOVE retires the pause-menu
//     row so the interface stays players-only (the era Human::spawnTo
//     shape — see docs/plugin-api/npc-wire-modes.md).
//   - the ENTITY face: one plain AddEntityPacket with a mob network id —
//     never a PlayerListPacket entry, never an AddPlayerPacket. The model
//     is the client's fixed mob texture (the villager is the era NPC
//     body); a custom skin has no wire channel on this face.
//
// This is the object behind World::spawnHuman (player face) and
// World::spawnHumanEntityFace (entity face) — the Lua and SDK path for
// "an NPC" without a C++ subclass. Plugins that want behavior subclass
// Human directly and register a factory instead.
#pragma once
#include "Human.h"
namespace cursestone::entity {
class CS_API NpcHuman : public Human {
  public:
    // Face selector sentinel: the protocol-84 player-list burst. Any
    // value < 0 means the same thing; entity faces carry the entity
    // network id itself (>= 1).
    static constexpr int32_t PLAYER_FACE = -1;

    NpcHuman(int64_t rid, std::shared_ptr<World> lvl);
    ~NpcHuman() override = default;

    // The entity network id this NPC's AddEntityPacket face draws with,
    // or PLAYER_FACE when the body rides the player-list burst.
    int32_t entityFaceType() const {
        return entity_face_type_;
    }
    void setEntityFaceType(int32_t type) {
        entity_face_type_ = type;
    }
    // True when the wire face is the player-list burst (the only face a
    // player-list REMOVE can retire, and the only face MovePlayerPacket
    // moves).
    bool isPlayerFace() const {
        return entity_face_type_ < 0;
    }

  private:
    int32_t entity_face_type_ = PLAYER_FACE;
};
} // namespace
