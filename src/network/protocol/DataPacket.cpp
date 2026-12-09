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
// DataPacket.cpp — PacketReader implementation.
#include "DataPacket.h"

#include <cstring>

namespace cursestone::network::protocol {

bool PacketReader::readU8(uint8_t& v) {
    if (off_ + 1 > len_)
        return false;
    v = data_[off_++];
    return true;
}
bool PacketReader::readI8(int8_t& v) {
    uint8_t u;
    if (!readU8(u))
        return false;
    v = (int8_t)u;
    return true;
}
bool PacketReader::readU16LE(uint16_t& v) {
    if (off_ + 2 > len_)
        return false;
    v = (uint16_t)((uint16_t)data_[off_] | ((uint16_t)data_[off_ + 1] << 8));
    off_ += 2;
    return true;
}
bool PacketReader::readU32LE(uint32_t& v) {
    if (off_ + 4 > len_)
        return false;
    v = 0;
    for (int i = 0; i < 4; ++i)
        v |= (uint32_t)data_[off_ + i] << (i * 8);
    off_ += 4;
    return true;
}
bool PacketReader::readU64LE(uint64_t& v) {
    if (off_ + 8 > len_)
        return false;
    v = 0;
    for (int i = 0; i < 8; ++i)
        v |= (uint64_t)data_[off_ + i] << (i * 8);
    off_ += 8;
    return true;
}
bool PacketReader::readF32LE(float& v) {
    uint32_t u;
    if (!readU32LE(u))
        return false;
    memcpy(&v, &u, 4);
    return true;
}
bool PacketReader::readF64LE(double& v) {
    uint64_t u;
    if (!readU64LE(u))
        return false;
    memcpy(&v, &u, 8);
    return true;
}
// ---- Big-endian readers ----
bool PacketReader::readU16BE(uint16_t& v) {
    if (off_ + 2 > len_)
        return false;
    v = (uint16_t)(((uint16_t)data_[off_] << 8) | (uint16_t)data_[off_ + 1]);
    off_ += 2;
    return true;
}
bool PacketReader::readI16BE(int16_t& v) {
    uint16_t u;
    if (!readU16BE(u))
        return false;
    v = (int16_t)u;
    return true;
}
bool PacketReader::readU32BE(uint32_t& v) {
    if (off_ + 4 > len_)
        return false;
    v = 0;
    for (int i = 0; i < 4; ++i)
        v |= (uint32_t)data_[off_ + i] << ((3 - i) * 8);
    off_ += 4;
    return true;
}
bool PacketReader::readI32BE(int32_t& v) {
    uint32_t u;
    if (!readU32BE(u))
        return false;
    v = (int32_t)u;
    return true;
}
bool PacketReader::readU64BE(uint64_t& v) {
    if (off_ + 8 > len_)
        return false;
    v = 0;
    for (int i = 0; i < 8; ++i)
        v |= (uint64_t)data_[off_ + i] << ((7 - i) * 8);
    off_ += 8;
    return true;
}
bool PacketReader::readI64BE(int64_t& v) {
    uint64_t u;
    if (!readU64BE(u))
        return false;
    v = (int64_t)u;
    return true;
}
bool PacketReader::readF32BE(float& v) {
    uint32_t u;
    if (!readU32BE(u))
        return false;
    memcpy(&v, &u, 4);
    return true;
}
bool PacketReader::readF64BE(double& v) {
    uint64_t u;
    if (!readU64BE(u))
        return false;
    memcpy(&v, &u, 8);
    return true;
}
bool PacketReader::readBytes(uint8_t* out, size_t n) {
    if (off_ + n > len_)
        return false;
    if (out)
        memcpy(out, data_ + off_, n);
    off_ += n;
    return true;
}
bool PacketReader::skipBytes(size_t n) {
    if (off_ + n > len_)
        return false;
    off_ += n;
    return true;
}
bool PacketReader::readString(std::string& out) {
    uint32_t len;
    if (!readVarU32(len))
        return false;
    if (off_ + len > len_)
        return false;
    out.assign(reinterpret_cast<const char*>(data_ + off_), len);
    off_ += len;
    return true;
}
bool PacketReader::readBEString(std::string& out) {
    uint16_t len;
    if (!readU16BE(len))
        return false;
    if (off_ + len > len_)
        return false;
    out.assign(reinterpret_cast<const char*>(data_ + off_), len);
    off_ += len;
    return true;
}
bool PacketReader::readLEString(std::string& out) {
    uint16_t len;
    if (!readU16LE(len))
        return false;
    if (off_ + len > len_)
        return false;
    out.assign(reinterpret_cast<const char*>(data_ + off_), len);
    off_ += len;
    return true;
}
bool PacketReader::readVarU32(uint32_t& v) {
    uint32_t result = 0;
    size_t shift = 0;
    while (off_ < len_) {
        uint8_t b = data_[off_++];
        result |= (uint32_t)(b & 0x7F) << shift;
        if ((b & 0x80) == 0) {
            v = result;
            return true;
        }
        shift += 7;
        if (shift >= 35)
            return false;
    }
    return false;
}
bool PacketReader::readVarU64(uint64_t& v) {
    uint64_t result = 0;
    size_t shift = 0;
    while (off_ < len_) {
        uint8_t b = data_[off_++];
        result |= (uint64_t)(b & 0x7F) << shift;
        if ((b & 0x80) == 0) {
            v = result;
            return true;
        }
        shift += 7;
        if (shift >= 70)
            return false;
    }
    return false;
}
bool PacketReader::readVarI32(int32_t& v) {
    uint32_t u;
    if (!readVarU32(u))
        return false;
    v = mcp_varint_unzigzag_i32(u);
    return true;
}
bool PacketReader::readVarI64(int64_t& v) {
    uint64_t u;
    if (!readVarU64(u))
        return false;
    v = mcp_varint_unzigzag_i64(u);
    return true;
}

// ---- 1.1.x shared wire shapes ----
bool PacketReader::readBlockCoords(int32_t& x, int32_t& y, int32_t& z) {
    uint32_t uy;
    if (!readVarI32(x) || !readVarU32(uy) || !readVarI32(z))
        return false;
    y = (int32_t)uy;
    return true;
}
bool PacketReader::readSignedBlockCoords(int32_t& x, int32_t& y, int32_t& z) {
    return readVarI32(x) && readVarI32(y) && readVarI32(z);
}
bool PacketReader::readUuid(std::string& out) {
    // Four little-endian ints: part1, part0, part3, part2. part0 is the most
    // significant group of the canonical form.
    uint32_t p[4];
    if (!readU32LE(p[0]) || !readU32LE(p[1]) || !readU32LE(p[2]) || !readU32LE(p[3]))
        return false;
    const uint32_t part0 = p[1], part1 = p[0], part2 = p[3], part3 = p[2];
    char buf[40];
    snprintf(buf, sizeof(buf), "%08x-%04x-%04x-%04x-%04x%08x", (unsigned)part0,
             (unsigned)(part1 >> 16), (unsigned)(part1 & 0xffff), (unsigned)(part2 >> 16),
             (unsigned)(part2 & 0xffff), (unsigned)part3);
    out = buf;
    return true;
}
bool PacketReader::readItemSlot(uint16_t& id, uint16_t& damage, int& count, std::string& nbt) {
    int32_t rawId = 0;
    if (!readVarI32(rawId))
        return false;
    if (rawId <= 0) {
        id = 0;
        damage = 0;
        count = 0;
        nbt.clear();
        return true;
    }
    id = (uint16_t)rawId;
    int32_t aux = 0;
    if (!readVarI32(aux))
        return false;
    int32_t d = (aux >> 8) & 0x7fff;
    damage = d == 0x7fff ? 0xffffu : (uint16_t)d;
    count = aux & 0xff;
    uint16_t nbtLen = 0;
    if (!readU16LE(nbtLen))
        return false;
    nbt.clear();
    if (nbtLen > 0) {
        if (nbtLen > remaining())
            return false;
        nbt.assign(reinterpret_cast<const char*>(ptr()), nbtLen);
        if (!skipBytes(nbtLen))
            return false;
    }
    int32_t listCount = 0;
    for (int list = 0; list < 2; ++list) {
        if (!readVarI32(listCount))
            return false;
        for (int32_t i = 0; i < listCount; ++i) {
            std::string s;
            if (!readString(s))
                return false;
        }
    }
    return true;
}

void PacketWriter::writeUuid(const std::string& uuid) {
    // Accept the canonical dashed form (with optional braces); the login
    // identity is always well-formed, but plugins may hand over either case.
    std::string hex;
    hex.reserve(32);
    for (char c : uuid) {
        if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))
            hex.push_back(c);
    }
    while (hex.size() < 32)
        hex.push_back('0');
    auto nib = [&](size_t i) -> uint32_t {
        auto val = [](char c) -> uint32_t {
            if (c >= '0' && c <= '9')
                return (uint32_t)(c - '0');
            return (uint32_t)((c | 0x20) - 'a' + 10);
        };
        return (val(hex[i]) << 28) | (val(hex[i + 1]) << 24) | (val(hex[i + 2]) << 20) |
               (val(hex[i + 3]) << 16) | (val(hex[i + 4]) << 12) | (val(hex[i + 5]) << 8) |
               (val(hex[i + 6]) << 4) | val(hex[i + 7]);
    };
    const uint32_t part0 = nib(0), part1 = nib(8), part2 = nib(16), part3 = nib(24);
    writeU32LE(part1);
    writeU32LE(part0);
    writeU32LE(part3);
    writeU32LE(part2);
}

