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
// SPDX-License-Identifier: LGPL-3.0-or-later
// PlayerActionPacket.h — client→server action notification (start/abort/stop break).
//
// Wire format (protocol 113):
//   [1 byte ID 0x20]
//   [zigzag varint] eid
//   [zigzag varint] action  (0=START_BREAK, 1=ABORT_BREAK, 2=STOP_BREAK, ...)
//   [block coords]  x, y, z (zigzag varint x, unsigned varint y, zigzag varint z)
//   [zigzag varint] face
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include <vector>
#include <cstdint>

namespace cursestone::network::protocol {

class CS_API PlayerActionPacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return PLAYER_ACTION_PACKET;
    }

    // Action constants (subset of the reference server PlayerAction:: constants relevant
    // for block breaking on protocol 84).
    static constexpr int32_t ACTION_START_BREAK = 0;
    static constexpr int32_t ACTION_ABORT_BREAK = 1;
    static constexpr int32_t ACTION_STOP_BREAK = 2;
    // ACTION_RELEASE_ITEM = 5 — releasing a drawn bow (the reference server
    // PlayerActionPacket — protocol 84 value; the 22 that later
    // protocol versions use is WRONG here and the client never sends it).
    // The reference server Player maps this action to the bow release → Arrow
    // spawn flow.
    static constexpr int32_t ACTION_RELEASE_ITEM = 5;
    // ACTION_STOP_SLEEPING = 6 (the reference server PlayerActionPacket) — the
    // 0.15.10 client sends this when the player taps "Leave bed" (or the
    // screen/jump button) while sleeping in a bed. Maps to
    // Player::stopSleep() exactly like the reference server Player.
    static constexpr int32_t ACTION_STOP_SLEEPING = 6;
    // The client sends this when the player taps the "Respawn" button
    // on the death screen (the reference server:
    // ACTION_SPAWN_SAME_DIMENSION = 7).
    static constexpr int32_t ACTION_SPAWN_SAME_DIMENSION = 7;
    // Sprint toggle (protocol 84 — the reference server PlayerActionPacket:
    // ACTION_START_SPRINT = 9, ACTION_STOP_SPRINT = 10. Values 5/6 are
    // RELEASE_ITEM/STOP_SLEEPING in this protocol, so sprint must use
    // 9/10; anything else makes the server misread those actions and
    // never see real sprints).
    static constexpr int32_t ACTION_START_SPRINT = 9;
    static constexpr int32_t ACTION_STOP_SPRINT = 10;
    // Crouch toggle (protocol 84 — the 0.15.0 reference server PlayerActionPacket:
    // ACTION_START_SNEAK = 11, ACTION_STOP_SNEAK = 12). This is what the
    // 0.15.10 client sends when the player taps the sneak button or holds
    // shift on a touch device; the server has to mirror the pose to every
    // other client or the crouch is invisible to everyone else.
    static constexpr int32_t ACTION_START_SNEAK = 11;
    static constexpr int32_t ACTION_STOP_SNEAK = 12;
    // 1.1.x additions.
    static constexpr int32_t ACTION_JUMP = 8;
    // Respawn-screen spawn buttons on 1.1.x (the respawn flow migrates
    // from ACTION_SPAWN_SAME_DIMENSION = 7).
    static constexpr int32_t ACTION_SPAWN_OVERWORLD = 13;
    static constexpr int32_t ACTION_SPAWN_NETHER = 14;
    static constexpr int32_t ACTION_START_GLIDE = 15;
    static constexpr int32_t ACTION_STOP_GLIDE = 16;
    static constexpr int32_t ACTION_BUILD_DENIED = 17;
    // Server→client only on 1.1.x: keeps the client's block-crack overlay
    // going while the server drives the break progress.
    static constexpr int32_t ACTION_CONTINUE_BREAK = 18;

    int64_t eid = 0;
    int32_t action = 0;
    int32_t x = 0, y = 0, z = 0;
    int32_t face = 0;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
