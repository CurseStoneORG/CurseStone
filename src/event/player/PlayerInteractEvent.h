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
// PlayerInteractEvent.h — ported from the reference server API
#pragma once
#include "cursestone/CsExport.h"
#include "PlayerEvent.h"
#include "../Cancellable.h"
#include "../../item/ItemStack.h"
namespace cursestone {
class CS_API Player;
}

namespace cursestone::event::player {
class CS_API PlayerInteractEvent : public PlayerEvent, public Cancellable {
  public:
    static constexpr int LEFT_CLICK_BLOCK = 0;
    static constexpr int RIGHT_CLICK_BLOCK = 1;
    static constexpr int LEFT_CLICK_AIR = 2;
    static constexpr int RIGHT_CLICK_AIR = 3;
    static constexpr int PHYSICAL = 4;

    int action = 0;
    int blockX = 0;
    int blockY = 0;
    int blockZ = 0;
    int face = 0;
    cursestone::item::ItemStack item;

    PlayerInteractEvent(cursestone::Player* p, int act, int bx, int by, int bz, int f,
                        const cursestone::item::ItemStack& it)
        : PlayerEvent(p), action(act), blockX(bx), blockY(by), blockZ(bz), face(f), item(it) {
    }
    const std::string& eventName() const override {
        static std::string n = "PlayerInteractEvent";
        return n;
    }
};
} // namespace cursestone::event::player
