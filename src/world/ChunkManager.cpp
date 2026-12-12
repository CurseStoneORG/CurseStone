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
// ChunkManager.cpp — caches chunks in memory and routes load/save
// requests to the active WorldProvider. Mirrors the reference server's
// ChunkManager role.
//
// CRITICAL: When a chunk is not on disk, ChunkManager asks the
// World's generator (Normal/Flat/Nether) to generate it. The chunk
// path must never fall back to a hardcoded flat generator regardless
// of the configured generator.
#include "world/format/WorldProvider.h"
#include "event/EventManager.h"
#include "event/world/ChunkPopulateEvent.h"
#include "world/format/FullChunk.h"
#include "world/format/Chunk.h"
#include "world/format/ChunkAdapter.h"
#include "world/format/ChunkSection.h"
#include "world/generator/Generator.h"
#include "world/generator/GenerationTask.h"
#include "scheduler/AsyncPool.h"
#include "world/performance/GenerationProfiler.h"
#include "world/performance/SaveProfiler.h"
#include "tile/TileFactory.h"
#include "block/BlockIds.h"
#include "nbt/NBT.h"
#include "nbt/tag/CompoundTag.h"
#include "utils/CRaii.h"
#include "utils/Utils.h"
#include "ChunkManager.h"

#include "MemoryManager.h"
#include <algorithm>
#include <chrono>
#include <thread>
#include <string>

