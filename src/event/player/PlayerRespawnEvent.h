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
// PlayerRespawnEvent — fired when a player is about to respawn
// after dying. `respawnX/Y/Z` starts at the level spawn point; a
// listener may rewrite it (e.g. to implement /sethome or a
// per-team spawn).
//
// Unlike most events in this project, this one
// is NOT Cancellable — it mirrors the reference server PlayerRespawnEvent (extends
// PlayerEvent, no Cancellable). Cancelling a respawn would leave the
// player permanently dead with no other trigger to
// exit that state, so the only way to influence the
// outcome is to change WHERE the player respawns, not whether they respawn.
#pragma once
#include "cursestone/CsExport.h"
#include "event/Event.h"
#include <string>
namespace cursestone {
class CS_API Player;
}
namespace cursestone::event::player {
class CS_API PlayerRespawnEvent : public Event {
  public:
    cursestone::Player* player;
    double respawnX = 0.0, respawnY = 0.0, respawnZ = 0.0;
    PlayerRespawnEvent(cursestone::Player* p, double x, double y, double z)
        : player(p), respawnX(x), respawnY(y), respawnZ(z) {
    }
    const std::string& eventName() const override {
        static std::string n = "PlayerRespawnEvent";
        return n;
    }
};
} // namespace
