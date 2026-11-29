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
// PlayerInteractEntityEvent — fires when a player right-clicks (taps
// "use" on) an entity. The target is identified by its runtime id and,
// for world mob records, its protocol type; a plugin entity body rides
// along as `target` when the world carries one. Cancelling the event
// swallows the interaction: no action runs for it.
#pragma once
#include "cursestone/CsExport.h"
#include "event/Event.h"
#include "event/Cancellable.h"
#include <cstdint>
namespace cursestone {
class Player;
}
namespace cursestone {
namespace entity {
class Entity;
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
    PlayerInteractEntityEvent(cursestone::Player* p = nullptr,
                              cursestone::entity::Entity* t = nullptr,
                              int64_t eid = 0, int32_t type = 0)
        : player(p), target(t), targetEid(eid), targetType(type) {
    }
    const std::string& eventName() const override {
        static std::string n = "PlayerInteractEntityEvent";
        return n;
    }
};
} // namespace
