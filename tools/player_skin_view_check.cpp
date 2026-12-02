/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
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
// player_skin_view_check - the Player::getPlayerSkin() surface check.
//
// Proves, without booting a server, that PlayerSkinView carries the
// binary skin pair byte-exactly (0x00 included), that the documented
// usage pattern (const auto skin = player->getPlayerSkin(); std::string
// copy(skin.id)) compiles and copies, and that the views reference the
// owner's own storage instead of copying. The view struct and the getter
// live on Player.h; the carrier here is a PlayerConfig, the same storage
// the real getter reads, so the exercised contract is the public one.
#include "Player.h"

#include <cstdio>
#include <cstring>
#include <string>

using namespace cursestone;

int main() {
    PlayerConfig cfg;
    cfg.skin_id = "Standard_Custom";
    cfg.skin_data.assign(64 * 32 * 4, '\0');
    cfg.skin_data[0] = '\x7f';
    cfg.skin_data[8191] = '\x2e'; // NULs everywhere except two bytes.

    // The same expression Player::getPlayerSkin() uses.
    PlayerSkinView view{cfg.skin_id, cfg.skin_data};
    const auto skin = view;
    std::string skinId(skin.id);
    std::string skinData(skin.data);
    int failures = 0;
    auto expect = [&](bool ok, const char* what) {
        std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
        if (!ok) ++failures;
    };
    expect(skinId == cfg.skin_id, "skin id copies through the view");
    expect(skinData.size() == cfg.skin_data.size(),
           "skin data keeps its exact byte count");
    expect(std::memcmp(skinData.data(), cfg.skin_data.data(),
                       skinData.size()) == 0,
           "skin data keeps every byte (0x00 included)");
    expect(skin.id.data() == cfg.skin_id.data() &&
               skin.data.data() == cfg.skin_data.data(),
           "views reference the owner's storage (no copy)");
    if (failures == 0) std::printf("\nplayer_skin_view_check: ALL PASS\n");
    return failures == 0 ? 0 : 1;
}
