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
#include "SoundCatalog.h"
#include "Sound.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace cursestone::world::sound {
namespace {

// The catalog, ascending by id. "real" names appear verbatim as strings
// in the 1.1.x client; "(alias)" rows are CurseStone names for events
// whose wire sound the client resolves from context. Rows 0..107 ride
// the 1.1.x sound event channel, the 1000+ rows ride LevelEventPacket.
constexpr SoundEntry kCatalog[] = {
    {SOUND_PLACE, "block.place"},                   // sound channel; extraData = block id
    {SOUND_EXPLODE, "random.explode"},              // sound channel
    {SOUND_CLICK, "random.click"},
    {SOUND_CLICK_FAIL, "random.click_fail"},        // alias
    {SOUND_SHOOT, "random.bow"},
    {SOUND_DOOR, "random.door"},                    // client: door_open/door_close variants
    {SOUND_FIZZ, "random.fizz"},
    {SOUND_IGNITE, "random.fuse"},                  // TNT fuse hiss
    {SOUND_GHAST, "mob.ghast"},
    {SOUND_GHAST_SHOOT, "mob.ghast.shooting"},
    {SOUND_BLAZE_SHOOT, "mob.blaze"},
    {SOUND_DOOR_BUMP, "random.door_bump"},          // alias
    {SOUND_DOOR_CRASH, "random.door_crash"},        // alias
    {SOUND_ENDERMAN_TELEPORT, "mob.endermen.portal"},
    {SOUND_ANVIL_BREAK, "random.anvil_break"},      // final anvil use
    {SOUND_ANVIL_USE, "random.anvil_use"},
    {SOUND_ANVIL_FALL, "random.anvil_land"},
    {SOUND_POP, "random.pop"},
    {SOUND_PORTAL, "portal.trigger"},
    {SOUND_ITEMFRAME_ADD_ITEM, "itemframe.add_item"},        // alias
    {SOUND_ITEMFRAME_REMOVE, "itemframe.remove"},            // alias
    {SOUND_ITEMFRAME_PLACE, "itemframe.place"},              // alias
    {SOUND_ITEMFRAME_REMOVE_ITEM, "itemframe.remove_item"},  // alias
    {SOUND_ITEMFRAME_ROTATE_ITEM, "itemframe.rotate"},       // alias
    {SOUND_CAMERA, "camera"},                                // alias
    {SOUND_ORB, "random.orb"},
    {SOUND_REDSTONE_TRIGGER, "redstone.click"},     // alias; button/lever click
    {SOUND_CAULDRON_FILL_WATER, "cauldron.fill_water"}, // alias
    {SOUND_CAULDRON_TAKE_WATER, "cauldron.take_water"}, // alias
};

std::string lowerCopy(const std::string& s) {
    std::string out = s;
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return (char)std::tolower(c); });
    return out;
}

bool isDigits(const std::string& s) {
    if (s.empty())
        return false;
    for (char c : s)
        if (c < '0' || c > '9')
            return false;
    return true;
}

} // namespace

size_t SoundCatalog::count() {
    return sizeof(kCatalog) / sizeof(kCatalog[0]);
}

const SoundEntry* SoundCatalog::at(size_t index) {
    if (index >= count())
        return nullptr;
    return &kCatalog[index];
}

const SoundEntry* SoundCatalog::find(const std::string& nameOrId) {
    if (isDigits(nameOrId)) {
        // Decimal event id: only reference ids the catalog carries are
        // playable-by-name; a numeric lookup accepts exactly those.
        const uint32_t id = (uint32_t)std::strtoul(nameOrId.c_str(), nullptr, 10);
        for (const SoundEntry& e : kCatalog)
            if (e.id == id)
                return &e;
        return nullptr;
    }
    const std::string want = lowerCopy(nameOrId);
    for (const SoundEntry& e : kCatalog)
        if (want == e.name)
            return &e;
    return nullptr;
}
} // namespace
