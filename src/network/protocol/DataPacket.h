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
// DataPacket — base class for all MCPE protocol-84 packets.
// Provides:
//   - getPid() / NETWORK_ID (subclass override)
//   - decode() / encode() — serializes/deserializes the packet body
//   - putPacketId() — writes the leading 1-byte ID + subclient prefix
//   - decode() helper that returns a Packet* subclass via the registry
//
// C++20. Uses std::vector<uint8_t> for buffers (memory-safe, no manual free).
#pragma once
#include "cursestone/CsExport.h"

#include "Info.h"
#include "../../utils/Binary.h"
#include <vector>
#include <cstdint>
#include <memory>
#include <span>
#include <string> // required because writeBEString/writeString take const std::string&

namespace cursestone::network::protocol {

class CS_API DataPacket {
  public:
    virtual ~DataPacket() = default;
    virtual uint8_t pid() const = 0;

    // Encode this packet into `out` (without leading ID byte).
    virtual void encode(std::vector<uint8_t>& out) const = 0;
    // Decode from `in` (without leading ID byte). Returns true on success.
    virtual bool decode(const uint8_t* data, size_t len) = 0;

    // True if this packet type is allowed before login (LoginPacket itself,
    // Ping, etc.). Default is false; subclasses override.
    virtual bool canBeSentBeforeLogin() const {
        return false;
    }

    // Whether the packet needs to be sent over a reliable ordered channel.
    // Default true; subclasses override for unreliable or sequenced packets.
    virtual bool isReliableOrdered() const {
        return true;
    }

    // Serialize the full packet (leading ID byte + body) into `out`.
    void writePacket(std::vector<uint8_t>& out) const {
        out.push_back(pid());
        encode(out);
    }
};

// Cursor-based decoder. Wraps a byte span and reads little-endian values.
class CS_API PacketReader {
  public:
    PacketReader(const uint8_t* data, size_t len) : data_(data), len_(len), off_(0) {
    }

    bool eof() const {
        return off_ >= len_;
    }
    size_t remaining() const {
        return off_ < len_ ? len_ - off_ : 0;
    }
    const uint8_t* ptr() const {
        return data_ + off_;
    }

    bool readU8(uint8_t& v);
    bool readI8(int8_t& v);
    bool readU16LE(uint16_t& v);
    bool readU32LE(uint32_t& v);
    bool readU64LE(uint64_t& v);
    bool readF32LE(float& v);
    bool readF64LE(double& v);
    // Big-endian readers (the reference server uses putInt/putLong which are BE).
    bool readU16BE(uint16_t& v);
    bool readI16BE(int16_t& v);
    bool readU32BE(uint32_t& v);
    bool readI32BE(int32_t& v);
    bool readU64BE(uint64_t& v);
    bool readI64BE(int64_t& v);
    bool readF32BE(float& v);
    bool readF64BE(double& v);
    bool readBytes(uint8_t* out, size_t n);
    // Advances the cursor by `n` without copying.
    bool skipBytes(size_t n);
    bool readString(std::string& out);   // VarUInt length + bytes
    bool readBEString(std::string& out); // 2-byte BE length + bytes
    bool readLEString(std::string& out); // 2-byte LE length + bytes
    bool readVarU32(uint32_t& v);
    bool readVarU64(uint64_t& v);
    bool readVarI32(int32_t& v);
    bool readVarI64(int64_t& v);
    // 1.1.x block position: zigzag varint x, unsigned varint y, zigzag varint z.
    bool readBlockCoords(int32_t& x, int32_t& y, int32_t& z);
    // Fully signed variant (three zigzag varints), used by explosion records.
    bool readSignedBlockCoords(int32_t& x, int32_t& y, int32_t& z);
    // 1.1.x UUID: four little-endian ints in part1, part0, part3, part2 order.
    // Returns the canonical dashed lowercase hex form.
    bool readUuid(std::string& out);
    // 1.1.x item stack: zigzag varint id (<=0 is air), zigzag varint aux
    // ((damage << 8) | count), LE u16 NBT length + NBT, then the
    // canPlaceOn / canDestroy varint string lists. Air consumes one byte.
    bool readItemSlot(uint16_t& id, uint16_t& damage, int& count, std::string& nbt);

