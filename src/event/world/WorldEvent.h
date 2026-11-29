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
// WorldEvent.h — ported from the reference server API
//
// Base class for all world-related events. Holds a reference to the
// world the event occurred in.
#pragma once
#include "cursestone/CsExport.h"
#include "../Event.h"
#include <string>
namespace cursestone {
namespace world {
class CS_API World;
}
}

namespace cursestone::event::world {

class CS_API WorldEvent : public Event {
  public:
    cursestone::world::World* world;

    explicit WorldEvent(cursestone::world::World* l) : world(l) {
    }

    const std::string& eventName() const override {
        static std::string n = "WorldEvent";
        return n;
    }
};

} // namespace cursestone::event::world
