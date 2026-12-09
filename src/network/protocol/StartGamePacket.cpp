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
// StartGamePacket.cpp — encode/decode.
//
// 1.1.x layout: varints (zigzag signed / unsigned), little-endian floats
// and varint-prefixed strings — see the header for the exact field order.
// The two game rules pin behavior the 1.1.x client otherwise guesses:
// naturalregeneration=false keeps the server's food/health loop
// authoritative, experimentalgameplay=true matches the shipping toggles.
#include "StartGamePacket.h"

namespace cursestone::network::protocol {

void StartGamePacket::encode(std::vector<uint8_t>& out) const {
    PacketWriter w(out);
    w.writeVarI64(entityUniqueId);
    w.writeVarI64(entityRuntimeId);
    w.writeVarI32(playerGamemode);
    w.writeF32LE(x);
    w.writeF32LE(y);
    w.writeF32LE(z);
    w.writeF32LE(pitch);
    w.writeF32LE(yaw);
    w.writeVarI32(seed);
    w.writeVarI32(dimension);
    w.writeVarI32(generator);
    w.writeVarI32(worldGamemode);
    w.writeVarI32(difficulty);
    w.writeBlockCoords(spawnX, spawnY, spawnZ);
    w.writeU8(hasAchievementsDisabled ? 1 : 0);
    w.writeVarI32(dayCycleStopTime);
    w.writeU8(eduMode ? 1 : 0);
    w.writeF32LE(rainLevel);
    w.writeF32LE(lightningLevel);
    w.writeU8(commandsEnabled ? 1 : 0);
    w.writeU8(isTexturePacksRequired ? 1 : 0);
    // Game rules: count-prefixed (name, type, value) triplets. Type 1 = bool.
    w.writeVarU32(2);
    w.writeString("naturalregeneration");
    w.writeVarU32(1);
    w.writeU8(0);
    w.writeString("experimentalgameplay");
    w.writeVarU32(1);
    w.writeU8(1);
    w.writeString(levelId);
    w.writeString(worldName);
    w.writeString(premiumWorldTemplateId);
}

bool StartGamePacket::decode(const uint8_t* data, size_t len) {
    PacketReader r(data, len);
    if (!r.readVarI64(entityUniqueId))
        return false;
    if (!r.readVarI64(entityRuntimeId))
        return false;
    if (!r.readVarI32(playerGamemode))
        return false;
    if (!r.readF32LE(x))
        return false;
    if (!r.readF32LE(y))
        return false;
    if (!r.readF32LE(z))
        return false;
    if (!r.readF32LE(pitch))
        return false;
    if (!r.readF32LE(yaw))
        return false;
    if (!r.readVarI32(seed))
        return false;
    if (!r.readVarI32(dimension))
        return false;
    if (!r.readVarI32(generator))
        return false;
    if (!r.readVarI32(worldGamemode))
        return false;
    if (!r.readVarI32(difficulty))
        return false;
    if (!r.readBlockCoords(spawnX, spawnY, spawnZ))
        return false;
    uint8_t achievements = 0;
    if (!r.readU8(achievements))
        return false;
    hasAchievementsDisabled = (achievements != 0);
    if (!r.readVarI32(dayCycleStopTime))
        return false;
    uint8_t edu = 0;
    if (!r.readU8(edu))
        return false;
    eduMode = (edu != 0);
    if (!r.readF32LE(rainLevel))
        return false;
    if (!r.readF32LE(lightningLevel))
        return false;
    uint8_t commands = 0;
    if (!r.readU8(commands))
        return false;
    commandsEnabled = (commands != 0);
    uint8_t texturePacks = 0;
    if (!r.readU8(texturePacks))
        return false;
    isTexturePacksRequired = (texturePacks != 0);
    uint32_t ruleCount = 0;
    if (!r.readVarU32(ruleCount))
        return false;
    for (uint32_t i = 0; i < ruleCount; ++i) {
        std::string ruleName;
        uint32_t ruleType = 0;
        uint8_t ruleValue = 0;
        if (!r.readString(ruleName) || !r.readVarU32(ruleType) || !r.readU8(ruleValue))
            return false;
    }
    if (!r.readString(levelId))
        return false;
    if (!r.readString(worldName))
        return false;
    return r.readString(premiumWorldTemplateId);
}

} // namespace cursestone::network::protocol