void writeEntityMetadata(std::vector<uint8_t>& out,
                         const std::vector<EntityMetadataEntry>& entries) {
    PacketWriter w(out);
    w.writeVarU32((uint32_t)entries.size());
    for (const auto& e : entries) {
        w.writeVarU32(e.index);
        w.writeVarU32(e.type);
        switch (e.type) {
        case metadata::TYPE_BYTE:
            w.writeI8((int8_t)e.ival);
            break;
        case metadata::TYPE_SHORT:
            w.writeU16LE((uint16_t)(int16_t)e.ival);
            break;
        case metadata::TYPE_INT:
            w.writeVarI32((int32_t)e.ival);
            break;
        case metadata::TYPE_FLOAT:
            w.writeF32LE(e.fval);
            break;
        case metadata::TYPE_STRING:
            w.writeString(e.sval);
            break;
        case metadata::TYPE_SLOT:
            w.writeItemSlot(e.slotId, e.slotDamage, e.slotCount);
            break;
        case metadata::TYPE_POS:
            w.writeVarI32(e.px);
            w.writeVarI32(e.py);
            w.writeVarI32(e.pz);
            break;
        case metadata::TYPE_LONG:
            w.writeVarI64(e.ival);
            break;
        case metadata::TYPE_VECTOR3F:
            w.writeF32LE(e.fval);
            w.writeF32LE(e.fy);
            w.writeF32LE(e.fz);
            break;
        default:
            break;
        }
    }
}

