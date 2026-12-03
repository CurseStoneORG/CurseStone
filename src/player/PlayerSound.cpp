/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
| \__/\ |_| | |  \__ \  __/\__\___/|_| |_|\___/
 \____/\__,_|_|  |___/\___\____/ \__\___/|_| |_|\___/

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
// PlayerSound — the targeted (one-player) half of the sound API. The
// world-wide half lives in world/World.cpp (World::addSound funnels
// through the shared LevelEvent broadcast); this file resolves a
// catalog name and puts ONE LevelEventPacket on this player's wire.
#include "Player.h"
#include "network/protocol/LevelEventPacket.h"
#include "world/sound/SoundCatalog.h"

namespace cursestone {

bool Player::playSound(const std::string& sound, double x, double y, double z,
                       float pitch) {
    const world::sound::SoundEntry* entry = world::sound::SoundCatalog::find(sound);
    if (!entry)
        return false;
    auto pk = std::make_shared<network::protocol::LevelEventPacket>();
    pk->evid = (int16_t)entry->id;
    pk->x = (float)x;
    pk->y = (float)y;
    pk->z = (float)z;
    pk->data = (int32_t)(pitch * 1000.0f);
    sendPacket(pk);
    return true;
}

} // namespace cursestone