namespace cursestone::world {

namespace {
using SteadyClock = std::chrono::steady_clock;
// Records wait-to-acquire time for one lock acquisition. t0 is captured
// just before the lock statement; call right after it. Pure observer.
inline void noteLockWait(ChunkManager::LockStats& s, const SteadyClock::time_point t0) {
    s.wait_ns.fetch_add(
        (uint64_t)std::chrono::duration_cast<std::chrono::nanoseconds>(SteadyClock::now() - t0)
            .count(),
        std::memory_order_relaxed);
    s.acquires.fetch_add(1, std::memory_order_relaxed);
}
} // namespace

ChunkManager::ChunkManager() {
}
ChunkManager::~ChunkManager() {
    // Generation workers may still be running while the destructor runs
    // (process shutdown drains the pool first, but be robust); hold the
    // same lock the workers take when they install chunks.
    std::lock_guard<std::mutex> lk(mtx_);
    for (auto& kv : chunks_)
        if (kv.second)
            mcp_chunk_destroy(kv.second);
}

mcp_chunk_t* ChunkManager::getChunkIfLoaded(int32_t x, int32_t z) const {
    const auto t0 = SteadyClock::now();
    std::lock_guard<std::mutex> lk(mtx_);
    noteLockWait(chunk_lock_, t0);
    auto it = chunks_.find({x, z});
    return it == chunks_.end() ? nullptr : it->second;
}

mcp_chunk_t* ChunkManager::getChunk(int32_t x, int32_t z) {
    if (mcp_chunk_t* c = getChunkIfLoaded(x, z))
        return c;

    // First, try loading from the provider (disk). If the chunk
    // exists on disk, we get back a fully populated mcp_chunk_t*.
    if (provider_) {
        auto loaded = provider_->loadChunk(x, z);
        if (loaded.has_value()) {
            std::shared_ptr<format::FullChunk>& fc = loaded.value();
            auto* adapter = dynamic_cast<format::ChunkAdapter*>(fc.get());
            if (adapter && adapter->chunk()) {
                mcp_chunk_t* raw = adapter->releaseChunk();
                if (raw) {
                    setChunk(x, z, raw);
                    return raw;
                }
            }
        }
    }

    // Not on disk — use the World's generator to create it.
    // The generator (Normal/Flat/Nether) is set via setGenerator().
    if (generator_) {
        mcp_chunk_t* c = mcp_chunk_new(x, z);
        if (c) {
            // Fill biomes with plains (1) by default.
            for (int bx = 0; bx < 16; ++bx) {
                for (int bz = 0; bz < 16; ++bz) {
                    mcp_chunk_set_biome(c, bx, bz, 1);
                }
            }

            // Call the generator to fill terrain + features.
            generator::GenerationContext ctx;
            // Get seed from provider or use 0.
            ctx.seed = provider_ ? provider_->getSeed() : 0;
            ctx.chunk_x = x;
            ctx.chunk_z = z;
            ctx.biomes_in = nullptr;
            ctx.chunk = c;
            // A throw here must not strand the half-built chunk (mirrors
            // the async task's own cleanup).
            generator_->populateRegister(x, z);
            try {
                generator_->generate(ctx);
                generator_->preparePopulateDeps(x, z);
                // Take the populate turn like the async pipeline does. The
                // synchronous path normally runs before any pool burst
                // (boot), so the gate is empty and this returns at once;
                // the bounded wait only matters if a worker burst is in
                // flight, and yielding here beats producing a chunk that
                // does not match the vanilla populate order.
                int spins = 0;
                while (!generator_->populateTryEnter(x, z)) {
                    if (++spins > 200000)
                        break; // degrade to ungated rather than hang
                    std::this_thread::sleep_for(std::chrono::microseconds(200));
                }
                generator_->populate(ctx);
                // Populate-complete notice (F4): features are placed, the
                // chunk is content-final. Fires on the generation worker.
                if (world_) {
                    event::world::ChunkPopulateEvent pev(world_, x, z);
                    event::EventManager::get().call(pev);
                }
            } catch (...) {
                generator_->populateMarkDone(x, z);
                mcp_chunk_destroy(c);
                throw;
            }
            generator_->populateMarkDone(x, z);

            // Mark as populated + dirty (so it gets saved to disk).
            c->terrain_populated = true;
            c->dirty = true;

            // Heightmap first, then the real light pass: sky_light memset
            // to 0xFF before terrain exists would leave the chunk black,
            // and only the real light pass (which sets light_populated
            // itself) computes correct values.
            mcp_chunk_recalculate_height_map(c);
            mcp_chunk_propagate_sky_light(c);

            setChunk(x, z, c);
            return c;
        }
    }

    // Fallback: generate a basic flat chunk if no generator is set.
    // This should never happen in normal operation — the World always
    // sets a generator. But it prevents a crash if something goes wrong.
    mcp_chunk_t* c = mcp_chunk_new(x, z);
    if (c) {
        c->terrain_populated = true;
        c->dirty = true;
        for (int bx = 0; bx < 16; ++bx) {
            for (int bz = 0; bz < 16; ++bz) {
                mcp_chunk_set_block_id(c, bx, 0, bz, 7); // BEDROCK
                mcp_chunk_set_block_id(c, bx, 1, bz, 3); // DIRT
                mcp_chunk_set_block_id(c, bx, 2, bz, 3); // DIRT
                mcp_chunk_set_block_id(c, bx, 3, bz, 2); // GRASS
            }
        }
        for (int bx = 0; bx < 16; ++bx) {
            for (int bz = 0; bz < 16; ++bz) {
                mcp_chunk_set_biome(c, bx, bz, 1);
            }
        }
        // Same fix as the main generation path above: real heightmap
        // + real light propagation instead of a flat memset(0xFF).
        mcp_chunk_recalculate_height_map(c);
        mcp_chunk_propagate_sky_light(c);
        setChunk(x, z, c);
    }
    return c;
}

mcp_chunk_t* ChunkManager::getChunkOrRequestAsync(int32_t x, int32_t z,
                                                  scheduler::AsyncPool* pool) {
    // Already in memory (loaded from disk earlier, or a previous async
    // generation already completed) — return immediately, no blocking.
    if (mcp_chunk_t* c = getChunkIfLoaded(x, z))
        return c;

    // No pool (or no generator) available — fall back to the old
    // synchronous path rather than returning nullptr forever. This
    // keeps single-threaded builds / early boot / tests working.
    if (!pool || !generator_)
        return getChunk(x, z);

    ChunkKey key{x, z};
    // Resident-cache ceiling: refuse NEW materialization work while the
    // cache sits at its budget. The eviction sweep (MemoryManager's
    // per-tick step) is constantly draining out-of-view chunks, so this
    // only bites while saving is genuinely behind — the caller sees
    // nullptr and the client's chunk streaming retries next tick, which
    // is exactly the degradation a saturated server wants: slower
    // streaming, a live tick, and a bounded resident set.
    if (MemoryManager::get().residentChunkCap() != 0 &&
        count_.load(std::memory_order_relaxed) >=
            MemoryManager::get().residentChunkCap() &&
        !getChunkIfLoaded(x, z))
        return nullptr;
    {
        const auto t0 = SteadyClock::now();
        std::lock_guard<std::mutex> lk(pending_mtx_);
        noteLockWait(pending_lock_, t0);
        // The budget bounds the pipeline's in-flight work too, not just the
        // resident map: every pending request pins a fully generated chunk
        // while the populate gate re-queues its step for a lower-ranked
        // window dependency (up to the 20s wall budget), so a chunk storm
        // parks thousands of chunks OUTSIDE the resident map — a hold the
        // resident count alone never sees, and the piece that actually ran
        // the resident set into gigabytes during fast exploration. Counting
        // both against one budget keeps the hold bounded with the same
        // degradation as the resident ceiling: the caller sees nullptr and
        // the client's chunk streaming retries next tick.
        if (MemoryManager::get().residentChunkCap() != 0 &&
            count_.load(std::memory_order_relaxed) + pending_.size() >=
                MemoryManager::get().residentChunkCap())
            return nullptr;
        if (pending_.count(key))
            return nullptr; // already in flight
        pending_.insert(key);
    }

    // `pending_` marks (x,z) as in-flight so we don't submit duplicate
    // generation work, and every return path out of this function must
    // run pending_.erase(key) before returning. The disk-load path
    // below must not skip that erase on its failure branches: if
    // loadChunk() returns a value but the chunk cannot be reconstituted
    // (partially-written NBT/region record, adapter type mismatch, etc.),
    // execution falls through to the generation branch — and if
    // `pending_` were left set, every future call to
    // getChunkOrRequestAsync() for that exact (x,z) would see
    // pending_.count(key) > 0 at the very top of this function and
    // return nullptr immediately, forever — no retry, no fallback to
    // generation. The chunk would be permanently stuck "in flight" for
    // the lifetime of the process (only observable once chunks saved
    // to disk get re-requested on a later join; a brand-new world never
    // takes the disk path).
    //
    // So pending_.erase(key) is guaranteed to run on EVERY exit from
    // this point on, unless the chunk is actually handed off to the
    // async pool (in which case the submitted task/callback owns
    // clearing it). A tiny RAII guard makes that automatic instead of
    // relying on every future return statement remembering to do it.
    bool handed_to_pool = false;
    struct PendingGuard {
        std::mutex& mtx;
        std::unordered_set<ChunkKey, ChunkKeyHash>& pending;
        ChunkKey key;
        bool& handed_to_pool;
        ~PendingGuard() {
            if (handed_to_pool)
                return; // async task/callback owns the erase now
            std::lock_guard<std::mutex> lk(mtx);
            pending.erase(key);
        }
    } guard{pending_mtx_, pending_, key, handed_to_pool};

    // One worker task does the whole "materialize this chunk" job:
    // disk first, generation on a miss. Both halves share the same
    // install callback below, so whichever source wins, the chunk goes
    // live through the identical path — spill replay, parked tile
    // blobs, light queue, liquid wake, registry hydration.
    //
    // RACE: the install callback never REPLACES a chunk that is already
    // in the map. While this task runs on a worker, the MAIN thread can
    // load the same chunk from disk or have it created/edited
    // synchronously (getChunk() fallback, block place/break, tile
    // hydration) — a blind setChunk() would swap chunk memory mid-tick
    // and lose those edits. If a chunk is already present for this key,
    // the freshly materialized copy is discarded and the live chunk
    // stays: generated/disk content matches what would have been
    // produced anyway, and the live copy may additionally carry real
    // edits, which are strictly newer information.
    auto install = [this, key](mcp_chunk_t* c) {
        bool installed = false;
        std::vector<std::vector<uint8_t>> drainedTiles;
        std::vector<char> preBlobMatches;
        if (c) {
            const auto t0 = SteadyClock::now();
            std::scoped_lock lk(mtx_, pending_mtx_);
            noteLockWait(chunk_lock_, t0); // pair acquired as one event
            auto it = chunks_.find(key);
            if (it == chunks_.end() || !it->second) {
                // Snapshot which tile blobs the chunk carries with a
                // standing block BEFORE the spill replay: a block a
                // replay kills was alive until now (drop its blob), one
                // already dead on disk is legacy damage (heal).
                preBlobMatches = snapshotTileBlobMatches(c);
                // Replay neighbor writes queued while this chunk was
                // materializing, then install it.
                if (spillQueue_)
                    spillQueue_->drainSpills(key.x, key.z, c);
                // Structure tile blobs parked for this chunk go into
                // its tile_entities before it is ever streamed — each
                // one only while its block survived the spill replay
                // above (the pair check runs after the blocks landed).
                takePendingTileBlobs(key, drainedTiles);
                keepBlockMatchedTileBlobs(c, drainedTiles);
                reconcileStoredTileBlobs(c, preBlobMatches);
                chunks_[key] = c;
                count_.store(chunks_.size(), std::memory_order_relaxed);
                installed = true;
            }
        }
        if (c && !installed)
            mcp_chunk_destroy(c);
        {
            std::lock_guard<std::mutex> lk(pending_mtx_);
            pending_.erase(key);
        }
        // Outside every lock (same contract as setChunk): the World
        // only queues work — here the dynamic-liquid wake scan AND the
        // light sweep, so a chunk that was materialized on a worker
        // also starts its liquid ticking queue and gets its border pass
        // queued the moment it goes live.
        //
        // This callback must fire BOTH hooks: firing only the liquid
        // hook leaves worker-produced chunks out of the light queue, so
        // they are serialized and sent with unrepaired cross-border
        // seams; the client keeps those bytes and the seam stays until
        // the chunk re-streams. The worker DID light the interior; the
        // border pass is what makes it continuous with the neighbours.
        if (installed) {
            if (on_chunk_added_)
                on_chunk_added_(key.x, key.z, /*full=*/false);
            if (on_chunk_installed_)
                on_chunk_installed_(key.x, key.z);
            // Registry tiles for the drained blobs — outside every
            // lock, same contract as the hooks above. applyTileBlob
            // never clobbers a live tile, so a chunk that already
            // hydrated the blob loses nothing.
            if (on_tile_blob_) {
                for (const auto& blob : drainedTiles)
                    on_tile_blob_(blob.data(), blob.size());
            }
        }
    };

    int64_t seed = provider_ ? provider_->getSeed() : 0;

    // Register with the generator's populate gate BEFORE any task runs:
    // a dependency that is queued but not started must still be visible
    // as "not done", or a chunk could populate past a lower-ranked
    // neighbour and reproduce a timing-dependent spill/window order
    // instead of the vanilla chunk order (see vgen/PopulateGate.h).
    generator_->populateRegister(x, z);

    // Split pipeline (deterministic concurrent populate):
    //   task 1 — disk load, or generate. Order-free, fully parallel.
    //   task 2 — populate under the reference-order gate, then install.
    // Task 2 re-queues itself instead of blocking its worker when a
    // lower-ranked dependency is still populating: a worker that waits
    // inside its task can deadlock the whole pool (every worker waiting
    // on tasks still sitting in the queue), while the re-queue keeps the
    // lowest unfinished populate always runnable (dependencies strictly
    // point down-rank). PopulateStep is a plain callable, so every
    // re-queue submits a fresh copy — no self-referencing function, no
    // shared_ptr cycle, no leak.
    auto gt = std::make_shared<generator::GenerationTask>(generator_, x, z, seed, install);
    auto generated = std::make_shared<mcp_chunk_t*>(nullptr);
    auto attempts = std::make_shared<int>(0);
    auto started_ms = std::make_shared<int64_t>(mcp_utils_time_ms());

    using InstallFn = std::function<void(mcp_chunk_t*)>;
    struct PopulateStep {
        ChunkManager* cm;
        int32_t x, z;
        std::shared_ptr<generator::GenerationTask> gt;
        std::shared_ptr<mcp_chunk_t*> generated;
        std::shared_ptr<int> attempts;
        std::shared_ptr<int64_t> started_ms;
        scheduler::AsyncPool* pool;
        InstallFn install;
        void operator()() const {
            // The gate holds a populate until every lower-ranked window
            // dependency has populated. A dependency whose request died
            // (canceled, refused, streamed past) would otherwise hold this
            // step in a re-queue loop forever, and every held step pins its
            // fully generated chunk: fast exploration outruns the gate and
            // the pinned chunks — not the disk — run the machine out of
            // memory. A wall-time budget breaks the wait.
            if (!cm->generator_->populateTryEnter(x, z)) {
                ++*attempts;
                if (mcp_utils_time_ms() - *started_ms < 20000 && pool &&
                    pool->submit(*this))
                    return; // re-queued: worker freed, retry from the FIFO lane
                // Wait broken: the registered dependencies never opened (the
                // player streamed past them). Populating ungated would race
                // with the window-sharing neighbors this step waited for, so
                // the chunk is DISCARDED instead — the request is dead, the
                // memory is freed now, and a later view re-requests the chunk
                // into a fresh pipeline. install(nullptr) clears the request
                // slot; markDone unblocks its waiters.
                mcp_chunk_destroy(*generated);
                *generated = nullptr;
                if (cm->generator_)
                    cm->generator_->discardPopulateState(x, z);
            }
            if (*generated)
                gt->runPopulate(*generated); // ends in install(c)
            else
                install(nullptr);            // clears the request slot
            cm->generator_->populateMarkDone(x, z);
        }
    };
    const PopulateStep populateStep{this, x, z, gt, generated, attempts, started_ms, pool,
                                    install};

    auto generateTask = std::make_shared<std::function<void()>>(
        [this, x, z, gt, generated, populateStep, install, pool]() {
            // 1) Disk first — region open + read + inflate + NBT decode,
            //    all off the tick thread now. provider_->loadChunk() is
            //    thread-safe (the Anvil provider serializes region access
            //    with io_mtx_ against its own writer thread); a provider
            //    without disk backing simply returns nullopt.
            if (provider_) {
                try {
                    auto loaded = [&] {
                        performance::ScopedStage diskTimer(performance::Stage::DiskLoad);
                        return provider_->loadChunk(x, z);
                    }();
                    if (loaded && loaded.value()) {
                        auto* adapter = dynamic_cast<format::ChunkAdapter*>(loaded.value().get());
                        if (adapter && adapter->chunk()) {
                            mcp_chunk_t* raw = adapter->releaseChunk();
                            if (raw) {
                                // Disk chunk: no populate will run for this
                                // request — release its gate slot so
                                // dependencies don't wait on it forever.
                                generator_->populateMarkDone(x, z);
                                install(raw); // callback owns pending_ now
                                return;
                            }
                        }
                    }
                    // loadChunk() had a value but we couldn't extract a
                    // usable chunk from it (bad adapter / null release) —
                    // fall through to generation below instead of leaving
                    // this chunk stuck.
                } catch (...) {
                    // A provider failure must not strand the request: fall
                    // through to generation, which carries its own
                    // emergency-chunk guarantee.
                }
            }

            // 2) Not on disk (or unusable) — generate on this worker, then
            //    pre-create the structure starts (their window-sharing
            //    dependencies feed the populate gate).
            mcp_chunk_t* c = gt->runGenerate();
            if (!c) {
                // Allocation failure or a generate() throw: runGenerate
                // already handed an emergency chunk (or null) to install —
                // just release the gate slot.
                generator_->populateMarkDone(x, z);
                return;
            }
            *generated = c;
            generator_->preparePopulateDeps(x, z);
            if (pool && pool->submit(populateStep))
                return;
            // Pool refused (shutting down): populate inline, ungated, so
            // the chunk still lands.
            gt->runPopulate(c);
            generator_->populateMarkDone(x, z);
        });

    if (pool->submit(*generateTask)) {
        // Successfully handed off — the task/install callback now owns
        // clearing `pending_` once the chunk is materialized. Tell the
        // guard not to erase it out from under the in-flight task.
        handed_to_pool = true;
    } else {
        // Pool refused before task 1 ran: nothing will populate, so the
        // gate slot must go or unrelated chunks would wait on it forever.
        generator_->populateMarkDone(x, z);
    }
    // Pool refused (shutting down): handed_to_pool stays false, so the
    // guard erases pending_ on return — caller just sees nullptr this
    // tick and can retry later instead of the slot leaking forever.
    return nullptr;
}

void ChunkManager::setChunk(int32_t x, int32_t z, mcp_chunk_t* chunk) {
    std::vector<std::vector<uint8_t>> drainedTiles;
    std::vector<char> preBlobMatches;
    {
        const auto t0 = SteadyClock::now();
        std::scoped_lock lk(mtx_, pending_mtx_);
        noteLockWait(chunk_lock_, t0); // pair acquired as one event
        auto key = ChunkKey{x, z};
        auto it = chunks_.find(key);
        if (it != chunks_.end() && it->second && it->second != chunk)
            mcp_chunk_destroy(it->second);
        chunks_[key] = chunk;
        count_.store(chunks_.size(), std::memory_order_relaxed);
        // Snapshot before the replay (see the async install for the
        // drop-vs-heal contract the replay feeds).
        preBlobMatches = snapshotTileBlobMatches(chunk);
        // Replay generation-time writes that were queued for this chunk
        // while it was absent (neighbors populated first). Done under the
        // same locks the generator's commitNeighborWrite() uses, so a
        // write can never land between "queued" and "live".
        if (spillQueue_)
            spillQueue_->drainSpills(x, z, chunk);
        // Structure tile blobs parked while the chunk was absent land in
        // its tile_entities here, before any client can stream it — each
        // one only while its block survived the spill replay above.
        takePendingTileBlobs(key, drainedTiles);
        keepBlockMatchedTileBlobs(chunk, drainedTiles);
        reconcileStoredTileBlobs(chunk, preBlobMatches);
    }
    // Registry tiles for the drained blobs — outside the locks, same
    // contract as on_chunk_added_ below.
    if (on_tile_blob_) {
        for (const auto& blob : drainedTiles)
            on_tile_blob_(blob.data(), blob.size());
    }
    // Global sky light is a property of the engine, not of the chunk's
    // history: chunks saved by a build without the global-light scheme
    // carry per-column shadow arrays, so heal them on every install.
    // Idempotent (memset of allocated sections only) and never marks the
    // chunk dirty.
    mcp_chunk_fill_sky_light(chunk);
    // Outside the lock: the callback (World) only enqueues the chunk for a
    // later light sweep. Calling it with mtx_ held would deadlock on the
    // very mutex ChunkManager needs.
    //
    // BORDER, not FULL: the chunk arrives with its interior already lit
    // (worker pass on generation, stored light on a disk load), so the
    // exact re-flood would only re-derive values the chunk already has
    // and re-wipe 15 blocks into each healthy neighbour. The border pass
    // pulls/pushes the cross-border flow and flags/queues whatever the
    // spill replay (drainSpills above) actually changed.
    if (on_chunk_added_)
        on_chunk_added_(x, z, /*full=*/false);
    if (on_chunk_installed_)
        on_chunk_installed_(x, z);
}

void ChunkManager::commitNeighborWrite(int cx, int cz, uint32_t index, uint8_t id, uint8_t data) {
    const auto t0 = SteadyClock::now();
    mcp_chunk_t* live = nullptr;
    bool changed = false;
    {
        // Store mutex only. The queue-vs-live decision needs to be atomic
        // against the INSTALLER, which holds mtx_ for its whole
        // find → drain → insert sequence — pending_mtx_ adds nothing here:
        // a parked write ordered before the install is drained by it, one
        // ordered after sees the chunk live. The spill path pays this lock
        // once per out-of-chunk block write (boot pregen measured ~660k
        // writes, 97% parked), so it takes exactly one lock.
        std::lock_guard<std::mutex> lk(mtx_);
        noteLockWait(chunk_lock_, t0);
        spill_lock_wait_ns_.fetch_add(
            (uint64_t)std::chrono::duration_cast<std::chrono::nanoseconds>(SteadyClock::now() - t0)
                .count(),
            std::memory_order_relaxed);
        spill_writes_.fetch_add(1, std::memory_order_relaxed);
        auto it = chunks_.find(ChunkKey{cx, cz});
        if (it != chunks_.end() && it->second) {
            live = it->second;
        } else if (spillQueue_) {
            // Chunk not live yet: park the write for its populate/install.
            spill_parked_.fetch_add(1, std::memory_order_relaxed);
            spillQueue_->queueSpill(cx, cz, index, id, data);
        }
        if (live) {
            uint32_t y = index % 128;
            uint32_t rest = index / 128;
            uint32_t z = rest % 16;
            uint32_t x = rest / 16;
            // PERF (light storm during population): features spill whole
            // volumes — a lake writes its full 16x16x8 envelope even
            // where the target cell already holds the same id/data, and a
            // full 46x46 relight per surviving write is a light storm. A
            // spill that writes the exact bytes the live chunk already
            // holds changes nothing observable, so skip the write AND the
            // relight entirely (the chunk still gets one relight per
            // genuinely-changed cell batch below).
            if (mcp_chunk_get_block_id(live, (int)x, (int)y, (int)z) != id ||
                mcp_chunk_get_block_data(live, (int)x, (int)y, (int)z) != data) {
                // Block↔tile invariant at the spill seam: a generation
                // write that replaces a block-entity block with something
                // else kills that block's tile exactly like the vanilla
                // block-removal path would — the actor dies with its
                // block, never survives over foreign terrain.
                const uint8_t oldId = mcp_chunk_get_block_id(live, (int)x, (int)y, (int)z);
                mcp_chunk_set_block_full(live, (int)x, (int)y, (int)z, id, data);
                changed = true;
                if (on_spill_tile_block_overwrite_ &&
                    cursestone::tile::isTileBlock(oldId) && oldId != id) {
                    on_spill_tile_block_overwrite_(cx * 16 + (int)x, (int)y, cz * 16 + (int)z);
                }
            }
        }
    }
    if (changed && on_chunk_added_)
        on_chunk_added_(cx, cz, /*full=*/true);
}

void ChunkManager::commitNeighborWriteBatch(int cx, int cz,
                                            const std::vector<generator::NeighborWrite>& writes) {
    if (writes.empty())
        return;
    const auto t0 = SteadyClock::now();
    mcp_chunk_t* live = nullptr;
    bool changed = false;
    {
        // One store-lock pass for the whole batch — per-cell locking would
        // make this the dominant cost of a radius-16 pregen (~9M writes;
        // measured store_wait up to 40 s at 16 workers). The batch keeps
        // the exact queue-vs-live atomicity against the installer: the
        // whole group is either applied to the live chunk or parked as
        // one ordered run, never straddling an install.
        std::lock_guard<std::mutex> lk(mtx_);
        noteLockWait(chunk_lock_, t0);
        spill_lock_wait_ns_.fetch_add(
            (uint64_t)std::chrono::duration_cast<std::chrono::nanoseconds>(SteadyClock::now() - t0)
                .count(),
            std::memory_order_relaxed);
        spill_writes_.fetch_add(writes.size(), std::memory_order_relaxed);
        auto it = chunks_.find(ChunkKey{cx, cz});
        if (it != chunks_.end() && it->second) {
            live = it->second;
        } else if (spillQueue_) {
            spill_parked_.fetch_add(writes.size(), std::memory_order_relaxed);
            spillQueue_->queueSpillBatch(cx, cz, writes);
            return; // parked — no live chunk changed, so no relight
        }
        if (live) {
            for (const generator::NeighborWrite& w : writes) {
                uint32_t y = w.index % 128;
                uint32_t rest = w.index / 128;
                uint32_t z = rest % 16;
                uint32_t x = rest / 16;
                // Idempotent skip per cell (a lake writes its whole
                // envelope): unchanged cells cost no write and no relight.
                if (mcp_chunk_get_block_id(live, (int)x, (int)y, (int)z) == w.id &&
                    mcp_chunk_get_block_data(live, (int)x, (int)y, (int)z) == w.data)
                    continue;
                const uint8_t oldId = mcp_chunk_get_block_id(live, (int)x, (int)y, (int)z);
                mcp_chunk_set_block_full(live, (int)x, (int)y, (int)z, w.id, w.data);
                changed = true;
                if (on_spill_tile_block_overwrite_ &&
                    cursestone::tile::isTileBlock(oldId) && oldId != w.id) {
                    on_spill_tile_block_overwrite_(cx * 16 + (int)x, (int)y, cz * 16 + (int)z);
                }
            }
        }
    }
    if (changed && on_chunk_added_)
        on_chunk_added_(cx, cz, /*full=*/true);
}

void ChunkManager::commitNeighborTile(int cx, int cz, const std::vector<uint8_t>& blob) {
    if (blob.empty())
        return;
    const auto t0 = SteadyClock::now();
    bool landedLive = false;
    {
        // Store mutex only — same reasoning as commitNeighborWrite: the
        // installer's find → drain → insert runs under mtx_, so the
        // live-vs-park decision stays atomic without pending_mtx_.
        std::lock_guard<std::mutex> lk(mtx_);
        noteLockWait(chunk_lock_, t0);
        auto it = chunks_.find(ChunkKey{cx, cz});
        if (it != chunks_.end() && it->second) {
            // Live chunk: the blob goes straight into tile_entities —
            // exactly where the block write next door just landed.
            // Block↔tile invariant: only when the block actually stands.
            // The blob routes here microseconds after its block write, but
            // a concurrent spill for the same cell can legally have won —
            // the tile dies with its block, vanilla-style.
            mcp_chunk_t* live = it->second;
            std::string tileId;
            int32_t bx = 0, by = 0, bz = 0;
            const uint8_t expected =
                cursestone::tile::parseTileBlobHeader(blob.data(), blob.size(), tileId, bx, by, bz)
                    ? cursestone::tile::blockIdForTileId(tileId)
                    : uint8_t{0};
            const bool usable = expected != 0 && by >= 0 && by < 128 &&
                                mcp_chunk_get_block_id(live, bx & 15, by, bz & 15) == expected;
            if (usable) {
                mcp_chunk_add_tile_entity(live, blob.data(), blob.size());
                landedLive = true;
            }
        } else {
            // Chunk not live yet: park the blob for its install (setChunk
            // / async callback), beside the block spills for the same
            // chunk — the pair can never be split by an install in
            // between because both decisions share these locks. The
            // install re-checks the block before the blob is added.
            pendingTileBlobs_[ChunkKey{cx, cz}].push_back(blob);
        }
    }
    // Live chunk: also create the registry tile right away — the save
    // pass rebuilds tile_entities from the registry, so a blob that only
    // lives in the chunk could be wiped by the next dirty-tile sync
    // before the first hydration reads it. applyTileBlob inserts
    // only-if-free, so a tile hydrated in the meantime wins.
    if (landedLive && on_tile_blob_)
        on_tile_blob_(blob.data(), blob.size());
}

void ChunkManager::takePendingTileBlobs(const ChunkKey& key,
                                        std::vector<std::vector<uint8_t>>& out) {
    auto it = pendingTileBlobs_.find(key);
    if (it == pendingTileBlobs_.end())
        return;
    for (auto& blob : it->second)
        out.push_back(std::move(blob));
    pendingTileBlobs_.erase(it);
}

// Adds the drained structure-tile blobs to `chunk`'s tile_entities, but
// only those whose block still stands there: spills replayed a moment
// earlier (drainSpills) can legally have wiped the tile-block the blob
// describes — a lake refill, a later dungeon attempt's interior clear —
// and a tile that outlives its block is exactly the invisible-chest bug
// (the 0.15 client draws the chest through its block actor, which only
// binds over a matching block). Survivors stay in `blobs` so the caller's
// on_tile_blob_ pass materializes only what was actually added.
void ChunkManager::keepBlockMatchedTileBlobs(mcp_chunk_t* chunk,
                                             std::vector<std::vector<uint8_t>>& blobs) {
    if (!chunk || blobs.empty())
        return;
    size_t out = 0;
    for (size_t i = 0; i < blobs.size(); ++i) {
        auto& blob = blobs[i];
        std::string tileId;
        int32_t bx = 0, by = 0, bz = 0;
        const uint8_t expected =
            cursestone::tile::parseTileBlobHeader(blob.data(), blob.size(), tileId, bx, by, bz)
                ? cursestone::tile::blockIdForTileId(tileId)
                : uint8_t{0};
        const bool usable = expected != 0 && by >= 0 && by < 128 &&
                            mcp_chunk_get_block_id(chunk, bx & 15, by, bz & 15) == expected;
        if (!usable)
            continue;
        mcp_chunk_add_tile_entity(chunk, blob.data(), blob.size());
        if (out != i)
            blobs[out] = std::move(blob);
        ++out;
    }
    blobs.resize(out);
}

// Per-blob "its matching block stands" snapshot of the tile blobs the
// chunk carries at this instant (see reconcileStoredTileBlobs).
std::vector<char> ChunkManager::snapshotTileBlobMatches(mcp_chunk_t* chunk) const {
    std::vector<char> out;
    if (!chunk || chunk->tile_entity_count == 0)
        return out;
    out.reserve(chunk->tile_entity_count);
    for (size_t i = 0; i < chunk->tile_entity_count; ++i) {
        const uint8_t* blob = chunk->tile_entities[i];
        const size_t blen = chunk->tile_entity_lens ? chunk->tile_entity_lens[i] : 0;
        std::string tileId;
        int32_t bx = 0, by = 0, bz = 0;
        const uint8_t expected =
            cursestone::tile::parseTileBlobHeader(blob, blen, tileId, bx, by, bz)
                ? cursestone::tile::blockIdForTileId(tileId)
                : uint8_t{0};
        const bool matched = expected != 0 && by >= 0 && by < 128 &&
                             mcp_chunk_get_block_id(chunk, bx & 15, by, bz & 15) == expected;
        out.push_back(matched ? 1 : 0);
    }
    return out;
}

// Reconciles the tile blobs `chunk` carries against their blocks after the
// spill replay. `matchedBefore` snapshots, per pre-existing blob, whether
// its block stood BEFORE the replay:
//   - a blob whose block stood before and is gone now was killed by a
//     parked spill of this very install (lake refill, later structure
//     pass) — vanilla destroys the block actor with its block, so the
//     blob is dropped;
//   - a blob that arrived from disk already broken is legacy damage from
//     builds whose generation could stomp a chest block while its tile
//     survived — the block is healed back (facing rides the tile
//     compound when it has one) so the saved chest comes back instead of
//     staying the invisible-chest shape.
// Blobs appended after the snapshot (keepBlockMatchedTileBlobs) were
// already checked against the post-replay blocks and are left alone.
void ChunkManager::reconcileStoredTileBlobs(mcp_chunk_t* chunk,
                                            const std::vector<char>& matchedBefore) {
    if (!chunk)
        return;
    const size_t preCount = std::min(matchedBefore.size(), chunk->tile_entity_count);
    for (size_t i = 0; i < preCount;) {
        const uint8_t* blob = chunk->tile_entities[i];
        const size_t blen = chunk->tile_entity_lens ? chunk->tile_entity_lens[i] : 0;
        std::string tileId;
        int32_t bx = 0, by = 0, bz = 0;
        const uint8_t expected =
            cursestone::tile::parseTileBlobHeader(blob, blen, tileId, bx, by, bz)
                ? cursestone::tile::blockIdForTileId(tileId)
                : uint8_t{0};
        if (expected == 0 || by < 0 || by >= 128) {
            mcp_chunk_remove_tile_entity_at(chunk, i);
            continue;
        }
        const uint8_t at = mcp_chunk_get_block_id(chunk, bx & 15, by, bz & 15);
        if (at == expected) {
            ++i;
            continue;
        }
        if (matchedBefore[i]) {
            // The spill replay of this install killed the block — the
            // tile dies with it (vanilla rule).
            mcp_chunk_remove_tile_entity_at(chunk, i);
            continue;
        }
        // Legacy damage: the blob was saved without its block. Heal the
        // block back so the chest stands and opens again.
        uint8_t data = 0;
        if (expected == (uint8_t)cursestone::block::CHEST) {
            // facing rides the compound for structure chests; legacy
            // blobs saved without one heal facing north (2).
            int32_t facing = 2;
            {
                cursestone::utils::TagGuard tag(
                    cursestone::nbt::read(blob, blen, /*little_endian=*/true));
                if (tag) {
                    int32_t stored = cursestone::nbt::get_int(tag.get(), "facing", 2);
                    if (stored >= 2 && stored <= 5)
                        facing = stored;
                }
            }
            data = (uint8_t)facing;
        }
        mcp_chunk_set_block_full(chunk, bx & 15, by, bz & 15, expected, data);
        mcp_chunk_recalculate_height_map(chunk);
        chunk->dirty = true; // the healed pair persists too
        ++i;
    }
}

void ChunkManager::markDirty(int32_t x, int32_t z) {
    mcp_chunk_t* c = getChunkIfLoaded(x, z);
    if (c)
        c->dirty = true;
}

int ChunkManager::flushDirty() {
    // Full sweep: mtx_ is held from here to the end (the whole dirty
    // set is snapshotted and enqueued under it, then flushed). The
    // probe documents how long the store is closed to everyone else —
    // the number the /save freeze report cites.
    performance::SaveProfiler::Scope sweep_probe(
        performance::SaveStage::FullFlushSweep);
    std::lock_guard<std::mutex> lk(mtx_);
    int n = 0;
    if (!provider_) {
        for (auto& kv : chunks_) {
            if (kv.second && kv.second->dirty) {
                kv.second->dirty = false;
                ++n;
            }
        }
        return n;
    }
    for (auto& kv : chunks_) {
        if (!kv.second || !kv.second->dirty)
            continue;
        auto adapter = format::ChunkAdapter::borrow(kv.second);
        if (adapter) {
            provider_->saveChunk(adapter);
            kv.second->dirty = false;
            ++n;
        }
    }
    return n;
}

// Budgeted flush: the one the autosave uses. The difference from flushDirty()
// is the BUDGET: write a handful of chunks per call and stop when the
// time budget runs out, so saving the world no longer spikes hundreds
// of ms into one tick (measured: ~304 ms for 400 real chunks) and is
// spread across ticks instead (<6 ms each).
//
// mtx_ IS held during the I/O, like flushDirty(): console commands run
// on their own thread, so /save can enter mid-drain and the anvil
// provider is not thread-safe; the lock serializes both writers. The
// difference is that the lock is now released within a few ms, which is
// the most an AsyncPool worker waiting on setChunk() can lose.
//
// BACKPRESSURE (PHASE L): the call also refuses to enqueue more than the
// provider's save queue can hold (saveQueueRoom()). When the writer
// thread has fallen behind (fast exploration + eviction storms), the
// excess chunks STAY DIRTY and ride the next tick instead of blocking
// this caller inside enqueueSave with the store mutex held — the shape
// that turns queue backpressure into a multi-second tick stall. Natural
// pacing, never a stall.
int ChunkManager::flushDirtyBudget(size_t max_chunks, uint64_t max_ms) {
    if (max_chunks == 0)
        return 0;

    // Cap the work to what the save queue can accept without blocking.
    const size_t room = provider_ ? provider_->saveQueueRoom() : SIZE_MAX;
    if (room == 0) {
        return 0; // writer behind: retry next tick, chunks stay dirty
    }
    if (room < max_chunks)
        max_chunks = room;

    // Budgeted sweep (autosave / drain): same mutex discipline as
    // flushDirty(), bounded work per call.
    performance::SaveProfiler::Scope sweep_probe(
        performance::SaveStage::BudgetFlushSweep);
    std::lock_guard<std::mutex> lk(mtx_);
    int n = 0;
    auto t0 = std::chrono::steady_clock::now();
    for (auto& kv : chunks_) {
        if (!kv.second || !kv.second->dirty)
            continue;
        if (provider_) {
            auto adapter = format::ChunkAdapter::borrow(kv.second);
            if (!adapter)
                continue;
            provider_->saveChunk(adapter);
        }
        // Note: the flag is cleared either way, like flushDirty() —
        // saveChunk() failures are already logged by the provider. Chunks
        // that cannot be wrapped in a ChunkAdapter are skipped uncounted;
        // the autosave driver cuts the drain off after 40 ticks without
        // progress so it is not retried forever.
        kv.second->dirty = false;
        ++n;
        if ((size_t)n >= max_chunks)
            break;
        if (max_ms > 0) {
            uint64_t used = (uint64_t)std::chrono::duration_cast<std::chrono::milliseconds>(
                                std::chrono::steady_clock::now() - t0)
                                .count();
            if (used >= max_ms)
                break;
        }
    }
    return n;
}

size_t ChunkManager::dirtyCount() const {
    // Polled every autosave tick and every /status: its own cost under
    // mtx_ is part of the save pipeline's tax on the tick.
    performance::SaveProfiler::Scope scan_probe(performance::SaveStage::DirtyCount);
    std::lock_guard<std::mutex> lk(mtx_);
    size_t n = 0;
    for (auto& kv : chunks_) {
        if (kv.second && kv.second->dirty)
            ++n;
    }
    return n;
}

size_t ChunkManager::count() const {
    return count_.load(std::memory_order_relaxed);
}

bool ChunkManager::unloadChunk(int32_t x, int32_t z, bool save) {
    // No queue backpressure here: saveChunk() parks the job on the writer's
    // queue when there is room and writes it inline when the writer has
    // fallen behind, so an eviction pass makes progress regardless of the
    // writer's speed. Stalling the sweep instead would leave every dirty
    // chunk resident while the server generates more, and the resident set
    // — not the disk — is what runs the machine out of memory.
    mcp_chunk_t* c = nullptr;
    {
        std::lock_guard<std::mutex> lk(mtx_);
        auto it = chunks_.find({x, z});
        if (it == chunks_.end())
            return false;
        c = it->second;
        chunks_.erase(it);
        count_.store(chunks_.size(), std::memory_order_relaxed);
    }
    if (!c)
        return false;
    // Save BEFORE destroying, and outside mtx_ — saveChunk() does disk
    // I/O, and holding the chunk-map lock across a write would block
    // every other getChunk()/setChunk() on this level for the duration.
    // The chunk is already removed from chunks_ at this point, so a
    // concurrent getChunk(x,z) would just regenerate/reload a fresh one
    // instead of touching this pointer — no use-after-free, just a
    // possible (harmless, rare) duplicate load if that race is hit.
    if (save && provider_ && c->dirty) {
        auto adapter = format::ChunkAdapter::borrow(c);
        if (adapter) {
            provider_->saveChunk(adapter);
            c->dirty = false;
        }
    }
    mcp_chunk_destroy(c);
    return true;
}

std::vector<std::pair<int32_t, int32_t>> ChunkManager::loadedChunkCoords() const {
    std::lock_guard<std::mutex> lk(mtx_);
    std::vector<std::pair<int32_t, int32_t>> out;
    out.reserve(chunks_.size());
    for (auto& kv : chunks_)
        out.emplace_back(kv.first.x, kv.first.z);
    return out;
}

} // namespace
