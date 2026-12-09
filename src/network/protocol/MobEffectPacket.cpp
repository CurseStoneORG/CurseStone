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
// SPDX-License-Identifier: LGPL-3.0-or-later
// MobEffectPacket implementation.
// Protocol 113 body: zigzag varint eid, event byte, zigzag varints for
// effectId/amplifier/duration, particles byte.
#include "MobEffectPacket.h"

namespace cursestone::network::protocol {

void MobEffectPacket::encode(std::vector<uint8_t>& out) const {
    PacketWriter w(out);
    w.writeVarI64((int64_t)eid);
    w.writeU8(eventId);
    w.writeVarI32((int32_t)effectId);
    w.writeVarI32((int32_t)amplifier);
    w.writeU8(particles ? 1 : 0);
    w.writeVarI32(duration);
}

bool MobEffectPacket::decode(const uint8_t* data, size_t len) {
    PacketReader r(data, len);
    int64_t id = 0;
    if (!r.readVarI64(id))
        return false;
    eid = (uint64_t)id;
    if (!r.readU8(eventId))
        return false;
    int32_t effect = 0;
    if (!r.readVarI32(effect))
        return false;
    effectId = (uint8_t)effect;
    int32_t amp = 0;
    if (!r.readVarI32(amp))
        return false;
    amplifier = (uint8_t)amp;
    uint8_t particles_byte = 1;
    if (!r.readU8(particles_byte))
        return false;
    particles = particles_byte != 0;
    return r.readVarI32(duration);
}

} // namespace cursestone::network::protocol
