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

// random.anvil_land — a falling anvil lands (reference AnvilFallSound;
// the core falling-block path already sends this id).
class CS_API AnvilFallSound : public Sound {
  public:
    explicit AnvilFallSound(Position pos, float pitch = 0.0f)
        : Sound(SoundId::SOUND_ANVIL_FALL, pos, pitch) {
    }
};
} // namespace
