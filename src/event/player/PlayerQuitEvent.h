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
// PlayerQuitEvent — fired when a player disconnects.
// `message` is the broadcast message ("Steve left the game"); a
// listener may rewrite or empty it to silence it.
//
// Cancelling the event only suppresses the broadcast message — by
// the time this event fires the disconnection is already in progress and
// cannot be reverted.
#pragma once
#include "cursestone/CsExport.h"
#include "event/Event.h"
#include <string>
#include "event/Cancellable.h"
namespace cursestone {
class CS_API Player;
}
namespace cursestone::event::player {
class CS_API PlayerQuitEvent : public Event, public Cancellable {
  public:
    cursestone::Player* player;
    std::string message;
    PlayerQuitEvent(cursestone::Player* p = nullptr, std::string msg = "")
        : player(p), message(std::move(msg)) {
    }
    const std::string& eventName() const override {
        static std::string n = "PlayerQuitEvent";
        return n;
    }
};
} // namespace