  private:
    const uint8_t* data_;
    size_t len_;
    size_t off_;
};

// Cursor-based encoder. Appends little-endian values to a std::vector.
class CS_API PacketWriter {
  public:
    explicit PacketWriter(std::vector<uint8_t>& out) : out_(out) {
    }

    // Grow the backing buffer once when the caller knows the encoded size
    // ahead of time (chunk binaries, skins, creative item lists).
    void reserve(size_t n) {
        out_.reserve(n);
    }

    // ---- Single byte ----
    void writeU8(uint8_t v) {
        out_.push_back(v);
    }
    void writeI8(int8_t v) {
        out_.push_back((uint8_t)v);
    }

    // ---- Little-endian primitives ----
    void writeU16LE(uint16_t v) {
        out_.push_back((uint8_t)(v));
        out_.push_back((uint8_t)(v >> 8));
    }
    void writeU32LE(uint32_t v) {
        for (int i = 0; i < 4; ++i)
            out_.push_back((uint8_t)(v >> (i * 8)));
    }
    void writeU64LE(uint64_t v) {
        for (int i = 0; i < 8; ++i)
            out_.push_back((uint8_t)(v >> (i * 8)));
    }
    void writeF32LE(float v) {
        uint32_t u;
        memcpy(&u, &v, 4);
        writeU32LE(u);
    }
    void writeF64LE(double v) {
        uint64_t u;
        memcpy(&u, &v, 8);
        writeU64LE(u);
    }

    // ---- Big-endian primitives ----
    // The reference server uses putInt/putLong/putShort/putFloat which are big-endian
    // (32-bit big-endian write).
    // MCPE protocol 84 wire format expects BE for almost all numeric fields.
    void writeU16BE(uint16_t v) {
        out_.push_back((uint8_t)(v >> 8));
        out_.push_back((uint8_t)(v));
    }
    void writeI16BE(int16_t v) {
        writeU16BE((uint16_t)v);
    }
    void writeU32BE(uint32_t v) {
        out_.push_back((uint8_t)(v >> 24));
        out_.push_back((uint8_t)(v >> 16));
        out_.push_back((uint8_t)(v >> 8));
        out_.push_back((uint8_t)(v));
    }
    void writeI32BE(int32_t v) {
        writeU32BE((uint32_t)v);
    }
    void writeU64BE(uint64_t v) {
        for (int i = 7; i >= 0; --i)
            out_.push_back((uint8_t)(v >> (i * 8)));
    }
    void writeI64BE(int64_t v) {
        writeU64BE((uint64_t)v);
    }
    void writeF32BE(float v) {
        uint32_t u;
        memcpy(&u, &v, 4);
        writeU32BE(u);
    }
    void writeF64BE(double v) {
        uint64_t u;
        memcpy(&u, &v, 8);
        writeU64BE(u);
    }

