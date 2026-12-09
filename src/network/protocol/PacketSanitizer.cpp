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
// PacketSanitizer.cpp — per-packet outbound byte validation.
//
// Layouts (all verified against the matching 1.1.x encode() in this repo;
// every numeric field is a little-endian value or a varint):
//   MoveEntity 0x12         [eid varint][x y z F32LE][pitch][headYaw][yaw][ground][teleported]
//   MovePlayer 0x13         [eid varint][x y z pitch yaw bodyYaw F32LE][mode][ground]
//                           [ridingEid varint][teleport cause/item LE i32 when mode 2]
//   SetEntityMotion 0x28    [eid varint][mx my mz F32LE]
//   AddEntity 0x0d          [eid varint x2][type uvarint][pos F32LE x3][speed F32LE x3]
//                           [pitch][yaw][attrs uvarint][metadata][links uvarint]
//   AddPlayer 0x0c          [uuid 16][name string][eid varint x2][pos F32LE x3]
//                           [speed F32LE x3][pitch][headYaw][yaw][slot][metadata]
//   AddItemEntity 0x0f      [eid varint x2][slot][pos F32LE x3][speed F32LE x3][metadata]
//   Explode 0x18            [x y z F32LE][radius varint (x32)][count uvarint]
//                           [records: 3 zigzag varints each]
//   UpdateAttributes 0x1e   [eid varint][count uvarint] then per entry
//                           [min max value default F32LE][name string]
//   SetEntityData 0x27      [eid varint][metadata: uvarint count, per entry
//                           (uvarint key, uvarint type, typed value)]
//   ContainerSetContent 0x34 [windowid uvarint][targetEid varint][count uvarint]
//                           [slots][hotbar block]
//                           slot: zigzag varint id; id<=0 -> 1 byte total, else
//                           zigzag varint aux + nbtLen U16LE + nbt + two
//                           varint-string lists
#include "PacketSanitizer.h"

#include "ContainerSetContentPacket.h" // SPECIAL_INVENTORY — hotbar block window

#include <bit>
#include <cstdio>
#include <cmath>

