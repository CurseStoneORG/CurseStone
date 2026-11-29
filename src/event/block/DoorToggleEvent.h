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
// DoorToggleEvent.h — ported from the reference server API
//
// Fired when a door (or trapdoor / fence gate) is opened or closed by a
// player.
#pragma once
#include "cursestone/CsExport.h"
#include "BlockUpdateEvent.h"
#include <cstdint>
namespace cursestone {
class CS_API Player;
}
namespace cursestone::event::block {

// NOTA: no hereda Cancellable directamente — BlockUpdateEvent ya lo
// does. Repeating it here would create an ambiguous non-virtual diamond
// at compile time for isCancelled()/setCancelled().
class CS_API DoorToggleEvent : public BlockUpdateEvent {
  public:
    cursestone::Player* player;
    DoorToggleEvent(int32_t bx, int32_t by, int32_t bz, cursestone::Player* p)
        : BlockUpdateEvent(bx, by, bz), player(p) {
    }

    const std::string& eventName() const override {
        static std::string n = "DoorToggleEvent";
        return n;
    }
};

} // namespace cursestone::event::block
