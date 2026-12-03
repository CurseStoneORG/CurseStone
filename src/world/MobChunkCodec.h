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
// MobChunkCodec — the serialization seam between the world's entities and
// the chunk entity lists inside the region files (.mca).
//
// Entities are chunk state, exactly like blocks and tile entities: every
// chunk's Anvil NBT carries an "Entities" list and each entity rides it as
// one little-endian NBT compound blob (the same blob channel
// mcp_chunk_t already round-trips through anvil_chunk_encode/decode).
// The World rebuilds a chunk's list from its live records whenever the
// entities of that chunk changed, and re-creates records from the list
// when the chunk (re)enters the level — so an entity lives and dies with
// its chunk and there is no side file left to drift out of sync.
//
// ONE row shape serves every persisted entity: vanilla mob records and
// plugin-built entity objects share the same struct, the same tags and
// the same codec paths. There is no entity-kind-specific storage route.
//
// Blob layout (one per entity, little-endian like every chunk-embedded
// blob; the region writer re-serializes big-endian):
//
//   CompoundTag {
//     "id"       : String  — registry name ("sheep", "zombie_pigman")
//                            or an object-row marker (see "Kind" below)
//     "Pos"      : List<FLOAT>[3] — feet position
//     "Rotation" : List<FLOAT>[2] — yaw, pitch
//     "Health"   : FLOAT
//     "MaxHealth": FLOAT
//     -- HeadYaw, optional: rows saved before the head-sync work carry no
//     "HeadYaw"  : FLOAT      tag and decode with head yaw = body yaw.
//     -- The tags below ride ONLY plugin entity-object rows (rows whose
//        body is a live entity::Entity object; a vanilla row never
//        carries them, so vanilla output stays byte-identical):
//     "Kind"     : Byte    — the wire kind of the object's record plus
//                            one (0 is the vanilla sentinel): 1 = a
//                            Mob-kind object, 2 = a HumanNpc-kind body,
//                            3 = an Item-kind object.
//     "Nametag"  : String  — the object's wire nametag (absent when empty)
//     "SkinId"   : String  — custom skin id (absent when empty)
//     "SkinData" : BYTE_ARRAY — the exact RGBA bytes of the custom skin
//                            (absent when empty). A byte array on purpose:
//                            skin data is binary and regularly contains
//                            0x00 bytes, which a TAG_String read through
//                            the C-string helpers truncates. Worlds saved
//                            by builds that stored TAG_String skin data
//                            still decode through the string fallback,
//                            and a blob whose byte count is no longer a
//                            wire-safe size re-resolves to the default
//                            skin at restore.
//     "NoAI"     : Byte
//   }
//
// The runtime eid is deliberately NOT stored (ids are allocated fresh
// whenever the chunk loads), and knockback / death-window state is
// transient by design. Structural sanity (finite numbers, world bounds,
// sane health ceilings) is checked here; registry membership is
// re-validated by the World on restore, so the format layer never
// drifts from the entity registry.
#pragma once
#include "cursestone/CsExport.h"
#include <cstdint>
#include <string>
#include <vector>

#include "world/format/Chunk.h" // mcp_chunk_t (chunk entity blob channel)

namespace cursestone::world {

/**
 * @brief The PersistedMob::row_kind values — the shared vocabulary between
 *        the codec and the world's restore.
 *
 * 0 is the vanilla sentinel (a plain mob record with no object body); every
 * object row writes its record's registry::EntityWireKind value (Mob=0,
 * HumanNpc=1, Item=2) plus one, so the sentinel can never collide with a
 * plugin row.
 */
inline constexpr uint8_t kPersistedRowVanilla = 0;    ///< A plain mob record.
inline constexpr uint8_t kPersistedRowMobObject = 1;  ///< AddEntityPacket face.
inline constexpr uint8_t kPersistedRowHumanBody = 2;  ///< Player-list face.
inline constexpr uint8_t kPersistedRowItemObject = 3; ///< Item-entity face.

/**
 * @brief One persisted entity: the subset of a world record (and, for
 *        plugin entity objects, of the live object body) that survives a
 *        chunk unload or a restart.
 *
 * Plain struct on purpose — it is copied out of the world's mob map under
 * the mob lock and dropped right after the write. The plugin-object fields
 * keep their default values for vanilla rows, so every vanilla aggregate
 * keeps its exact historical bytes.
 */
struct CS_API PersistedMob {
    int32_t type = 0; ///< Protocol-84 network id (entity::EntityTypes).
    /// Feet position (the record is the wire-position authority).
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    /// Body facing.
    float yaw = 0.0f;
    float pitch = 0.0f;
    /**
     * Head facing, persisted as the optional "HeadYaw" float tag. Rows
     * saved before the head-sync work (and the legacy mobs.dat lines)
     * decode with head yaw equal to body yaw — the rotation those rows
     * carried.
     */
    float head_yaw = 0.0f;
    float health = 0.0f;     ///< Current health (sanity-capped on decode).
    float max_health = 0.0f; ///< Health ceiling (sanity-capped on decode).

