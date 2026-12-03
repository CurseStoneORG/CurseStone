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
// PlayerBedLeaveEvent.h — ported from the reference server API
#pragma once
#include "cursestone/CsExport.h"
#include "PlayerEvent.h"
namespace cursestone {
class CS_API Player;
}

namespace cursestone::event::player {
class CS_API PlayerBedLeaveEvent : public PlayerEvent {
  public:
    int x = 0;
    int y = 0;
    int z = 0;
    PlayerBedLeaveEvent(cursestone::Player* p, int bx, int by, int bz)
        : PlayerEvent(p), x(bx), y(by), z(bz) {
    }
    const std::string& eventName() const override {
        static std::string n = "PlayerBedLeaveEvent";
        return n;
    }
};
} // namespace cursestone::event::player
