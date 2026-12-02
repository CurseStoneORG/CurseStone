/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
| \__/\ |_| | |  \__ \  __/\__/ / || (_) | | | |  __/
| \____/\__,_|_|  |___/\___\____/ \__\___/|_| |_|\___|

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
#include "world/MobChunkCodec.h"

#include <cmath>
#include <cstdio>
#include <cstring>

#include "entity/EntityTypes.h"
#include "nbt/NBT.h"
#include "nbt/tag/ByteArrayTag.h"
#include "nbt/tag/CompoundTag.h"
#include "nbt/tag/FloatTag.h"
#include "nbt/tag/ListTag.h"
#include "nbt/tag/StringTag.h"
#include "world/format/Chunk.h"

namespace cursestone::world {
namespace {

// Parse-time sanity bounds (shared by the chunk-blob and legacy-file
// readers). The era world is [0, 255] high and the horizontal border is
// the +-30000000 the portals.dat reader already draws; the health
// ceiling only rejects garbage (the largest registry value is a
// wither-scale number far below it).
constexpr double kMaxCoord = 30000000.0;
constexpr float kMaxSavedHealth = 4096.0f;

// The row-kind byte ("Kind" tag): 0 is the vanilla sentinel - a mob
// record with no object body - and every object row writes its record's
// registry::EntityWireKind value plus one, so the sentinel can never
// collide with a plugin row and the mapping stays a single rule.
constexpr uint8_t kRowVanilla = kPersistedRowVanilla;
constexpr uint8_t kRowMobObject = kPersistedRowMobObject;
constexpr uint8_t kRowHumanBody = kPersistedRowHumanBody;
constexpr uint8_t kRowItemObject = kPersistedRowItemObject;
constexpr uint8_t kMaxRowKind = kRowItemObject;

// The id marker of an object row whose registry id is 0 or whose type
// name the registry no longer answers (a player-face human body carries
// no registry id by design). Decoding never special-cases it: the
// object-row path resolves the name and falls back to type 0, which is
// exactly the row that wrote it.
constexpr const char* kHumanBodyMarker = "human";
constexpr const char* kUnknownObjectMarker = "plugin";

// Structural sanity + rotation wrap for one decoded row. Returns false
// when the row must be dropped. Vanilla rows demand a live registry id;
// object rows carry the id their wire face needs (a human body may ride
// 0 - the player-list face never reads it).
bool sanitizeRow(PersistedMob* m) {
    if (m->row_kind == kRowVanilla) {
        if (m->type <= 0 || m->type > 1000000)
            return false;
    } else if (m->type < 0 || m->type > 1000000) {
        return false;
    }
    if (!std::isfinite(m->x) || !std::isfinite(m->y) || !std::isfinite(m->z) ||
        !std::isfinite(m->yaw) || !std::isfinite(m->pitch) ||
        !std::isfinite(m->head_yaw) ||
        !std::isfinite(m->health) || !std::isfinite(m->max_health))
        return false;
    if (m->x < -kMaxCoord || m->x > kMaxCoord || m->z < -kMaxCoord ||
        m->z > kMaxCoord || m->y < 0.0 || m->y > 255.0)
        return false;
    if (m->health <= 0.0f || m->health > kMaxSavedHealth ||
        m->max_health <= 0.0f || m->max_health > kMaxSavedHealth)
        return false;
    m->yaw = std::fmod(m->yaw, 360.0f);
    m->head_yaw = std::fmod(m->head_yaw, 360.0f);
    m->pitch = std::fmod(m->pitch, 360.0f);
    return true;
}

// Reads one float out of an NBT list; missing/out-of-range/wrong-type
// elements come back as the fallback so a short list still decodes into
// the sanitize check instead of crashing.
float listFloat(const nbt::Tag* list, size_t index, float fallback) {
    if (!list || nbt::type_of(list) != nbt::TAG_LIST || index >= nbt::size(list))
        return fallback;
    const nbt::Tag* e = nbt::at(list, index);
    if (!e || nbt::type_of(e) != nbt::TAG_FLOAT)
        return fallback;
    return static_cast<const nbt::FloatTag*>(e)->value;
}

// Reads the geometry + health half every row shape shares.
void readGeometry(const nbt::Tag* root, PersistedMob* m) {
    m->x = listFloat(nbt::get(root, "Pos"), 0, (float)0.0);
    m->y = listFloat(nbt::get(root, "Pos"), 1, (float)0.0);
    m->z = listFloat(nbt::get(root, "Pos"), 2, (float)0.0);
    m->yaw = listFloat(nbt::get(root, "Rotation"), 0, 0.0f);
    m->pitch = listFloat(nbt::get(root, "Rotation"), 1, 0.0f);
    // Rows saved before the head-sync work carry no HeadYaw: the head
    // rode the body rotation, which is exactly the fallback.
    m->head_yaw = nbt::get_float(root, "HeadYaw", m->yaw);
    m->health = nbt::get_float(root, "Health", 0.0f);
    m->max_health = nbt::get_float(root, "MaxHealth", 0.0f);
}

// Reads the custom-skin bytes of a row. Skin data is binary RGBA and
// regularly contains 0x00 bytes: the byte-array tag is the exact-bytes
// channel this code writes, and the string tag is the legacy channel
// worlds saved by older builds wrote (their blobs were already
// C-string-truncated at the first 0x00 - reading them back verbatim
// lets the restore's wire-size check decide their fate, exactly as
// those builds did).
void readSkinData(const nbt::Tag* root, std::string* out) {
    const nbt::Tag* tag = nbt::get(root, "SkinData");
    if (!tag) {
        out->clear();
        return;
    }
    size_t len = 0;
    if (nbt::type_of(tag) == nbt::TAG_BYTE_ARRAY) {
        if (const uint8_t* bytes = nbt::byte_array_data(tag, &len)) {
            out->assign(reinterpret_cast<const char*>(bytes), len);
            return;
        }
        out->clear();
        return;
    }
    if (nbt::type_of(tag) == nbt::TAG_STRING) {
        const char* s = nbt::get_string(root, "SkinData", "");
        if (s)
            *out = s;
        return;
    }
    out->clear();
}

// Field format of one legacy mobs.dat line: type x y z yaw pitch health
// max_health.
constexpr int kLegacyLineFields = 8;

// Parses one legacy line; returns false for blank or malformed rows.
bool parseLegacyMobLine(const char* line, PersistedMob* out) {
    PersistedMob m;
    int type = 0;
    if (std::sscanf(line, " %d %lf %lf %lf %f %f %f %f", &type, &m.x, &m.y,
                    &m.z, &m.yaw, &m.pitch, &m.health, &m.max_health) !=
        kLegacyLineFields)
        return false;
    m.type = type;
    m.head_yaw = m.yaw; // Legacy rows carry one rotation; the head rode it.
    if (!sanitizeRow(&m))
        return false;
    *out = m;
    return true;
}

// Decodes one legacy "npc" row (the pre-generic builds' specialized NPC
// marker). Read-only compatibility: nothing writes this shape anymore,
// but an old world's bodies must still come back. The old face contract
// maps onto the generic row kinds - a row without a FaceType byte rode
// the player-list face (a human body, wire id 0), a row with one rode
// the AddEntityPacket face of that mob id (a mob-kind object).
bool decodeLegacyNpcRow(const nbt::Tag* root, PersistedMob* out) {
    PersistedMob m;
    m.name_tag = nbt::get_string(root, "Nametag", "");
    m.skin_id = nbt::get_string(root, "SkinId", "");
    readSkinData(root, &m.skin_data);
    m.no_ai = nbt::get_byte(root, "NoAI", 1) != 0;
    // Face: absent (0) = the player face, every pre-entity-face row's
    // exact shape. A positive byte is the entity network id the body
    // drew with; the restore re-validates it against the registry.
    if (const uint8_t face = (uint8_t)nbt::get_byte(root, "FaceType", 0); face >= 1) {
        m.row_kind = kRowMobObject;
        m.type = (int32_t)face;
    } else {
        m.row_kind = kRowHumanBody;
        m.type = 0;
    }
    readGeometry(root, &m);
    if (!sanitizeRow(&m))
        return false;
    *out = m;
    return true;
}

} // namespace

std::vector<uint8_t> MobChunkCodec::encodeBlob(const PersistedMob& mob) {
    nbt::CompoundTag root("");
    // Object rows may carry a type the registry does not name (a
    // player-face human body has no registry id at all): the marker
    // keeps the row well-formed and the Kind tag carries the semantics.
    const char* typeName = entity::mobTypeName(mob.type);
    if (!typeName || typeName[0] == '\0') {
        typeName = mob.row_kind == kRowHumanBody ? kHumanBodyMarker
                                                 : kUnknownObjectMarker;
    }
    nbt::set_string(&root, "id", typeName);

    nbt::Tag* pos = new nbt::ListTag("Pos", nbt::TAG_FLOAT);
    nbt::append(pos, new nbt::FloatTag((float)mob.x));
    nbt::append(pos, new nbt::FloatTag((float)mob.y));
    nbt::append(pos, new nbt::FloatTag((float)mob.z));
    nbt::set(&root, "Pos", pos);

    nbt::Tag* rot = new nbt::ListTag("Rotation", nbt::TAG_FLOAT);
    nbt::append(rot, new nbt::FloatTag(mob.yaw));
    nbt::append(rot, new nbt::FloatTag(mob.pitch));
    nbt::set(&root, "Rotation", rot);

    // Head facing: an optional tag so pre-head-sync readers just ignore
    // it and post-head-sync readers fall back to the body yaw when it is
    // missing - no world-format break in either direction.
    nbt::set_float(&root, "HeadYaw", mob.head_yaw);

    nbt::set_float(&root, "Health", mob.health);
    nbt::set_float(&root, "MaxHealth", mob.max_health);

    if (mob.row_kind != kRowVanilla) {
        // Object-row tags. Written unconditionally where absence has a
        // meaning (Kind, NoAI) and only when populated where absence is
        // the compact form (Nametag, the skin pair), so an untouched
        // roster always byte-compares equal.
        nbt::set_byte(&root, "Kind", (int8_t)mob.row_kind);
        nbt::set_byte(&root, "NoAI", mob.no_ai ? 1 : 0);
        if (!mob.name_tag.empty())
            nbt::set_string(&root, "Nametag", mob.name_tag.c_str());
        if (!mob.skin_id.empty())
            nbt::set_string(&root, "SkinId", mob.skin_id.c_str());
        // The exact RGBA bytes - a byte array, never a C string: skin
        // data is binary and carries 0x00 bytes the string helpers
        // would truncate.
        if (!mob.skin_data.empty()) {
            nbt::set(&root, "SkinData",
                     new nbt::ByteArrayTag("SkinData",
                                           reinterpret_cast<const uint8_t*>(
                                               mob.skin_data.data()),
                                           mob.skin_data.size()));
        }
    }

    std::vector<uint8_t> buf;
    nbt::write(&root, /*little_endian=*/true, buf);
    return buf;
}

bool MobChunkCodec::decodeBlob(const uint8_t* data, size_t len, PersistedMob* out) {
    if (!data || len == 0 || !out)
        return false;
    nbt::Tag* root = nbt::read(data, len, /*little_endian=*/true);
    if (!root || nbt::type_of(root) != nbt::TAG_COMPOUND) {
        delete root;
        return false;
    }

    PersistedMob m;
    const char* name = nbt::get_string(root, "id", "");
    if (!name || name[0] == '\0') {
        delete root;
        return false;
    }
    // Object rows carry their wire kind; every row without a Kind tag
    // (and every vanilla row) is a plain mob record. Kind decides the
    // path BEFORE the name resolves: object rows may carry a marker (a
    // player-face human body has no registry id) or a type whose plugin
    // is not loaded, and both still restore through the World's generic
    // fallback instead of vanishing.
    const uint8_t kind = (uint8_t)nbt::get_byte(root, "Kind", 0);
    if (kind > kRowVanilla && kind <= kMaxRowKind) {
        m.row_kind = kind;
        // The registry name resolves when the type is known; a marker or
        // an unloaded plugin name leaves type 0 (sanitize allows it for
        // object rows).
        entity::mobTypeFromName(name, &m.type);
        m.name_tag = nbt::get_string(root, "Nametag", "");
        m.skin_id = nbt::get_string(root, "SkinId", "");
        readSkinData(root, &m.skin_data);
        m.no_ai = nbt::get_byte(root, "NoAI", 0) != 0;
    } else {
        // The legacy "npc" marker is not a registry name: those rows
        // decode through their own (read-only) shape onto the generic
        // kinds.
        if (std::strcmp(name, "npc") == 0) {
            const bool ok = decodeLegacyNpcRow(root, &m);
            delete root;
            if (!ok)
                return false;
            *out = m;
            return true;
        }
        if (!entity::mobTypeFromName(name, &m.type)) {
            delete root;
            return false;
        }
    }
    readGeometry(root, &m);
    delete root;

    if (!sanitizeRow(&m))
        return false;
    *out = m;
    return true;
}

bool MobChunkCodec::writeChunkEntities(mcp_chunk_t* chunk,
                                       const std::vector<PersistedMob>& mobs) {
    if (!chunk)
        return false;

    // Build the whole replacement list first, then swap it in only when
    // the bytes differ: an unchanged mob roster must not dirty the chunk
    // (the async writer would recompress and rewrite the region for
    // nothing on every save pass).
    std::vector<std::vector<uint8_t>> blobs;
    blobs.reserve(mobs.size());
    for (const PersistedMob& m : mobs) {
        std::vector<uint8_t> b = encodeBlob(m);
        if (!b.empty())
            blobs.push_back(std::move(b));
    }

    bool changed = chunk->entity_count != blobs.size();
    if (!changed) {
        for (size_t i = 0; i < blobs.size(); ++i) {
            if (chunk->entity_lens[i] != blobs[i].size() ||
                std::memcmp(chunk->entities[i], blobs[i].data(),
                            blobs[i].size()) != 0) {
                changed = true;
                break;
            }
        }
    }
    if (!changed)
        return false;

    mcp_chunk_clear_entities(chunk);
    for (const std::vector<uint8_t>& b : blobs)
        mcp_chunk_add_entity(chunk, b.data(), b.size());
    return true;
}

std::vector<PersistedMob> MobChunkCodec::readChunkEntities(const mcp_chunk_t* chunk) {
    std::vector<PersistedMob> out;
    if (!chunk || chunk->entity_count == 0 || !chunk->entities || !chunk->entity_lens)
        return out;
    out.reserve(chunk->entity_count);
    for (size_t i = 0; i < chunk->entity_count; ++i) {
        const uint8_t* blob = chunk->entities[i];
        size_t len = chunk->entity_lens[i];
        if (!blob || len == 0)
            continue;
        PersistedMob m;
        if (decodeBlob(blob, len, &m))
            out.push_back(m);
    }
    return out;
}

std::vector<PersistedMob> MobChunkCodec::loadLegacyMobsDat(const std::string& path) {
    std::vector<PersistedMob> out;
    FILE* f = std::fopen(path.c_str(), "r");
    if (!f)
        return out; // No legacy file: nothing to migrate.
    char line[160];
    while (std::fgets(line, sizeof(line), f)) {
        PersistedMob m;
        if (parseLegacyMobLine(line, &m))
            out.push_back(m);
    }
    std::fclose(f);
    return out;
}

} // namespace cursestone::world
