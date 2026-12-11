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
/**
 * @brief Coordinates every memory-reclamation sweep in the server.
 *
 * THE single global GarbageCollector for the whole server. There must
 * be exactly ONE instance (Meyers singleton) and it is the only place
 * that decides when memory is reclaimed.
 *
 * Why one global GC: the codebase used to have several scattered
 * reclaimers (Server::tick's chunk-unload sweep, World::tick's
 * dropped-item sweep, Player::onUpdate's used_chunks_ cleanup, tile
 * eviction) running on their own schedules. Independent schedules mean
 * the world state players interact with (dropped items, open chests,
 * loaded chunks) can disappear in the middle of a player action - the
 * classic cause of pickup/inventory desyncs. Everything now funnels
 * through this manager: the per-subsystem sweeps keep their cheap local
 * bookkeeping, but any SWEEP THAT TOUCHES SHARED WORLD STATE only runs
 * when this manager authorizes it - chunk eviction on its own per-tick
 * step (collectChunks), the remaining sweeps on the single interval
 * schedule (collect).
 */
#pragma once
#include <cstdint>
#include <atomic>
namespace cursestone {
class MemoryManager {
  public:
    static MemoryManager& get();

    // Config (from cursestone.yml).
    void setLimitMB(int mb) {
        limit_mb_ = mb;
    }
    int limitMB() const {
        return limit_mb_;
    }
    // Interval between global GC passes, in ticks (20 TPS => 10s).
    void setGcIntervalTicks(uint64_t t) {
        gc_interval_ticks_ = t;
    }
    uint64_t gcIntervalTicks() const {
        return gc_interval_ticks_;
    }

    // Resident-chunk ceiling derived from the memory budget. A materialized
    // chunk costs roughly 256 KB of heap (its sections plus codec buffers),
    // so the budget converts to a chunk count the cache may hold. The chunk
    // cache gates generation on it: the worker pool can materialize chunks
    // far faster than the save pipeline retires them, and on a CPU-saturated
    // server nothing else restores the equilibrium — the resident set, not
    // the disk, is what runs the machine out of memory. 0 = unlimited.
    size_t residentChunkCap() const {
        if (limit_mb_ <= 0)
            return 0;
        size_t cap = (size_t)limit_mb_ * 4;
        return cap < 512 ? 512 : cap;
    }

    /**
     * @brief Reads the process resident set size (RSS).
     *
     * Reads VmRSS from /proc/self/status on Linux; returns 0 when the
     * value is unavailable (other platforms).
     *
     * @return RSS in kB, or 0 when unavailable.
     */
    int64_t currentUsageKB() const;

    /**
     * @brief Reports whether RSS exceeds the configured budget.
     *
     * Cheap enough to be polled; the decision to actually collect is
     * made by collect(). A non-positive limit disables the check.
     *
     * @return true when the budget is exceeded and collection may run.
     */
    bool shouldGc() const;

    /**
     * @brief Runs the chunk-eviction step, once per tick.
     *
     * Evicts at most kChunkEvictPerPass chunks per world per call: the
     * reference level unloads up to 96 chunks EVERY tick (its tick calls
     * unloadChunks unconditionally). A sweep that only runs every
     * gc_interval_ticks_ cannot keep up with exploration - flying forward
     * generates far more chunks per interval than one budgeted pass
     * drains, so the resident cache and with it the process RSS grow
     * without bound while the world streams in. Draining every tick caps
     * the resident set at what the viewers can actually reach.
     *
     * Main thread only (Server::tick); the interval sweeps remain the
     * authority for every other reclamation.
     */
    void collectChunks();

    /**
     * @brief Runs one coordinated global collection pass.
     *
     * Everything else must call this. "force" runs the full sweep
     * immediately (shutdown, /save, tests); otherwise the pass is
     * rate-limited by gc_interval_ticks_ so the world can never be
     * swept mid-tick by several unrelated callers. Chunk eviction is
     * NOT part of the interval pass anymore - the per-tick step owns
     * it; a forced pass re-runs it once as a final flush (shutdown).
     * Runs on the main thread only (all world registries are
     * main-thread or guarded there).
     *
     * @param force  bypass the interval gate but never the
     *               single-entry exclusivity of a pass.
     */
    void collect(bool force = false);

    /**
     * @brief Runs a forced collection pass (legacy alias for collect(true)).
     *
     * Name kept for compatibility with existing call sites.
     */
    void runGc() {
        collect(true);
    }

    // Diagnostics.
    uint64_t collectCount() const {
        return collects_.load(std::memory_order_relaxed);
    }
    uint64_t lastCollectTick() const {
        return last_collect_tick_.load(std::memory_order_relaxed);
    }

  private:
    MemoryManager() = default;

    // One chunk-eviction sweep: viewer snapshot, every world, the given
    // per-world budget. Shared by the per-tick step and a forced pass.
    void evictChunks(size_t budget_per_world);

    int limit_mb_ = 512;
    uint64_t gc_interval_ticks_ = 200; // 10s at 20 TPS
    std::atomic<uint64_t> last_collect_tick_{0};
    std::atomic<uint64_t> collects_{0};
};
} // namespace
