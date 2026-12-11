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
// Generator — abstract world generator interface.
// Mirrors the reference server's the reference server API: a generator is
// asked to populate a chunk's terrain, biomes and features. Generators
// run on AsyncPool workers (one chunk at a time), so implementations must
// be self-contained and stateless w.r.t. the main thread (the seed is
// the only state).
//
// CRITICAL: each generator defines its OWN spawn point via getSpawn().
// This mirrors the era reference where Normal returns (127.5, 128, 127.5), Flat
// returns (128, floorLevel, 128), and Nether returns (128, 64, 128).
// The World no longer hardcodes a spawn position — it asks the generator.
#pragma once
#include "cursestone/CsExport.h"
#include "world/format/Chunk.h"
#include "math/Vector3.h"
#include <stdint.h>

namespace cursestone::world::generator {

class CS_API TerrainNoise; // defined in TerrainShape.h

// NOTE: generation runs one chunk per task on an AsyncPool worker, so
// ctx lives and dies on a single thread: a plain non-owning pointer is
// safe.
struct CS_API GenerationContext {
    int64_t seed; // world seed
    int32_t chunk_x;
    int32_t chunk_z;
    const uint8_t* biomes_in; // optional input biome map (256 bytes), NULL = generate
    mcp_chunk_t* chunk;       // target chunk — generator fills sections + biomes + heightmap

    // OPT (slow generation): noise shared between Normal::generate and
    // the populators of the SAME chunk. A TerrainNoise built with
    // ctx.seed and owned by whoever creates it (Normal::generate, in
    // the same scope as ctx). NULL = the populator builds its own
    // (default behavior; code that value-initializes ctx{} is
    // unaffected).
    //
    // Why it MATTERS: building TerrainNoise costs ~17 ms (8 layers of
    // PerlinNoise + the 5-field calibration, 5 x 4096 samples) — each
    // populator building its own per chunk would waste ~85 ms of
    // identical work per chunk.
    void* noise_cache = nullptr; // opaque TerrainNoise*, avoids depending on the header
};

class CS_API Generator {
  public:
    virtual ~Generator() = default;
    virtual const char* name() const = 0;

    // Phase 1: terrain + biomes + heightmap
    virtual void generate(GenerationContext& ctx) = 0;

    // Phase 2: features (trees, ores, grass, flowers, caves) — may
    // touch neighbouring chunks; called after terrain_populated=true.
    virtual void populate(GenerationContext& ctx) = 0;

    // Returns the world spawn position for this generator type.
    // Mirrors the reference server's Generator.getSpawn() — each generator type
    // defines its own spawn (Normal, Flat, Nether all differ).
    // The World calls this on first load to set the spawn point.
    virtual mcp_vector3_t getSpawn() const = 0;

    // Deterministic populate ordering (no-ops by default). VgenSource
    // overrides these so concurrent workers reproduce the vanilla chunk
    // order exactly — see vgen/PopulateGate.h for why chunk output is
    // order-sensitive. The default suits generators whose populate does
    // not depend on neighbour populate order.
    //
    //   preparePopulateDeps — runs on the generate task: pre-creates the
    //     structure starts this chunk's window would claim and records
    //     the chunks that share them.
    //   populateRegister — claims a gate slot when the request is
    //     accepted (before any task runs).
    //   populateTryEnter — non-blocking: false means "lower-ranked
    //     dependencies still running, re-queue and retry"; true means the
    //     populate turn is held and populateMarkDone MUST follow.
    //   populateMarkDone — releases the slot (idempotent).
    virtual void preparePopulateDeps(int32_t x, int32_t z) {}
    virtual void populateRegister(int32_t x, int32_t z) {}
    virtual bool populateTryEnter(int32_t x, int32_t z) { return true; }
    virtual void populateMarkDone(int32_t x, int32_t z) {}

    // Drops the per-chunk populate state a canceled or discarded
    // generation leaves behind: cross-chunk feature spills parked for a
    // chunk that will never populate would otherwise sit in the
    // generator's maps forever (each storm-discard adds entries; the
    // state is pure cache — a re-request rebuilds it).
    virtual void discardPopulateState(int32_t x, int32_t z) {}
};

} // namespace
