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
#pragma once
#include "cursestone/CsExport.h"
#include "Sound.h"
namespace cursestone::world::sound {

// random.explode — the explosion blast at the detonation point. It rides
// the 1.1.x sound event channel (SOUND_EXPLODE) like the reference
// Explosion broadcast; the blast carries no extraData payload.
class CS_API ExplodeSound : public Sound {
  public:
    explicit ExplodeSound(Position pos, float pitch = 0.0f)
        : Sound(SoundId::SOUND_EXPLODE, pos, pitch) {
    }
    // extraData stays unset (-1) on the sound event channel.
    int32_t wireData() const override {
        return -1;
    }
};
} // namespace
