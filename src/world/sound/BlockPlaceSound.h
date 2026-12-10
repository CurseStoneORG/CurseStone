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

// BlockPlaceSound — the placement sound of the block that was just
// placed. It rides the 1.1.x sound event channel (SOUND_PLACE): the wire
// extraData is the BLOCK ID (no pitch packing), the same packing the
// reference server's block-place path uses, so the client resolves the
// sound from the block itself.
class CS_API BlockPlaceSound : public Sound {
  public:
    // @p blockId: the placed block's runtime id (0..255).
    explicit BlockPlaceSound(Position pos, int32_t blockId)
        : Sound(SoundId::SOUND_PLACE, pos), blockId_(blockId) {
    }
    int32_t wireData() const override {
        return blockId_;
    }

  private:
    int32_t blockId_;
};
} // namespace