namespace cursestone::network::protocol {

namespace {

// NaN and ±Inf share the all-ones exponent. One AND, no compare against
// float constants: keeps the hot path in integer registers.
inline bool badF32(uint32_t bits) {
    return (bits & 0x7f800000u) == 0x7f800000u;
}

inline bool isInfBits(uint32_t bits) {
    return (bits & 0x7fffffffu) == 0x7f800000u;
}

inline float bitsToF32(uint32_t bits) {
    // C++20 bit conversion: a compile-time-checked reinterpret that every
    // supported toolchain (MSVC, GCC, Clang/NDK) lowers to a single register
    // move — no float arithmetic, no compiler-specific __builtin_memcpy.
    static_assert(sizeof(float) == sizeof(bits), "float must be 32-bit");
    return std::bit_cast<float>(bits);
}

// Violation builders. `field`/`problem` are static literals — no ownership,
// no allocation; the log formatter copies them into the report string.
SanitizeViolation badFloat(const char* field, uint32_t bits, size_t offset) {
    SanitizeViolation v;
    v.violated = true;
    v.field = field;
    v.problem = isInfBits(bits) ? "infinite" : "NaN";
    v.bits = bits;
    v.value = bitsToF32(bits);
    v.offset = offset;
    return v;
}
SanitizeViolation problem(const char* field, const char* what, size_t offset) {
    SanitizeViolation v;
    v.violated = true;
    v.field = field;
    v.problem = what;
    v.offset = offset;
    return v;
}

// Absolute bound for one packet body: the largest legitimate payload this
// server produces is a serialized chunk (~100 KB). Anything near 4 MiB is
// a producer bug and the client would OOM trying to inflate it.
constexpr size_t kMaxPayloadBytes = 4u * 1024u * 1024u;

// ---- 1.1.x walk helpers --------------------------------------------------
// Each helper advances `off` and returns false when the bytes run out or a
// varint is malformed. A false return at the caller means the client's
// parser would desync on this packet.

inline bool readUvarint(const uint8_t* p, size_t len, size_t& off, uint64_t& out) {
    uint64_t r = 0;
    int shift = 0;
    while (off < len) {
        const uint8_t b = p[off++];
        r |= (uint64_t)(b & 0x7f) << shift;
        if (!(b & 0x80)) {
            out = r;
            return true;
        }
        shift += 7;
        if (shift > 63)
            return false;
    }
    return false;
}

inline bool readVarint(const uint8_t* p, size_t len, size_t& off, int64_t& out) {
    uint64_t u = 0;
    if (!readUvarint(p, len, off, u))
        return false;
    out = (int64_t)(u >> 1) ^ -(int64_t)(u & 1);
    return true;
}

inline bool readF32le(const uint8_t* p, size_t len, size_t& off, uint32_t& bits) {
    if (off + 4 > len)
        return false;
    bits = (uint32_t)p[off] | (uint32_t)p[off + 1] << 8 | (uint32_t)p[off + 2] << 16 |
           (uint32_t)p[off + 3] << 24;
    off += 4;
    return true;
}

inline bool skipUuid(const uint8_t* p, size_t len, size_t& off) {
    if (off + 16 > len)
        return false;
    off += 16;
    return true;
}

inline bool skipString(const uint8_t* p, size_t len, size_t& off) {
    uint64_t n = 0;
    if (!readUvarint(p, len, off, n))
        return false;
    if (off + n > len)
        return false;
    off += (size_t)n;
    return true;
}

// Mirrors PacketWriter::writeItemSlot. Air consumes one byte.
inline bool skipSlot(const uint8_t* p, size_t len, size_t& off) {
    int64_t id = 0;
    if (!readVarint(p, len, off, id))
        return false;
    if (id <= 0)
        return true;
    int64_t aux = 0;
    if (!readVarint(p, len, off, aux))
        return false;
    if (off + 2 > len)
        return false;
    const size_t nbt = (size_t)p[off] | (size_t)p[off + 1] << 8;
    off += 2;
    if (off + nbt > len)
        return false;
    off += nbt;
    for (int list = 0; list < 2; ++list) {
        uint64_t count = 0;
        if (!readUvarint(p, len, off, count))
            return false;
        for (uint64_t i = 0; i < count; ++i) {
            if (!skipString(p, len, off))
                return false;
        }
    }
    return true;
}

// Mirrors writeEntityMetadata: unsigned varint count, then per entry an
// unsigned varint key, unsigned varint type and the typed value.
inline bool skipMetadata(const uint8_t* p, size_t len, size_t& off, bool& badFloatHit,
                         uint32_t& badBits, size_t& badOffset) {
    badFloatHit = false;
    uint64_t count = 0;
    if (!readUvarint(p, len, off, count))
        return false;
    if (count > 1024)
        return false;
    for (uint64_t i = 0; i < count; ++i) {
        uint64_t key = 0, type = 0;
        if (!readUvarint(p, len, off, key) || !readUvarint(p, len, off, type))
            return false;
        switch (type) {
        case 0: // byte
            if (off + 1 > len)
                return false;
            off += 1;
            break;
        case 1: // short (LE)
            if (off + 2 > len)
                return false;
            off += 2;
            break;
        case 3: // float (LE)
        {
            uint32_t bits = 0;
            if (!readF32le(p, len, off, bits))
                return false;
            if (badF32(bits)) {
                badFloatHit = true;
                badBits = bits;
                badOffset = off - 4;
                return true;
            }
            break;
        }
        case 2: // int (zigzag varint)
        case 7: { // long (zigzag varlong)
            int64_t v = 0;
            if (!readVarint(p, len, off, v))
                return false;
            break;
        }
        case 4: // string
            if (!skipString(p, len, off))
                return false;
            break;
        case 5: // slot
            if (!skipSlot(p, len, off))
                return false;
            break;
        case 6: // pos: three zigzag varints
        {
            for (int k = 0; k < 3; ++k) {
                int64_t v = 0;
                if (!readVarint(p, len, off, v))
                    return false;
            }
            break;
        }
        case 8: // vector3f: three LE floats
        {
            for (int k = 0; k < 3; ++k) {
                uint32_t bits = 0;
                if (!readF32le(p, len, off, bits))
                    return false;
                if (badF32(bits)) {
                    badFloatHit = true;
                    badBits = bits;
                    badOffset = off - 4;
                    return true;
                }
            }
            break;
        }
        default:
            return false;
        }
    }
    return true;
}

// ---- per-packet validators ---------------------------------------------

SanitizeViolation checkMoveEntity(const uint8_t* p, size_t len) {
    size_t off = 0;
    int64_t eid = 0;
    if (!readVarint(p, len, off, eid))
        return problem("body", "truncated eid varint", len);
    static const char* kFields[3] = {"x", "y", "z"};
    for (int i = 0; i < 3; ++i) {
        uint32_t bits = 0;
        if (!readF32le(p, len, off, bits))
            return problem("body", "truncated position block", off);
        if (badF32(bits))
            return badFloat(kFields[i], bits, off - 4);
    }
    return {};
}

SanitizeViolation checkMovePlayer(const uint8_t* p, size_t len) {
    size_t off = 0;
    int64_t eid = 0;
    if (!readVarint(p, len, off, eid))
        return problem("body", "truncated eid varint", len);
    static const char* kFields[6] = {"x", "y", "z", "pitch", "yaw", "bodyYaw"};
    for (int i = 0; i < 6; ++i) {
        uint32_t bits = 0;
        if (!readF32le(p, len, off, bits))
            return problem("body", "truncated position block", off);
        if (badF32(bits))
            return badFloat(kFields[i], bits, off - 4);
    }
    return {};
}

SanitizeViolation checkSetEntityMotion(const uint8_t* p, size_t len) {
    if (len == 0)
        return {};
    size_t off = 0;
    int64_t eid = 0;
    if (!readVarint(p, len, off, eid))
        return problem("body", "truncated eid varint", len);
    static const char* kFields[3] = {"motionX", "motionY", "motionZ"};
    for (int i = 0; i < 3; ++i) {
        uint32_t bits = 0;
        if (!readF32le(p, len, off, bits))
            return problem("body", "truncated motion block", off);
        if (badF32(bits))
            return badFloat(kFields[i], bits, off - 4);
    }
    return {};
}

SanitizeViolation checkAddEntity(const uint8_t* p, size_t len) {
    size_t off = 0;
    int64_t eid = 0;
    uint64_t type = 0;
    if (!readVarint(p, len, off, eid) || !readVarint(p, len, off, eid) ||
        !readUvarint(p, len, off, type))
        return problem("body", "truncated entity id/type block", len);
    static const char* kFields[8] = {"x", "y", "z", "speedX", "speedY", "speedZ",
                                     "pitch", "yaw"};
    for (int i = 0; i < 8; ++i) {
        uint32_t bits = 0;
        if (!readF32le(p, len, off, bits))
            return problem("body", "truncated spawn block", off);
        if (badF32(bits))
            return badFloat(kFields[i], bits, off - 4);
    }
    bool hit = false;
    uint32_t fbits = 0;
    size_t foff = 0;
    if (!skipMetadata(p, len, off, hit, fbits, foff))
        return problem("metadata", "walk out of bounds (parser desync)", off);
    if (hit)
        return badFloat("metadata float", fbits, foff);
    return {};
}

SanitizeViolation checkAddPlayer(const uint8_t* p, size_t len) {
    size_t off = 0;
    if (!skipUuid(p, len, off))
        return problem("body", "truncated uuid", len);
    if (!skipString(p, len, off))
        return problem("username", "length prefix exceeds payload", off);
    int64_t eid = 0;
    if (!readVarint(p, len, off, eid) || !readVarint(p, len, off, eid))
        return problem("body", "truncated entity id block", off);
    static const char* kFields[9] = {"x", "y", "z", "speedX", "speedY", "speedZ",
                                     "pitch", "headYaw", "yaw"};
    for (int i = 0; i < 9; ++i) {
        uint32_t bits = 0;
        if (!readF32le(p, len, off, bits))
            return problem("body", "truncated spawn block", off);
        if (badF32(bits))
            return badFloat(kFields[i], bits, off - 4);
    }
    if (!skipSlot(p, len, off))
        return problem("slot", "slot walk out of bounds", off);
    bool hit = false;
    uint32_t fbits = 0;
    size_t foff = 0;
    if (!skipMetadata(p, len, off, hit, fbits, foff))
        return problem("metadata", "walk out of bounds (parser desync)", off);
    if (hit)
        return badFloat("metadata float", fbits, foff);
    return {};
}

SanitizeViolation checkAddItemEntity(const uint8_t* p, size_t len) {
    size_t off = 0;
    int64_t eid = 0;
    if (!readVarint(p, len, off, eid) || !readVarint(p, len, off, eid))
        return problem("body", "truncated entity id block", len);
    if (!skipSlot(p, len, off))
        return problem("slot", "slot walk out of bounds", off);
    static const char* kFields[6] = {"x", "y", "z", "speedX", "speedY", "speedZ"};
    for (int i = 0; i < 6; ++i) {
        uint32_t bits = 0;
        if (!readF32le(p, len, off, bits))
            return problem("body", "truncated position/velocity block", off);
        if (badF32(bits))
            return badFloat(kFields[i], bits, off - 4);
    }
    bool hit = false;
    uint32_t fbits = 0;
    size_t foff = 0;
    if (!skipMetadata(p, len, off, hit, fbits, foff))
        return problem("metadata", "walk out of bounds (parser desync)", off);
    if (hit)
        return badFloat("metadata float", fbits, foff);
    return {};
}

SanitizeViolation checkExplode(const uint8_t* p, size_t len) {
    static const char* kFields[4] = {"x", "y", "z", "radius"};
    size_t off = 0;
    for (int i = 0; i < 4; ++i) {
        uint32_t bits = 0;
        if (!readF32le(p, len, off, bits))
            return problem("body", "truncated position/radius block", off);
        if (badF32(bits))
            return badFloat(kFields[i], bits, off - 4);
    }
    uint64_t count = 0;
    if (!readUvarint(p, len, off, count))
        return problem("records", "truncated record count", off);
    // Every record carries at least three one-byte varints.
    if (count > (len - off) || count * 3 > len - off)
        return problem("records", "record count exceeds payload", off);
    return {};
}

SanitizeViolation checkUpdateAttributes(const uint8_t* p, size_t len) {
    size_t off = 0;
    int64_t eid = 0;
    if (!readVarint(p, len, off, eid))
        return problem("body", "truncated eid varint", len);
    uint64_t count = 0;
    if (!readUvarint(p, len, off, count))
        return problem("entry count", "truncated count", off);
    if (count > 256)
        return problem("entry count", "absurd count (> 256)", off);
    static const char* kFields[4] = {"attribute min", "attribute max", "attribute value",
                                     "attribute default"};
    for (uint64_t i = 0; i < count; ++i) {
        for (int k = 0; k < 4; ++k) {
            uint32_t bits = 0;
            if (!readF32le(p, len, off, bits))
                return problem("entries", "entry walk out of bounds", off);
            if (badF32(bits))
                return badFloat(kFields[k], bits, off - 4);
        }
        if (!skipString(p, len, off))
            return problem("attribute name", "length prefix exceeds payload", off);
    }
    return {};
}

SanitizeViolation checkSetEntityData(const uint8_t* p, size_t len) {
    size_t off = 0;
    int64_t eid = 0;
    if (!readVarint(p, len, off, eid))
        return problem("body", "truncated eid varint", len);
    bool hit = false;
    uint32_t fbits = 0;
    size_t foff = 0;
    if (!skipMetadata(p, len, off, hit, fbits, foff))
        return problem("metadata", "walk out of bounds (parser desync)", off);
    if (hit)
        return badFloat("metadata float", fbits, foff);
    return {};
}

SanitizeViolation checkContainerSetContent(const uint8_t* p, size_t len) {
    size_t off = 0;
    uint64_t windowid = 0;
    int64_t targetEid = 0;
    if (!readUvarint(p, len, off, windowid) || !readVarint(p, len, off, targetEid))
        return problem("body", "truncated header", len);
    uint64_t count = 0;
    if (!readUvarint(p, len, off, count))
        return problem("slot count", "truncated count", off);
    // Pre-filter only: the legitimate maximum is the creative catalog
    // (~570 slots measured live), so anything past 2048 is garbage; smaller
    // garbage counts are caught by the payload walk below.
    if (count > 2048)
        return problem("slot count", "absurd count (> 2048)", off);
    for (uint64_t i = 0; i < count; ++i) {
        if (!skipSlot(p, len, off))
            return problem("slots", "slot walk out of bounds (parser desync)", off);
    }
    // Trailing hotbar block: unsigned varint count, and when the window is
    // the player inventory (SPECIAL_INVENTORY) with a non-zero count, that
    // many zigzag varint link indices.
    uint64_t hotbar = 0;
    if (!readUvarint(p, len, off, hotbar))
        return problem("hotbar count", "missing trailing count", off);
    if (windowid == ContainerSetContentPacket::SPECIAL_INVENTORY && hotbar > 0) {
        for (uint64_t i = 0; i < hotbar; ++i) {
            int64_t idx = 0;
            if (!readVarint(p, len, off, idx))
                return problem("hotbar", "list exceeds payload (parser desync)", off);
        }
    }
    return {};
}

} // namespace

SanitizeViolation sanitizeOutbound(uint8_t pid, const uint8_t* payload, size_t len) {
    if (payload == nullptr)
        return problem("body", "null payload", 0);
    if (len > kMaxPayloadBytes)
        return problem("body", "payload exceeds 4 MiB", 0);
    switch (pid) {
    case MOVE_ENTITY_PACKET:
        return checkMoveEntity(payload, len);
    case MOVE_PLAYER_PACKET:
        return checkMovePlayer(payload, len);
    case SET_ENTITY_MOTION_PACKET:
        return checkSetEntityMotion(payload, len);
    case ADD_ENTITY_PACKET:
        return checkAddEntity(payload, len);
    case ADD_PLAYER_PACKET:
        return checkAddPlayer(payload, len);
    case ADD_ITEM_ENTITY_PACKET:
        return checkAddItemEntity(payload, len);
    case EXPLODE_PACKET:
        return checkExplode(payload, len);
    case UPDATE_ATTRIBUTES_PACKET:
        return checkUpdateAttributes(payload, len);
    case SET_ENTITY_DATA_PACKET:
        return checkSetEntityData(payload, len);
    case CONTAINER_SET_CONTENT_PACKET:
        return checkContainerSetContent(payload, len);
    default:
        return {};
    }
}

std::string hexPreview(const uint8_t* payload, size_t len, size_t max_bytes) {
    std::string out;
    if (payload == nullptr)
        return out;
    size_t cap = len < max_bytes ? len : max_bytes;
    out.reserve(cap * 3 + 4);
    char tmp[4];
    for (size_t i = 0; i < cap; ++i) {
        std::snprintf(tmp, sizeof(tmp), "%02x ", payload[i]);
        out += tmp;
    }
    if (len > cap)
        out += "...";
    return out;
}

std::string formatSuspectFloat(double v, uint32_t bits) {
    if (std::isnan(v)) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "NaN(0x%08x)", bits);
        return buf;
    }
    if (std::isinf(v)) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%cInf(0x%08x)", v < 0 ? '-' : '+', bits);
        return buf;
    }
    char buf[48];
    std::snprintf(buf, sizeof(buf), "%.4f", v);
    return buf;
}

} // namespace cursestone::network::protocol
