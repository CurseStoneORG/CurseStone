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
// SignChangeEvent.h — ported from the reference server API
//
// Fired when a player edits the text on a sign. The four-line text
// payload can be modified by handlers before it is committed to the
// tile entity.
#pragma once
#include "cursestone/CsExport.h"
#include "BlockEvent.h"
#include "../Cancellable.h"
#include <array>
#include <cstdint>
#include <string>
namespace cursestone {
class CS_API Player;
}
namespace cursestone::event::block {

class CS_API SignChangeEvent : public BlockEvent, public Cancellable {
  public:
    cursestone::Player* player;
    std::array<std::string, 4> lines;

    SignChangeEvent(int32_t bx, int32_t by, int32_t bz, cursestone::Player* p,
                    std::array<std::string, 4> l)
        : BlockEvent(bx, by, bz), player(p), lines(std::move(l)) {
    }

    std::string getLine(int i) const {
        if (i < 0 || i >= 4)
            return {};
        return lines[i];
    }
    void setLine(int i, const std::string& s) {
        if (i >= 0 && i < 4)
            lines[i] = s;
    }

    const std::string& eventName() const override {
        static std::string n = "SignChangeEvent";
        return n;
    }
};

} // namespace cursestone::event::block
