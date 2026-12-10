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
// PlayerMoveEvent — fired when the client reports a new
// valid position (handleMovePlayer has already passed the basic
// anti-cheat / NaN / Y-range validations before firing this).
//
// High frequency: fires for EVERY accepted MovePlayerPacket, i.e.
// potentially several times per tick per player. A listener
// may read from/to for zone logic, or cancel to revert
// the movement (see the comment in Player::handleMovePlayer on
// how the original position is re-sent to the client when cancelled).
#pragma once
#include "cursestone/CsExport.h"
#include "event/Event.h"
#include <string>
#include "event/Cancellable.h"
namespace cursestone {
class CS_API Player;
}
namespace cursestone::event::player {
class CS_API PlayerMoveEvent : public Event, public Cancellable {
  public:
    cursestone::Player* player;
    double fromX = 0.0, fromY = 0.0, fromZ = 0.0;
    double toX = 0.0, toY = 0.0, toZ = 0.0;
    PlayerMoveEvent(cursestone::Player* p, double fx, double fy, double fz, double tx, double ty,
                    double tz)
        : player(p), fromX(fx), fromY(fy), fromZ(fz), toX(tx), toY(ty), toZ(tz) {
    }
    const std::string& eventName() const override {
        static std::string n = "PlayerMoveEvent";
        return n;
    }
};
} // namespace
