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
// NBT.cpp — reader/writer implementation.
#include "NBT.h"
#include "../utils/Binary.h"
#include "tag/ByteArrayTag.h"
#include "tag/ByteTag.h"
#include "tag/CompoundTag.h"
#include "tag/DoubleTag.h"
#include "tag/EndTag.h"
#include "tag/FloatTag.h"
#include "tag/IntArrayTag.h"
#include "tag/IntTag.h"
#include "tag/ListTag.h"
#include "tag/LongTag.h"
#include "tag/ShortTag.h"
#include "tag/StringTag.h"

namespace cursestone::nbt {
namespace {

// Maximum nesting depth accepted by the parser. Vanilla NBT stays far below
// this; the cap turns a wire-controlled recursion (stack exhaustion) into a
// normal parse failure.
constexpr int MAX_DEPTH = 128;

// Read a uint16 length + bytes for a name field.
bool read_name(mcp_bstream_t* s, bool le, std::string& out) {
    uint16_t len;
    if (le ? mcp_bstream_read_u16_le(s, &len) : mcp_bstream_read_u16_be(s, &len))
        return false;
    if (mcp_bstream_remaining(s) < len)
        return false;
    out.resize(len);
    if (len && mcp_bstream_read_bytes(s, &out[0], len) != 0)
        return false;
    return true;
}

Tag* read_payload_depth(mcp_bstream_t* s, TagType type, bool le, int depth) {
    if (depth > MAX_DEPTH)
        return nullptr;
    switch (type) {
    case TAG_BYTE: {
        int8_t v;
        if (mcp_bstream_read_i8(s, &v) != 0)
            return nullptr;
        return new ByteTag(v);
    }
    case TAG_SHORT: {
        uint16_t v;
        if (le ? mcp_bstream_read_u16_le(s, &v) : mcp_bstream_read_u16_be(s, &v))
            return nullptr;
        return new ShortTag((int16_t)v);
    }
    case TAG_INT: {
        uint32_t v;
        if (le ? mcp_bstream_read_u32_le(s, &v) : mcp_bstream_read_u32_be(s, &v))
            return nullptr;
        return new IntTag((int32_t)v);
    }
    case TAG_LONG: {
        uint64_t v;
        if (le ? mcp_bstream_read_u64_le(s, &v) : mcp_bstream_read_u64_be(s, &v))
            return nullptr;
        return new LongTag((int64_t)v);
    }
    case TAG_FLOAT: {
        float v;
        if (le ? mcp_bstream_read_f32_le(s, &v) : mcp_bstream_read_f32_be(s, &v))
            return nullptr;
        return new FloatTag(v);
    }
    case TAG_DOUBLE: {
        double v;
        if (le ? mcp_bstream_read_f64_le(s, &v) : mcp_bstream_read_f64_be(s, &v))
            return nullptr;
        return new DoubleTag(v);
    }
    case TAG_BYTE_ARRAY: {
        uint32_t len;
        if (le ? mcp_bstream_read_u32_le(s, &len) : mcp_bstream_read_u32_be(s, &len))
            return nullptr;
        if (mcp_bstream_remaining(s) < len)
            return nullptr;
        auto* t = new ByteArrayTag();
        t->data.resize(len);
        if (len && mcp_bstream_read_bytes(s, t->data.data(), len) != 0) {
            delete t;
            return nullptr;
        }
        return t;
    }
    case TAG_STRING: {
        uint16_t len;
        if (le ? mcp_bstream_read_u16_le(s, &len) : mcp_bstream_read_u16_be(s, &len))
            return nullptr;
        if (mcp_bstream_remaining(s) < len)
            return nullptr;
        auto* t = new StringTag("");
        t->value.resize(len);
        if (len && mcp_bstream_read_bytes(s, &t->value[0], len) != 0) {
            delete t;
            return nullptr;
        }
        return t;
    }
    case TAG_LIST: {
        uint8_t et;
        if (mcp_bstream_read_u8(s, &et) != 0)
            return nullptr;
        uint32_t count;
        if (le ? mcp_bstream_read_u32_le(s, &count) : mcp_bstream_read_u32_be(s, &count))
            return nullptr;
        auto* list = new ListTag((TagType)et);
        if (et == TAG_END || count == 0) {
            // Empty list; nothing more to read.
            return list;
        }
        for (uint32_t i = 0; i < count; ++i) {
            Tag* child = read_payload_depth(s, (TagType)et, le, depth + 1);
            if (!child || !append(list, child)) {
                delete child; // the list keeps it when append succeeded
                delete list;
                return nullptr;
            }
        }
        return list;
    }
    case TAG_COMPOUND: {
        auto* comp = new CompoundTag();
        while (true) {
            uint8_t childType;
            if (mcp_bstream_read_u8(s, &childType) != 0) {
                delete comp;
                return nullptr;
            }
            if (childType == TAG_END)
                break;
            std::string name;
            if (!read_name(s, le, name)) {
                delete comp;
                return nullptr;
            }
            Tag* child = read_payload_depth(s, (TagType)childType, le, depth + 1);
            if (!child) {
                delete comp;
                return nullptr;
            }
            if (!name.empty())
                set_name(child, name.data(), name.size());
            // Move the parsed name into the entry instead of copying it a
            // second time out of the local string.
            if (!set_moved(comp, std::move(name), child)) {
                delete child;
                delete comp;
                return nullptr;
            }
        }
        return comp;
    }
    case TAG_INT_ARRAY: {
        uint32_t count;
        if (le ? mcp_bstream_read_u32_le(s, &count) : mcp_bstream_read_u32_be(s, &count))
            return nullptr;
        // The wire must actually carry `count` ints. Division (not count*4)
        // so the check itself cannot overflow on 32-bit size_t.
        if (count > mcp_bstream_remaining(s) / sizeof(int32_t))
            return nullptr;
        auto* t = new IntArrayTag();
        t->data.resize(count);
        for (uint32_t i = 0; i < count; ++i) {
            uint32_t v;
            if (le ? mcp_bstream_read_u32_le(s, &v) : mcp_bstream_read_u32_be(s, &v)) {
                delete t;
                return nullptr;
            }
            t->data[i] = (int32_t)v;
        }
        return t;
    }
    case TAG_END:
    default:
        return nullptr;
    }
}

Tag* read_root(mcp_bstream_t* s, bool le) {
    uint8_t type;
    if (mcp_bstream_read_u8(s, &type) != 0)
        return nullptr;
    if (type == TAG_END)
        return new EndTag();
    std::string name;
    if (!read_name(s, le, name))
        return nullptr;
    Tag* t = read_payload_depth(s, (TagType)type, le, 0);
    if (!t)
        return nullptr;
    if (!name.empty())
        set_name(t, name.data(), name.size());
    return t;
}

void write_root(mcp_bstream_t* s, const Tag* root, bool le) {
    if (!root) {
        mcp_bstream_write_u8(s, (uint8_t)TAG_END);
        return;
    }
    mcp_bstream_write_u8(s, (uint8_t)root->type);
    if (le)
        mcp_bstream_write_u16_le(s, (uint16_t)root->name.size());
    else
        mcp_bstream_write_u16_be(s, (uint16_t)root->name.size());
    if (!root->name.empty())
        mcp_bstream_write_bytes(s, root->name.data(), root->name.size());
    root->write_payload(s, le);
}

} // namespace

Tag* read(const uint8_t* data, size_t len, bool le) {
    try {
        mcp_bstream_t s;
        // Borrow the caller's buffer: the parse is synchronous and every
        // tag copies the strings and payloads it keeps, so the whole-input
        // copy the old init_read made per call bought nothing.
        mcp_bstream_init_read_borrow(&s, data, len);
        Tag* t = read_root(&s, le);
        mcp_bstream_free(&s);
        return t;
    } catch (...) {
        return nullptr;
    }
}

void write(const Tag* root, bool le, std::vector<uint8_t>& out) {
    out.clear();
    try {
        mcp_bstream_t s;
        // Attached mode: write_root encodes straight into `out` - no
        // temporary malloc stream and no whole-blob copy at the end.
        mcp_bstream_attach_vec(&s, &out);
        write_root(&s, root, le);
        mcp_bstream_free(&s); // nothing to free: out owns the bytes
    } catch (...) {
        out.clear();
    }
}


// ---- 1.1.x network flavor ------------------------------------------------
// Block entities and tile spawn compounds ride a different NBT encoding on
// the 110-113 wire: unsigned-varint name lengths, zigzag-varint Int/Long
// payloads, unsigned-varint string lengths and zigzag-varint array/list
// counts. Strings and names both use the PLAIN LEB128 length (no zigzag).
namespace {

void write_network_uvarint(mcp_bstream_t* s, uint64_t v) {
    uint8_t buf[10];
    size_t n = 0;
    do {
        uint8_t b = (uint8_t)(v & 0x7f);
        v >>= 7;
        if (v)
            b |= 0x80;
        buf[n++] = b;
    } while (v);
    mcp_bstream_write_bytes(s, buf, n);
}

bool read_network_uvarint(mcp_bstream_t* s, uint64_t& out) {
    uint64_t r = 0;
    int shift = 0;
    while (mcp_bstream_remaining(s) > 0) {
        uint8_t b = 0;
        if (mcp_bstream_read_u8(s, &b) != 0)
            return false;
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

void write_network_payload(mcp_bstream_t* s, const Tag* t) {
    switch (t->type) {
    case TAG_BYTE:
        mcp_bstream_write_i8(s, (int8_t)((const ByteTag*)t)->value);
        break;
    case TAG_SHORT:
        mcp_bstream_write_u16_le(s, (uint16_t)((const ShortTag*)t)->value);
        break;
    case TAG_INT:
        write_network_uvarint(s, (uint64_t)mcp_varint_zigzag_i32(((const IntTag*)t)->value));
        break;
    case TAG_LONG:
        write_network_uvarint(s, mcp_varint_zigzag_i64(((const LongTag*)t)->value));
        break;
    case TAG_FLOAT:
        mcp_bstream_write_f32_le(s, ((const FloatTag*)t)->value);
        break;
    case TAG_DOUBLE:
        mcp_bstream_write_f64_le(s, ((const DoubleTag*)t)->value);
        break;
    case TAG_BYTE_ARRAY: {
        const auto& d = ((const ByteArrayTag*)t)->data;
        write_network_uvarint(s, (uint64_t)mcp_varint_zigzag_i32((int32_t)d.size()));
        if (!d.empty())
            mcp_bstream_write_bytes(s, d.data(), d.size());
        break;
    }
    case TAG_STRING: {
        const std::string& v = ((const StringTag*)t)->value;
        write_network_uvarint(s, v.size());
        if (!v.empty())
            mcp_bstream_write_bytes(s, v.data(), v.size());
        break;
    }
    case TAG_LIST: {
        const ListTag* l = (const ListTag*)t;
        mcp_bstream_write_u8(s, (uint8_t)l->element_type);
        write_network_uvarint(s, (uint64_t)mcp_varint_zigzag_i32((int32_t)l->children.size()));
        for (const Tag* child : l->children)
            write_network_payload(s, child);
        break;
    }
    case TAG_COMPOUND: {
        const CompoundTag* c = (const CompoundTag*)t;
        for (const auto& e : c->entries) {
            if (!e.tag)
                continue;
            mcp_bstream_write_u8(s, (uint8_t)e.tag->type);
            write_network_uvarint(s, e.name.size());
            if (!e.name.empty())
                mcp_bstream_write_bytes(s, e.name.data(), e.name.size());
            write_network_payload(s, e.tag);
        }
        mcp_bstream_write_u8(s, (uint8_t)TAG_END);
        break;
    }
    case TAG_INT_ARRAY: {
        const auto& d = ((const IntArrayTag*)t)->data;
        write_network_uvarint(s, (uint64_t)mcp_varint_zigzag_i32((int32_t)d.size()));
        for (int32_t v : d)
            mcp_bstream_write_u32_le(s, (uint32_t)v);
        break;
    }
    default:
        break;
    }
}

void write_network_root(mcp_bstream_t* s, const Tag* root) {
    if (!root) {
        mcp_bstream_write_u8(s, (uint8_t)TAG_END);
        return;
    }
    mcp_bstream_write_u8(s, (uint8_t)root->type);
    write_network_uvarint(s, root->name.size());
    if (!root->name.empty())
        mcp_bstream_write_bytes(s, root->name.data(), root->name.size());
    write_network_payload(s, root);
}

Tag* read_network_payload(mcp_bstream_t* s, TagType type, int depth);

Tag* read_network_named(mcp_bstream_t* s, int depth) {
    if (depth > MAX_DEPTH)
        return nullptr;
    uint8_t type = 0;
    if (mcp_bstream_read_u8(s, &type) != 0)
        return nullptr;
    if (type == TAG_END)
        return nullptr;
    uint64_t nameLen = 0;
    if (!read_network_uvarint(s, nameLen) || mcp_bstream_remaining(s) < nameLen)
        return nullptr;
    std::string name;
    name.resize((size_t)nameLen);
    if (nameLen && mcp_bstream_read_bytes(s, &name[0], (size_t)nameLen) != 0)
        return nullptr;
    Tag* t = read_network_payload(s, (TagType)type, depth);
    if (!t)
        return nullptr;
    if (!name.empty())
        set_name(t, name.data(), name.size());
    return t;
}

Tag* read_network_payload(mcp_bstream_t* s, TagType type, int depth) {
    if (depth > MAX_DEPTH)
        return nullptr;
    switch (type) {
    case TAG_BYTE: {
        int8_t v;
        if (mcp_bstream_read_i8(s, &v) != 0)
            return nullptr;
        return new ByteTag(v);
    }
    case TAG_SHORT: {
        uint16_t v;
        if (mcp_bstream_read_u16_le(s, &v) != 0)
            return nullptr;
        return new ShortTag((int16_t)v);
    }
    case TAG_INT: {
        uint64_t u = 0;
        if (!read_network_uvarint(s, u))
            return nullptr;
        return new IntTag(mcp_varint_unzigzag_i32((uint32_t)u));
    }
    case TAG_LONG: {
        uint64_t u = 0;
        if (!read_network_uvarint(s, u))
            return nullptr;
        return new LongTag(mcp_varint_unzigzag_i64(u));
    }
    case TAG_FLOAT: {
        float v;
        if (mcp_bstream_read_f32_le(s, &v) != 0)
            return nullptr;
        return new FloatTag(v);
    }
    case TAG_DOUBLE: {
        double v;
        if (mcp_bstream_read_f64_le(s, &v) != 0)
            return nullptr;
        return new DoubleTag(v);
    }
    case TAG_BYTE_ARRAY: {
        uint64_t u = 0;
        if (!read_network_uvarint(s, u))
            return nullptr;
        int32_t len = mcp_varint_unzigzag_i32((uint32_t)u);
        if (len < 0 || (size_t)len > mcp_bstream_remaining(s))
            return nullptr;
        auto* t = new ByteArrayTag();
        t->data.resize((size_t)len);
        if (len && mcp_bstream_read_bytes(s, t->data.data(), (size_t)len) != 0) {
            delete t;
            return nullptr;
        }
        return t;
    }
    case TAG_STRING: {
        uint64_t len = 0;
        if (!read_network_uvarint(s, len) || mcp_bstream_remaining(s) < len)
            return nullptr;
        auto* t = new StringTag("");
        t->value.resize((size_t)len);
        if (len && mcp_bstream_read_bytes(s, &t->value[0], (size_t)len) != 0) {
            delete t;
            return nullptr;
        }
        return t;
    }
    case TAG_LIST: {
        uint8_t et = 0;
        if (mcp_bstream_read_u8(s, &et) != 0)
            return nullptr;
        uint64_t u = 0;
        if (!read_network_uvarint(s, u))
            return nullptr;
        int32_t count = mcp_varint_unzigzag_i32((uint32_t)u);
        if (count < 0)
            return nullptr;
        auto* list = new ListTag((TagType)et);
        if (et == TAG_END || count == 0)
            return list;
        for (int32_t i = 0; i < count; ++i) {
            Tag* child = read_network_payload(s, (TagType)et, depth + 1);
            if (!child || !append(list, child)) {
                delete child;
                delete list;
                return nullptr;
            }
        }
        return list;
    }
    case TAG_COMPOUND: {
        auto* comp = new CompoundTag();
        while (true) {
            uint64_t nameLen = 0;
            uint8_t childType = 0;
            if (mcp_bstream_read_u8(s, &childType) != 0) {
                delete comp;
                return nullptr;
            }
            if (childType == TAG_END)
                break;
            if (!read_network_uvarint(s, nameLen) || mcp_bstream_remaining(s) < nameLen) {
                delete comp;
                return nullptr;
            }
            std::string name;
            name.resize((size_t)nameLen);
            if (nameLen && mcp_bstream_read_bytes(s, &name[0], (size_t)nameLen) != 0) {
                delete comp;
                return nullptr;
            }
            Tag* child = read_network_payload(s, (TagType)childType, depth + 1);
            if (!child) {
                delete comp;
                return nullptr;
            }
            if (!name.empty())
                set_name(child, name.data(), name.size());
            if (!set_moved(comp, std::move(name), child)) {
                delete child;
                delete comp;
                return nullptr;
            }
        }
        return comp;
    }
    case TAG_INT_ARRAY: {
        uint64_t u = 0;
        if (!read_network_uvarint(s, u))
            return nullptr;
        int32_t count = mcp_varint_unzigzag_i32((uint32_t)u);
        if (count < 0 || (size_t)count > mcp_bstream_remaining(s) / sizeof(int32_t))
            return nullptr;
        auto* t = new IntArrayTag();
        t->data.resize((size_t)count);
        for (int32_t i = 0; i < count; ++i) {
            uint32_t v;
            if (mcp_bstream_read_u32_le(s, &v) != 0) {
                delete t;
                return nullptr;
            }
            t->data[(size_t)i] = (int32_t)v;
        }
        return t;
    }
    case TAG_END:
    default:
        return nullptr;
    }
}

} // namespace

Tag* read_network(const uint8_t* data, size_t len) {
    try {
        mcp_bstream_t s;
        mcp_bstream_init_read_borrow(&s, data, len);
        Tag* t = read_network_named(&s, 0);
        mcp_bstream_free(&s);
        return t;
    } catch (...) {
        return nullptr;
    }
}

void write_network(const Tag* root, std::vector<uint8_t>& out) {
    out.clear();
    try {
        mcp_bstream_t s;
        mcp_bstream_attach_vec(&s, &out);
        write_network_root(&s, root);
        mcp_bstream_free(&s);
    } catch (...) {
        out.clear();
    }
}

} // namespace cursestone::nbt
