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
// PlayerItemHeldEvent.h — ported from the reference server API
#pragma once
#include "cursestone/CsExport.h"
#include "PlayerEvent.h"
#include "../Cancellable.h"
#include "../../item/ItemStack.h"
namespace cursestone {
class CS_API Player;
}

namespace cursestone::event::player {
class CS_API PlayerItemHeldEvent : public PlayerEvent, public Cancellable {
  public:
    cursestone::item::ItemStack item;
    int slot = 0;
    int hotbarSlot = 0;
    PlayerItemHeldEvent(cursestone::Player* p, const cursestone::item::ItemStack& it, int s, int hs)
        : PlayerEvent(p), item(it), slot(s), hotbarSlot(hs) {
    }
    const std::string& eventName() const override {
        static std::string n = "PlayerItemHeldEvent";
        return n;
    }
};
} // namespace cursestone::event::player
