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
// SoundCatalog — the playable sound list, the name layer over the
// reference sound ids. Every entry carries the wire id and the sound's
// stable name:
//   - names that exist as literal strings in the 1.1.x client
//     (extracted from libminecraftpe.so .rodata: "random.click",
//     "random.orb", "random.anvil_land", "mob.endermen.portal", ...)
//     use the client spelling;
//   - events the client resolves from context (item frames, camera,
//     cauldron water) carry a CurseStone alias, commented per row.
// Rows with ids 0..107 ride the 1.1.x LevelSoundEventPacket channel,
// the 1000+ rows ride LevelEventPacket (World::addSound routes on the
// same split).
//
// World::playSound(name, ...) and Player::playSound(name, ...) resolve
// through this catalog; find() also accepts the decimal event id as a
// string, so plugins can play raw reference events by number.
#pragma once
#include "cursestone/CsExport.h"
#include <cstddef>
#include <cstdint>
#include <string>

namespace cursestone::world::sound {

struct CS_API SoundEntry {
    uint32_t id;      // the LevelEventPacket event id on the wire
    const char* name; // stable catalog name ("random.click", ...)
};

class CS_API SoundCatalog {
  public:
    SoundCatalog() = delete;

    // Number of catalog entries.
    static size_t count();
    // Entry at @p index (nullptr out of range); ordered by id ascending.
    static const SoundEntry* at(size_t index);
    // Resolve by name (case-insensitive) or decimal event id ("1051").
    // nullptr when the name is unknown.
    static const SoundEntry* find(const std::string& nameOrId);
};
} // namespace
