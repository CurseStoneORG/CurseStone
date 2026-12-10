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
// PlayerJoinEvent — fired right after a player finishes
// spawning into the world. `message` is the broadcast message
// ("Steve joined the game"); a listener may rewrite it, or
// empty it to silence the notice entirely.
//
// Cancelling the event only suppresses the broadcast message — the
// player is already connected and spawned by the time this event
// fires, so cancelling cannot reject the connection itself.
#pragma once
#include "cursestone/CsExport.h"
#include "event/Event.h"
#include <string>
#include "event/Cancellable.h"
namespace cursestone {
class CS_API Player;
}
namespace cursestone::event::player {
class CS_API PlayerJoinEvent : public Event, public Cancellable {
  public:
    cursestone::Player* player;
    std::string message;
    PlayerJoinEvent(cursestone::Player* p = nullptr, std::string msg = "")
        : player(p), message(std::move(msg)) {
    }
    const std::string& eventName() const override {
        static std::string n = "PlayerJoinEvent";
        return n;
    }
};
} // namespace