bool readEntityMetadata(PacketReader& r, std::vector<EntityMetadataEntry>& entries) {
    uint32_t count = 0;
    if (!r.readVarU32(count))
        return false;
    entries.clear();
    entries.reserve(count);
    for (uint32_t i = 0; i < count && !r.eof(); ++i) {
        uint32_t key = 0, type = 0;
        if (!r.readVarU32(key) || !r.readVarU32(type))
            return false;
        EntityMetadataEntry e;
        e.index = key;
        e.type = (uint8_t)type;
        switch (e.type) {
        case metadata::TYPE_BYTE: {
            uint8_t b;
            if (!r.readU8(b))
                return false;
            e.ival = (int8_t)b;
            break;
        }
        case metadata::TYPE_SHORT: {
            uint16_t s;
            if (!r.readU16LE(s))
                return false;
            e.ival = (int16_t)s;
            break;
        }
        case metadata::TYPE_INT: {
            int32_t tmp = 0;
            if (!r.readVarI32(tmp))
                return false;
            e.ival = tmp;
            break;
        }
        case metadata::TYPE_FLOAT:
            if (!r.readF32LE(e.fval))
                return false;
            break;
        case metadata::TYPE_STRING:
            if (!r.readString(e.sval))
                return false;
            break;
        case metadata::TYPE_SLOT:
            if (!r.readItemSlot(e.slotId, e.slotDamage, e.slotCount, e.sval))
                return false;
            break;
        case metadata::TYPE_POS:
            if (!r.readVarI32(e.px) || !r.readVarI32(e.py) || !r.readVarI32(e.pz))
                return false;
            break;
        case metadata::TYPE_LONG:
            if (!r.readVarI64(e.ival))
                return false;
            break;
        case metadata::TYPE_VECTOR3F:
            if (!r.readF32LE(e.fval) || !r.readF32LE(e.fy) || !r.readF32LE(e.fz))
                return false;
            break;
        default:
            return false;
        }
        entries.push_back(std::move(e));
    }
    return true;
}

} // namespace cursestone::network::protocol
