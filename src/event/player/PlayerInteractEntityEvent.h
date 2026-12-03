/*
 _____                     _____ _
/  __ \                   /  ___| |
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
// PlayerInteractEntityEvent — fires when a player clicks (taps) an
// entity, both buttons: right-click ("use", action 1) and left-click
// ("attack", action 2) resolve to this event, which is how touch clients
// (phone taps) reach plugin entities that have no damage pipeline. The
// target is identified by its runtime id and, for world mob records, its
// protocol type; a plugin entity body rides along as `target` when the
// world carries one. Cancelling the event swallows the interaction: no
// action runs for it.
#pragma once
#include "cursestone/CsExport.h"
#include "event/Event.h"
#include "event/Cancellable.h"
#include <cstdint>
namespace cursestone {
class CS_API Player;
}
namespace cursestone {
namespace entity {
class CS_API Entity;
}
}
namespace cursestone::event::player {
class CS_API PlayerInteractEntityEvent : public Event, public Cancellable {
  public:
    cursestone::Player* player;
    // The clicked body when the world carries one (plugin entities),
    // nullptr for vanilla mob records and player targets.
    cursestone::entity::Entity* target;
    // Runtime id of the clicked entity (players, records and plugin
    // bodies share the id space).
    int64_t targetEid;
    // Protocol type of the record (0 when unknown — player targets).
    int32_t targetType;
    // The InteractPacket action byte: 1 = right-click ("use"), 2 =
    // left-click ("attack" / a phone tap). Mirrors the constants of
    // InteractPacket without forcing the include.
    uint8_t action = 1;
    PlayerInteractEntityEvent(cursestone::Player* p = nullptr,
                              cursestone::entity::Entity* t = nullptr,
                              int64_t eid = 0, int32_t type = 0,
                              uint8_t act = 1)
        : player(p), target(t), targetEid(eid), targetType(type), action(act) {
    }
    const std::string& eventName() const override {
        static std::string n = "PlayerInteractEntityEvent";
        return n;
    }
};
} // namespace
