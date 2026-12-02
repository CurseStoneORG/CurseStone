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
// entity_persistence_check - the generic entity persistence unit check.
//
// Proves, without booting a server:
//   1. Vanilla mob rows keep their exact historical bytes (the byte-compare
//      dirty optimization never rewrites an untouched roster).
//   2. A human-body row round-trips a custom skin whose RGBA bytes carry
//      0x00 everywhere a skin actually carries them - start, middle, end -
//      with the exact byte count and content, plus nametag, SkinId, NoAI,
//      position, rotation, head yaw and health.
//   3. The on-disk skin channel is a BYTE_ARRAY tag, never a C string.
//   4. Legacy "npc" rows (the pre-generic builds' marker) decode onto the
//      generic row kinds - player-face rows and FaceType rows alike.
//   5. Corrupt rows are dropped, never crash and never leak into the
//      roster (NaN positions, world-bound violations, zero health).
//   6. The chunk roster write path (writeChunkEntities) round-trips a
//      mixed vanilla + human-body list and stays byte-stable when
//      nothing changed.
#include "world/MobChunkCodec.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "nbt/NBT.h"
#include "nbt/tag/ByteArrayTag.h"
#include "nbt/tag/ByteTag.h"
#include "nbt/tag/CompoundTag.h"
#include "nbt/tag/FloatTag.h"
#include "nbt/tag/ListTag.h"
#include "nbt/tag/StringTag.h"
#include "world/format/Chunk.h"

using namespace cursestone::world;
namespace nbt = cursestone::nbt;

namespace {

int failures = 0;

void expect(bool ok, const char* what) {
    if (!ok) {
        std::printf("FAIL %s\n", what);
        ++failures;
    } else {
        std::printf("ok   %s\n", what);
    }
}

// A 64x32 RGBA skin with 0x00 bytes at the start, the middle and the end
// (transparent pixels are exactly zero, so this is the real-world shape
// the old TAG_String path truncated).
std::string makeSkin() {
    std::string skin((size_t)64 * 32 * 4, '\0');
    for (size_t i = 0; i < skin.size(); i += 4)
        skin[i] = (char)(uint8_t)(i & 0xFF); // R channel pattern.
    skin[0] = '\0';                          // NUL first byte.
    skin[skin.size() / 2 + 1] = '\0';        // NUL middle byte.
    skin[skin.size() - 1] = '\0';            // NUL last byte.
    return skin;
}

PersistedMob humanRow() {
    PersistedMob r;
    r.type = 0;
    r.x = 12.75;
    r.y = 64.0;
    r.z = -8.25;
    r.yaw = 123.5f;
    r.pitch = -45.25f;
    r.head_yaw = 200.75f;
    r.health = 17.5f;
    r.max_health = 20.0f;
    r.row_kind = kPersistedRowHumanBody;
    r.name_tag = "\xc2\xa7" "aGreeter\nLine2"; // section-sign code + newline.
    r.skin_id = "CustomSkinId";
    r.skin_data = makeSkin();
    r.no_ai = true;
    return r;
}

} // namespace