    // ---- Plugin entity-object fields (defaults keep vanilla rows
    // byte-identical; see the Kind tag in the layout comment) ----
    /// The wire kind of the object's record plus one; 0 = a vanilla mob
    /// record (no object body).
    uint8_t row_kind = 0;
    std::string name_tag;  ///< The object's wire nametag ("" = none).
    std::string skin_id;   ///< Custom skin id ("" = none; human bodies only).
    /**
     * Exact RGBA bytes ("" = the default pair re-resolves at restore;
     * human bodies only).
     */
    std::string skin_data;
    bool no_ai = false;    ///< The object's NoAI flag.
};

/**
 * @brief The serialization seam between the world's entities and the chunk
 *        entity lists inside the region files (.mca).
 *
 * @details Entities are chunk state, exactly like blocks and tile entities:
 * every chunk's Anvil NBT carries an "Entities" list and each entity rides
 * it as one little-endian NBT compound blob (the same blob channel
 * mcp_chunk_t round-trips through anvil_chunk_encode/decode). ONE row shape
 * serves every persisted entity — vanilla mob records and plugin-built
 * entity objects share the same struct, the same tags and the same codec
 * paths; there is no entity-kind-specific storage route. See the blob
 * layout comment at the top of this header.
 *
 * The runtime eid is deliberately NOT stored (ids are allocated fresh
 * whenever the chunk loads), and knockback / death-window state is
 * transient by design. Structural sanity (finite numbers, world bounds,
 * sane health ceilings) is checked here; registry membership is
 * re-validated by the World on restore, so the format layer never drifts
 * from the entity registry.
 */
class CS_API MobChunkCodec {
  public:
    /**
     * @brief Serializes one entity as a little-endian NBT compound blob.
     *
     * @param mob The row to serialize (vanilla or object fields per its
     *            row_kind).
     * @return The little-endian blob bytes; never empty.
     */
    static std::vector<uint8_t> encodeBlob(const PersistedMob& mob);

    /**
     * @brief Parses one blob. Tolerant by contract: a corrupted row must
     *        never cost the chunk its other entities.
     *
     * @details Returns false for malformed, out-of-range or unresolvable
     * rows (missing id/Pos, non-finite numbers, world bounds, dead health
     * values, a name the registry does not answer on a row without a Kind
     * tag); rotations are wrapped into the wire ranges so hand-edited data
     * cannot push a weird yaw through the spawn packet. Object rows (rows
     * carrying a Kind tag) may name themselves with a marker instead of a
     * registry name and restore through the World's generic fallback.
     *
     * @param data The blob bytes (never null when @p len > 0).
     * @param len  The blob byte count.
     * @param out  Receives the decoded row on success; untouched on
     *             failure.
     * @return True when @p out holds a valid row.
     */
    static bool decodeBlob(const uint8_t* data, size_t len, PersistedMob* out);

    /**
     * @brief Replaces the chunk's whole entity list with fresh blobs for
     *        @p mobs.
     *
     * @param chunk The owning chunk (its entity blob slots are replaced).
     * @param mobs  The full roster for this chunk.
     * @return True when the on-chunk bytes actually changed — the caller
     *         marks the chunk dirty only then, so an unchanged entity
     *         roster never triggers a pointless chunk rewrite.
     */
    static bool writeChunkEntities(mcp_chunk_t* chunk,
                                   const std::vector<PersistedMob>& mobs);

    /**
     * @brief Reads every parsable entity row back out of a chunk's entity
     *        list.
     *
     * @param chunk The chunk to read from.
     * @return The decoded rows, in slot order; malformed rows are skipped.
     */
    static std::vector<PersistedMob> readChunkEntities(const mcp_chunk_t* chunk);

    /**
     * @brief One-time importer for the legacy side file
     *        ("<world dir>/mobs.dat" of builds that persisted mobs outside
     *        the region files).
     *
     * @param path The mobs.dat path (plain text rows; see
     *             parseLegacyMobLine in the .cpp for the field format).
     * @return Every well-formed row; a hand-corrupted line costs one mob
     *         instead of the migration. Empty when the file is absent.
     *
     * @note Called once by the World constructor; the file is retired
     *       after a successful import (the World owns that flow).
     */
    static std::vector<PersistedMob> loadLegacyMobsDat(const std::string& path);
};

} // namespace cursestone::world
