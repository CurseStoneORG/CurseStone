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
// PlayerEvent.h — ported from the reference server API
//
// Base class for all player-related events. Holds a reference to the
// player that triggered the event.
#pragma once
#include "cursestone/CsExport.h"
#include "../Event.h"
namespace cursestone {
class CS_API Player;
}

namespace cursestone::event::player {

class CS_API PlayerEvent : public Event {
  public:
    cursestone::Player* player = nullptr;
    explicit PlayerEvent(cursestone::Player* p = nullptr) : player(p) {
    }
    cursestone::Player* getPlayer() {
        return player;
    }
    const std::string& eventName() const override {
        static std::string n = "PlayerEvent";
        return n;
    }
};

} // namespace cursestone::event::player