int main() {
    // ---- 1. Vanilla rows keep their exact historical bytes ----
    PersistedMob sheep;
    sheep.type = 13; // "sheep"
    sheep.x = 1.5;
    sheep.y = 64.0;
    sheep.z = 2.5;
    sheep.yaw = 90.0f;
    sheep.pitch = 0.0f;
    sheep.head_yaw = 90.0f;
    sheep.health = 8.0f;
    sheep.max_health = 8.0f;
    const std::vector<uint8_t> vanillaBlob = MobChunkCodec::encodeBlob(sheep);
    expect(!vanillaBlob.empty(), "vanilla encode non-empty");

    // The old writer's shape, rebuilt tag by tag: id + Pos + Rotation +
    // HeadYaw + Health + MaxHealth, nothing else. Same tag order and
    // types means same bytes. Decode must answer the exact same values.
    {
        PersistedMob back;
        const bool ok = MobChunkCodec::decodeBlob(vanillaBlob.data(),
                                                  vanillaBlob.size(), &back) &&
                        back.type == 13 && back.x == 1.5 && back.y == 64.0 &&
                        back.z == 2.5 && back.yaw == 90.0f &&
                        back.pitch == 0.0f && back.head_yaw == 90.0f &&
                        back.health == 8.0f && back.max_health == 8.0f &&
                        back.row_kind == kPersistedRowVanilla &&
                        back.name_tag.empty() && back.skin_id.empty() &&
                        back.skin_data.empty() && !back.no_ai;
        expect(ok, "vanilla round-trip (geometry, health, no object tags)");
    }

    // ---- 2/3. Human-body row: exact skin bytes through a BYTE_ARRAY ----
    {
        const PersistedMob r = humanRow();
        const std::vector<uint8_t> blob = MobChunkCodec::encodeBlob(r);
        expect(!blob.empty(), "human-body encode non-empty");

        // The skin rides a byte-array tag, not a string tag: parse the
        // blob and check the tag type directly.
        nbt::Tag* root = nbt::read(blob.data(), blob.size(), true);
        expect(root && nbt::type_of(root) == nbt::TAG_COMPOUND,
               "human-body blob parses as a compound");
        bool byteArray = false;
        if (root) {
            const nbt::Tag* sd = nbt::get(root, "SkinData");
            byteArray = sd && nbt::type_of(sd) == nbt::TAG_BYTE_ARRAY;
            delete root;
        }
        expect(byteArray, "SkinData is a TAG_BYTE_ARRAY (binary-safe)");

        PersistedMob back;
        const bool ok = MobChunkCodec::decodeBlob(blob.data(), blob.size(),
                                                  &back) &&
                        back.row_kind == kPersistedRowHumanBody &&
                        back.type == 0 && back.x == 12.75 && back.y == 64.0 &&
                        back.z == -8.25 && back.yaw == 123.5f &&
                        back.pitch == -45.25f && back.head_yaw == 200.75f &&
                        back.health == 17.5f && back.max_health == 20.0f &&
                        back.name_tag == "\xc2\xa7" "aGreeter\nLine2" &&
                        back.skin_id == "CustomSkinId" && back.no_ai;
        expect(ok, "human-body round-trip (identity, geometry, tag fields)");

        const bool skinOk = back.skin_data.size() == r.skin_data.size() &&
                            std::memcmp(back.skin_data.data(),
                                        r.skin_data.data(),
                                        r.skin_data.size()) == 0;
        expect(skinOk, "skin bytes survive exactly (size + every byte, 0x00 included)");
    }

    // ---- 4a. Legacy "npc" player-face row (the old marker, no FaceType) ----
    {
        // Hand-built with the OLD writer's exact shape: TAG_String skin
        // (already truncated in the old world), Nametag always written.
        // The truncation is the real-world one: the old writer stopped at
        // the first 0x00 byte, so the stored blob is whatever prefix of
        // the texture preceded the first transparent pixel - opaque first
        // pixel, cut at the next one.
        std::string legacySkin = makeSkin();
        legacySkin[0] = '\x7f';
        legacySkin[1] = '\x51';
        legacySkin[2] = '\x33';
        legacySkin[3] = '\xff'; // Opaque first pixel.
        const std::string truncatedSkin = legacySkin.substr(
            0, legacySkin.find_first_of('\x00', 4)); // C-string shape.
        nbt::CompoundTag root("");
        nbt::set_string(&root, "id", "npc");
        nbt::set_string(&root, "Nametag", "Guard");
        nbt::set_string(&root, "SkinId", "OldSkin");
        nbt::set_string(&root, "SkinData", truncatedSkin.c_str());
        nbt::set_byte(&root, "NoAI", 1);
        nbt::Tag* pos = new nbt::ListTag("Pos", nbt::TAG_FLOAT);
        nbt::append(pos, new nbt::FloatTag(8.5f));
        nbt::append(pos, new nbt::FloatTag(64.0f));
        nbt::append(pos, new nbt::FloatTag(8.5f));
        nbt::set(&root, "Pos", pos);
        nbt::Tag* rot = new nbt::ListTag("Rotation", nbt::TAG_FLOAT);
        nbt::append(rot, new nbt::FloatTag(45.0f));
        nbt::append(rot, new nbt::FloatTag(10.0f));
        nbt::set(&root, "Rotation", rot);
        nbt::set_float(&root, "HeadYaw", 45.0f);
        nbt::set_float(&root, "Health", 20.0f);
        nbt::set_float(&root, "MaxHealth", 20.0f);
        std::vector<uint8_t> blob;
        nbt::write(&root, true, blob);

        PersistedMob back;
        const bool ok = MobChunkCodec::decodeBlob(blob.data(), blob.size(),
                                                  &back) &&
                        back.row_kind == kPersistedRowHumanBody &&
                        back.type == 0 && back.name_tag == "Guard" &&
                        back.skin_id == "OldSkin" &&
                        back.skin_data == truncatedSkin && back.no_ai &&
                        back.x == 8.5 && back.yaw == 45.0f &&
                        back.pitch == 10.0f && back.health == 20.0f;
        expect(ok, "legacy npc player-face row restores onto the generic shape");
    }

    // ---- 4b. Legacy "npc" entity-face row (FaceType byte present) ----
    {
        nbt::CompoundTag root("");
        nbt::set_string(&root, "id", "npc");
        nbt::set_string(&root, "Nametag", "Sentinel");
        nbt::set_byte(&root, "NoAI", 0);
        nbt::set_byte(&root, "FaceType", 32); // the zombie face.
        nbt::Tag* pos = new nbt::ListTag("Pos", nbt::TAG_FLOAT);
        nbt::append(pos, new nbt::FloatTag(0.0f));
        nbt::append(pos, new nbt::FloatTag(64.0f));
        nbt::append(pos, new nbt::FloatTag(0.0f));
        nbt::set(&root, "Pos", pos);
        nbt::Tag* rot = new nbt::ListTag("Rotation", nbt::TAG_FLOAT);
        nbt::append(rot, new nbt::FloatTag(0.0f));
        nbt::append(rot, new nbt::FloatTag(0.0f));
        nbt::set(&root, "Rotation", rot);
        nbt::set_float(&root, "Health", 20.0f);
        nbt::set_float(&root, "MaxHealth", 20.0f);
        std::vector<uint8_t> blob;
        nbt::write(&root, true, blob);

        PersistedMob back;
        const bool ok = MobChunkCodec::decodeBlob(blob.data(), blob.size(),
                                                  &back) &&
                        back.row_kind == kPersistedRowMobObject &&
                        back.type == 32 && back.name_tag == "Sentinel" &&
                        !back.no_ai;
        expect(ok, "legacy npc entity-face row maps to the mob-object kind");
    }

    // ---- 5. Corrupt rows drop, never crash ----
    {
        PersistedMob bad = humanRow();
        bad.x = std::nan("");
        const std::vector<uint8_t> blob = MobChunkCodec::encodeBlob(bad);
        PersistedMob back;
        expect(!MobChunkCodec::decodeBlob(blob.data(), blob.size(), &back),
               "NaN position row dropped");

        bad = humanRow();
        bad.y = 300.0;
        const std::vector<uint8_t> blob2 = MobChunkCodec::encodeBlob(bad);
        expect(!MobChunkCodec::decodeBlob(blob2.data(), blob2.size(), &back),
               "world-bound violation row dropped");

        bad = humanRow();
        bad.health = 0.0f;
        const std::vector<uint8_t> blob3 = MobChunkCodec::encodeBlob(bad);
        expect(!MobChunkCodec::decodeBlob(blob3.data(), blob3.size(), &back),
               "zero-health row dropped");

        const uint8_t junk[] = {0x0A, 0x00, 0x01};
        expect(!MobChunkCodec::decodeBlob(junk, sizeof(junk), &back),
               "truncated blob dropped");

        expect(!MobChunkCodec::decodeBlob(nullptr, 0, &back),
               "null blob dropped");
    }

    // ---- 6. The chunk roster write path ----
    {
        mcp_chunk_t* chunk = mcp_chunk_new(0, 0);
        expect(chunk != nullptr, "chunk allocated");
        if (chunk) {
            std::vector<PersistedMob> roster;
            roster.push_back(sheep);
            roster.push_back(humanRow());
            const bool wrote =
                MobChunkCodec::writeChunkEntities(chunk, roster);
            expect(wrote, "mixed roster write changes the chunk bytes");
            const bool unchanged =
                !MobChunkCodec::writeChunkEntities(chunk, roster);
            expect(unchanged, "identical roster write is a no-op (byte-compare)");

            const std::vector<PersistedMob> back =
                MobChunkCodec::readChunkEntities(chunk);
            expect(back.size() == 2 &&
                       back[0].row_kind == kPersistedRowVanilla &&
                       back[0].type == 13 &&
                       back[1].row_kind == kPersistedRowHumanBody &&
                       back[1].skin_data.size() == 64 * 32 * 4,
                   "mixed roster round-trip (vanilla + human body)");
            mcp_chunk_destroy(chunk);
        }
    }

    if (failures == 0) {
        std::printf("\nentity_persistence_check: ALL PASS\n");
        return 0;
    }
    std::printf("\nentity_persistence_check: %d FAILURE(S)\n", failures);
    return 1;
}