    // BE-prefixed string: 2-byte BE length + bytes. Mirrors the reference server putString.
    void writeBEString(const std::string& s) {
        // The 0.15 field carries a u16 length; truncate oversized strings
        // instead of wrapping the length while writing every byte.
        size_t n = s.size() > 65535 ? 65535 : s.size();
        writeU16BE(static_cast<uint16_t>(n));
        reserveBulk(n);
        out_.insert(out_.end(), s.data(), s.data() + n);
    }
    // VarInt-prefixed string (used by some newer fields).
    void writeString(const std::string& s) {
        writeVarU32(static_cast<uint32_t>(s.size()));
        reserveBulk(s.size());
        out_.insert(out_.end(), s.data(), s.data() + s.size());
    }
    void writeBytes(const uint8_t* p, size_t n) {
        reserveBulk(n);
        out_.insert(out_.end(), p, p + n);
    }
    void writeVarU32(uint32_t v) {
        uint8_t buf[5];
        size_t n = mcp_varint_write_u32(buf, v);
        out_.insert(out_.end(), buf, buf + n);
    }
    void writeVarU64(uint64_t v) {
        uint8_t buf[10];
        size_t n = mcp_varint_write_u64(buf, v);
        out_.insert(out_.end(), buf, buf + n);
    }
    void writeVarI32(int32_t v) {
        writeVarU32(mcp_varint_zigzag_i32(v));
    }
    void writeVarI64(int64_t v) {
        writeVarU64(mcp_varint_zigzag_i64(v));
    }
    // 1.1.x block position: zigzag varint x, unsigned varint y, zigzag varint z.
    void writeBlockCoords(int32_t x, int32_t y, int32_t z) {
        writeVarI32(x);
        writeVarU32((uint32_t)y);
        writeVarI32(z);
    }
    // Fully signed variant (three zigzag varints), used by explosion records.
    void writeSignedBlockCoords(int32_t x, int32_t y, int32_t z) {
        writeVarI32(x);
        writeVarI32(y);
        writeVarI32(z);
    }
    // 1.1.x UUID: four little-endian ints in part1, part0, part3, part2 order.
    // Accepts the canonical dashed (or brace-wrapped) hex form.
    void writeUuid(const std::string& uuid);
    // 1.1.x item stack: zigzag varint id (id 0 serializes as a single zero
    // varint), zigzag varint aux ((damage << 8) | count), LE u16 NBT length +
    // NBT, then the canPlaceOn / canDestroy varint string lists.
    void writeItemSlot(uint16_t id, uint16_t damage, int count, const std::string& nbt = "") {
        if (id == 0) {
            writeVarU32(0);
            return;
        }
        writeVarI32((int32_t)id);
        writeVarI32((int32_t)(((uint32_t)(damage & 0x7fff) << 8) | ((uint32_t)count & 0xff)));
        writeU16LE((uint16_t)nbt.size());
        reserveBulk(nbt.size());
        out_.insert(out_.end(), nbt.begin(), nbt.end());
        writeVarU32(0); // canPlaceOn entry count
        writeVarU32(0); // canDestroy entry count
    }

  private:
    // Bulk appends reserve their exact destination size so a large payload
    // (chunk binaries, skin data) lands in a single allocation instead of
    // paying the geometric growth path, which memcpy's the whole buffer on
    // every doubling. Small writes keep the amortized push_back behavior.
    static constexpr size_t kBulkReserveBytes = 4096;
    void reserveBulk(size_t n) {
        if (n >= kBulkReserveBytes)
            out_.reserve(out_.size() + n);
    }
    std::vector<uint8_t>& out_;
};

// 1.1.x entity metadata value types (Entity::DATA_TYPE_*).
namespace metadata {
constexpr uint8_t TYPE_BYTE = 0;
constexpr uint8_t TYPE_SHORT = 1;
constexpr uint8_t TYPE_INT = 2;
constexpr uint8_t TYPE_FLOAT = 3;
constexpr uint8_t TYPE_STRING = 4;
constexpr uint8_t TYPE_SLOT = 5;
constexpr uint8_t TYPE_POS = 6;
constexpr uint8_t TYPE_LONG = 7;
constexpr uint8_t TYPE_VECTOR3F = 8;
} // namespace metadata

// One entity metadata property. Shared by SetEntityData, AddPlayer,
// AddEntity and AddItemEntity — the 1.1.x wire block is a count prefix
// followed by (varint key, varint type, typed value) entries.
struct CS_API EntityMetadataEntry {
    uint32_t index = 0;
    uint8_t type = metadata::TYPE_BYTE;
    int64_t ival = 0;               // BYTE / SHORT / INT / LONG
    float fval = 0.0f;              // FLOAT / VECTOR3F (fx, fy, fz)
    float fy = 0.0f, fz = 0.0f;     // VECTOR3F secondary components
    std::string sval;               // STRING
    int32_t px = 0, py = 0, pz = 0; // POS (block coordinates)
    uint16_t slotId = 0;            // SLOT value
    uint16_t slotDamage = 0;
    int slotCount = 0;
};

// Serialize the 1.1.x metadata block (count + entries) into `out`.
void CS_API writeEntityMetadata(std::vector<uint8_t>& out,
                                const std::vector<EntityMetadataEntry>& entries);
// Parse the 1.1.x metadata block starting at the reader cursor.
bool CS_API readEntityMetadata(PacketReader& r, std::vector<EntityMetadataEntry>& entries);

} // namespace cursestone::network::protocol
