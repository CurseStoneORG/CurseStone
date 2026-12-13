/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
| |   | | | | '__/ __|/ _ \`--. \ __/ _ \| '_ \ / _ \
| \__/\ |_| | |  \__ \  __/\__/ / || (_) | | | |  __/
 \____/\__,_|_|  |___/\___\____/ \__\___/|_| |_|\___|

 * CurseStone | Open Source server Software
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
// Server singleton for startup, ticking, and shutdown.
//
// Responsibilities:
// - Initialize configuration, logging, registries, commands, worlds, and networking.
// - Run the main tick loop for the scheduler, network, worlds, players, and time.
// - Disconnect players, save data, and close networking during shutdown.
//
// Player management:
// - players() returns the online player list.
// - broadcastMessage() sends a message to all players.
// - removePlayer() unregisters a disconnected player.
//
// Commands are dispatched from the console or player chat.
#pragma once
#include "CurseStone.h"
#include "cursestone/CsExport.h"
#include "nbt/tag/Tag.h" // cursestone::nbt::Tag
#include <string>
#include <vector>
#include <memory>
#include <atomic>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <cstdint>
#include <unordered_set>
#include <csignal>

namespace cursestone {
class CS_API Player;
class CS_API CommandMap;
class CS_API CommandReader;
namespace world {
class CS_API World;
} // World alias is defined in CurseStone.h.
namespace network {
class CS_API Network;
}
namespace inventory {
class CS_API CraftingManager;
}
namespace resourcepacks {
class CS_API ResourcePackManager;
}
namespace scheduler {
class CS_API AsyncPool;
}
namespace permission {
class CS_API BanList;
}
namespace nbt {
namespace tag {
class CS_API CompoundTag;
}
} // NBT class declaration.
namespace block {
void register_all_blocks();
}
namespace item {
class CS_API Item;
}

// Shared owner for an NBT root tag; releases it when the reference count reaches zero.
using NbtPtr = std::shared_ptr<cursestone::nbt::Tag>;

// Adopt a raw tag from a parse result; destroys it on last reference.
inline NbtPtr adoptNbt(cursestone::nbt::Tag* t) {
    return NbtPtr(t, [](cursestone::nbt::Tag* p) {
        if (p)
            delete p;
    });
}

/**
 * @brief Server singleton for startup, ticking, and shutdown.
 */
class CS_API Server {
  public:
    static Server& getInstance() {
        static Server instance;
        return instance;
    }

    /** @brief Starts the server. Called from CurseStone.cpp. */
    void start(const std::string& dataPath);

    /**
     * @brief Traffic pacing limits (cursestone.yml `traffic.*` keys).
     *
     * Per-source rate budgets enforced inside the RakLib session manager: a
     * per-sweep datagram budget per endpoint, per-second budgets for the
     * unconnected packet classes (pings, handshake requests, fresh
     * sessions), a concurrent-session cap per source IP, and an escalating
     * pacing hold for sources that keep violating their budgets. See the
     * traffic pacing block comment in src/network/raklib/SessionManager.h
     * for the mechanics.
     */
    struct TrafficLimits {
        bool pacing = true;
        unsigned max_packets_per_tick = 250;
        unsigned max_pings_per_sec = 30;
        unsigned max_handshakes_per_sec = 25;
        unsigned max_new_sessions_per_sec = 6;
        unsigned max_sessions_per_ip = 4;
        unsigned strikes_before_pacing = 1;
        unsigned pacing_hold_ms = 3000;
        unsigned pacing_hold_max_ms = 60000;
        unsigned pacing_expire_ms = 30000;
    };

    /** @brief Runs the main tick loop until shutdown. */
    void runTickLoop();

    /** @brief Advances one tick across the scheduler, network, world, and players. */
    void tick();

    /** @brief Disconnects players, saves worlds, and closes networking. */
    void shutdown();

    /**
     * Registers a stop flag for runTickLoop() to poll on the main thread.
     * The caller must keep the flag alive until the tick loop exits.
     *
     * Signal handlers must not call shutdown() directly because logging,
     * allocation, mutexes, and thread creation are not async-signal-safe.
     *
     * @param flag Pointer to a volatile sig_atomic_t owned by the caller.
     */
    void setExternalStopFlag(const volatile std::sig_atomic_t* flag) {
        external_stop_flag_ = flag;
    }

    bool isRunning() const {
        return running_.load(std::memory_order_relaxed);
    }
    // True when Server::start aborted the boot on a fatal diagnostic (config,
    // network, default world). main() uses it to exit non-zero so process
    // supervisors (systemd, Docker, panels) see the failure.
    bool startFailed() const {
        return start_failed_.load(std::memory_order_relaxed);
    }
    const std::string& getDataPath() const {
        return dataPath_;
    }
    uint64_t getCurrentTick() const {
        return currentTick_;
    }
    int getTPS() const {
        return tps_;
    }
    // Rolling mean of the tick-loop's own per-tick cost (milliseconds,
    // wall clock from the start of tick() to its end — the sleeping the
    // loop does to hold the 50 ms deadline is NOT included). This is the
    // number the TPS figure is made of: at mspt > 50 the loop cannot
    // hold 20 ticks per second, and every millisecond between 0 and 50
    // is headroom. Readable from any thread (command/console, MOTD).
    double getMSPT() const {
        return mspt_.load(std::memory_order_relaxed);
    }
    // Worst single-tick cost since boot (same wall-clock measurement as
    // getMSPT, max instead of mean). The freeze detector: a big save that
    // stalls the tick lands here as one huge spike even when the EMA
    // stays low. Readable from any thread; reset only at boot.
    double getMSPTPeak() const {
        return mspt_peak_.load(std::memory_order_relaxed);
    }

    // Online player list.
    std::vector<std::shared_ptr<Player>>& players() {
        return players_;
    }
    const std::vector<std::shared_ptr<Player>>& players() const {
        return players_;
    }

    /** @brief Returns a thread-safe snapshot of the online player list. */
    std::vector<std::shared_ptr<Player>> playersSnapshot() const;

    /** @brief Main-thread fast path: returns the cached player list,
     *  rebuilt only when the player set changed (join, tick-start reap).
     *  Zero allocations and zero locks in steady state. Broadcast and
     *  iteration call sites use this instead of copying playersSnapshot()
     *  per call. Must be called on the main thread only: the cache is not
     *  synchronized, cross-thread callers keep playersSnapshot(). */
    const std::vector<std::shared_ptr<Player>>& playersSnapshotRef() const;
    Player* getPlayer(const std::string& name) const;
    void addPlayer(std::shared_ptr<Player> p);
    void removePlayer(Player* p);

    /** @brief Allocates a unique runtime entity ID. */
    int64_t allocateEid();

    /** @brief Saves all players and loaded worlds. */
    void saveAll();

    // Broadcast helpers.
    void broadcastMessage(const std::string& msg);
    // Broadcasts a client-translatable message: every connected client
    // receives the raw lang key + positional parameters and renders it in
    // its own language. `consoleFallback` is the plain-English line mirrored
    // to the server console (the console has no language table); an empty
    // string skips the console mirror.
    // `prefix` (e.g. TC::YELLOW) is prepended to the key so the client colors
    // the translated line; the console fallback stays uncolored plain text.
    void broadcastTranslation(const std::string& key,
                              const std::vector<std::string>& parameters,
                              const std::string& consoleFallback,
                              const std::string& prefix = "");

    // World, scheduler, and network accessors.
    World* getDefaultWorld() const {
        return world_.get();
    }
    scheduler::AsyncPool* getAsyncPool() const {
        return async_pool_.get();
    }
    CommandMap* getCommandMap() const {
        return command_map_.get();
    }
    network::Network* getNetwork() const {
        return network_.get();
    }

    // Multiworld management.
    // The first loaded world is the default world; additional worlds can be loaded by plugins,
    // by the /worlds command, or reloaded from worlds/worlds.manifest at startup.

    /// @brief Loads a world or returns the existing world with the given name.
    /// The name must be filesystem-safe (letters, digits, '_', '-', 1..64 chars);
    /// the generator is one of normal/flat/nether/void/empty (case-insensitive).
    /// A seed of 0 derives one from the clock; a non-zero seed pins generation.
    /// Every newly created secondary world is recorded in worlds/worlds.manifest
    /// so it reloads after a restart.
    /// @return A borrowed world pointer, or nullptr on failure.
    World* loadWorld(const std::string& name, const std::string& generator, int64_t seed = 0);

    /// @brief Unloads a world after moving its players to the default world and saving its chunks.
    /// Removes the world from the manifest (it stays unloaded after restarts).
    bool unloadWorld(const std::string& name);

    /// @brief Returns borrowed pointers to all loaded worlds.
    std::vector<World*> getWorlds() const;

    /// @brief Returns shared ownership of the named world.
    std::shared_ptr<World> getWorldShared(const std::string& name) const;

    // Configuration accessors.
    int maxPlayers() const {
        return max_players_;
    }
    int viewDistance() const {
        return view_distance_;
    }
    size_t maxMobs() const {
        return max_mobs_;
    }
    int gamemode() const {
        return gamemode_;
    }
    int difficulty() const {
        return difficulty_;
    }
    /**
     * @brief Changes the world difficulty and re-syncs every connected
     *        client.
     *
     * @param difficulty Target difficulty, clamped to 0 (peaceful) .. 3
     *                   (hard).
     */
    void setDifficulty(int difficulty);
    bool whitelistEnabled() const {
        return whitelist_;
    }
    bool onlineMode() const {
        return online_mode_;
    }
    // The ONE switch that gates every debug/diagnostic line in the
    // console: the RakLib [NET] traces, packet hexdumps, verbose gameplay
    // traces and MainLogger::debug() output. Driven by the
    // `settings.debug-mode` key in cursestone.yml (default false) and
    // mirrored into the C-shared flag (utils/DebugFlag.h) so the RakLib
    // thread and the async logger see the same value.
    bool debugMode() const {
        return debug_mode_;
    }
    // Per-client wire tracing (settings.client-debug in cursestone.yml,
    // default false). Renders the [CLIENT-DEBUG] send/receive log for every
    // session packet and widens the wire tails in the client-loss report.
    bool clientDebug() const {
        return client_debug_;
    }
    const std::string& ip() const {
        return ip_;
    }
    uint16_t port() const {
        return port_;
    }
    std::string getMotd() const {
        return motd_;
    }
    // Traffic pacing limits (cursestone.yml traffic.* keys). RakLibInterface
    // maps this into the C limits struct before the socket binds.
    const TrafficLimits& trafficLimits() const {
        return traffic_;
    }

    // World behavior flags used by fire and Nether portal mechanics.
    bool fireSpreadEnabled() const {
        return fire_spread_enabled_;
    }
    bool netherEnabled() const {
        return nether_enabled_;
    }

    // Gameplay rules from cursestone.yml.
    bool keepInventory() const {
        return keep_inventory_;
    }
    // Master switch for the OPTIONAL PacketReceive/PacketSend hooks
    // (cursestone.yml settings.plugin-packet-hooks). Plugins must ALSO
    // opt in through cs::registries::enablePacketHooks(); both gates are
    // required, which keeps the fire points at one relaxed atomic load
    // for every server that never turned this on.
    bool packetHooksEnabled() const {
        return packet_hooks_enabled_;
    }
    bool bedSpawnEnabled() const {
        return bed_spawn_enabled_;
    }

    // Ban lists.
    permission::BanList& getNameBans();
    permission::BanList& getIPBans();

    // Operator list stored in <dataPath>/ops.txt.
    bool isOp(const std::string& name) const;
    void setOp(const std::string& name, bool op);

    // Offline player data stored as NBT.
    NbtPtr getOfflinePlayerData(const std::string& name);
    void saveOfflinePlayerData(const std::string& name, NbtPtr nbt);

    // reference-compatible world management.
    // World IDs are 1-based; ID 1 represents the default world.
    World* getWorld(int worldId) const;
    World* getWorldByName(const std::string& name) const;
    void setDefaultWorld(std::shared_ptr<World> l) {
        world_ = std::move(l);
    }

    // reference-compatible player management.
    Player* getPlayerExact(const std::string& name) const;
    std::vector<Player*> matchPlayer(const std::string& partialName) const;
    void onPlayerLogin(Player* player);

    // reference-compatible configuration accessors.
    // These methods currently delegate to server.properties or act as stubs.
    std::string getConfigString(const std::string& key, const std::string& def) const;
    int getConfigInt(const std::string& key, int def) const;
    bool getConfigBool(const std::string& key, bool def) const;
    void setPropertyString(const std::string& key, const std::string& val);
    void setPropertyInt(const std::string& key, int val);
    void setPropertyBoolean(const std::string& key, bool val);

    // reference-compatible broadcasting.
    int broadcast(const std::string& message, const std::string& permissions);

    // reference-compatible operators and whitelist.
    void addOp(const std::string& name) {
        setOp(name, true);
    }
    void removeOp(const std::string& name) {
        setOp(name, false);
    }

    // reference-compatible autosave.
    bool isAutoSaveEnabled() const {
        return autosave_ticks_ > 0;
    }
    void setAutoSave(bool enabled) {
        autosave_ticks_ = enabled ? 6000 : 0;
    }
    void doAutoSave() {
        saveAll();
    }

    // Incremental autosave spreads chunk writes across multiple ticks.
    // This avoids blocking the main thread with a full world save.
    // Per-tick work is bounded by kAutosaveChunksPerTick and kAutosaveMsPerTick.
    void beginAutosaveDrain();
    void tickAutosaveDrain();

    // Stop watchdog: Ctrl+C/SIGTERM set a flag from the signal handler
    // and nothing more — the tick loop observes it at the TOP of the
    // next iteration, so a main thread wedged inside a long save leaves
    // the operator with a completely dead console and no feedback at
    // all (a force-exit watchdog that only starts once shutdown() runs
    // cannot help, because shutdown() needs the main loop to move).
    // This watchdog is a normal thread started with the tick loop: the
    // moment the stop flag appears it says so (Ctrl+C visibly works),
    // then reports the save pipeline's progress every 10s so a wedged
    // disk is diagnosable, and only after 120s of TOTAL stall (no ticks,
    // no chunk writes, no queue movement) escalates to a forced exit —
    // with a full disclosure of what was lost, never silently.

    // Manual save (/save, plugin save-all requests): a FULL save
    // point that runs through the SAME budgeted drain pipeline as the
    // autosave — the main thread never blocks on serialization or disk.
    // The requester (player name or "CONSOLE") gets progress reports
    // while the drain runs and an honest completion message (chunks
    // written, elapsed time) only after every modified chunk is accepted
    // by the world providers and level.dat is rewritten. Concurrent
    // requests coalesce: a second request while a drain is running just
    // upgrades it to manual (progress reporting + the level-dat pass at
    // the end) instead of starting a duplicate.
    void requestFullSave(const std::string& requester);
    // True while a manual (/save) drain is still running.
    bool isManualSaveRunning() const {
        return autosave_draining_ && autosave_drain_manual_;
    }
    // Log + route a save-pipeline message to the manual requester.
    void notifySaveRequester(const std::string& msg);
    // Same, but a player requester gets the client-translated lang key
    // (commands.save.start / commands.save.success) instead of the detailed
    // English line; the console/log keeps the detailed line.
    void notifySaveRequester(const std::string& msg, const std::string& langKey);

    // Stop watchdog (see runStopWatchdog above).
    void runStopWatchdog();
    std::thread stop_watchdog_;
    std::atomic<bool> stop_watchdog_running_{false};
    // Tick counter mirror for cross-thread diagnostics (the watchdog
    // reads it; the tick loop stores it once per tick).
    std::atomic<uint64_t> diag_tick_{0};

    // reference-compatible offline player data.
    void saveOfflinePlayerData(const std::string& name, NbtPtr nbt, bool async);

    // reference-compatible title updates.
    void titleTick();

    // reference-compatible recipe list.
    void sendRecipeList(Player* player);

    // Shared crafting manager used by player crafting and furnace updates.
    // May be nullptr before startup.
    inventory::CraftingManager* craftingManager() const {
        return crafting_.get();
    }

    // Resource pack stack served to clients during the 1.1.x login
    // handshake. Loaded once at boot; never null after startup.
    resourcepacks::ResourcePackManager* resourcePackManager() const {
        return resource_pack_manager_.get();
    }

    // reference-compatible player list data.
    void updatePlayerListData(const std::string& uuid, const std::string& name, int64_t eid,
                              const std::string& skin = "");
    void removePlayerListData(const std::string& uuid);
    void sendFullPlayerListData(Player* target);

  private:
    Server();
    ~Server();
    Server(const Server&) = delete;
    Server& operator=(const Server&) = delete;

    bool loadConfig();
    void initLogger();
    void registerBlocksAndItems();
    bool openNetwork();
    bool loadDefaultWorld();
    // Boot-time spawn pre-generation: queues the spawn square onto the async
    // pool right after the world loads (nobody connected yet), then
    // pollSpawnPregen() — driven by the tick loop — logs the finish line once
    // the square is fully resident.
    void preGenerateSpawnArea();
    void pollSpawnPregen();
    void startCommandReader();
    void loadOps();
    void saveOps();

    // Multiworld helpers. A world name is used verbatim as a directory name
    // under worlds/, so it must stay inside it: only letters, digits, '_'
    // and '-' are accepted (no separators, no dots).
    static bool validWorldName(const std::string& name);
    // Normalizes a generator token; returns false for unknown generators.
    static bool normalizeGenerator(std::string& generator);
    // Desired-state list of secondary worlds, one "name;generator;seed" per
    // line. loadWorld appends, unloadWorld erases, startup replays it.
    std::string worldsManifestPath() const;
    void manifestAdd(const std::string& name, const std::string& generator, int64_t seed);
    void manifestRemove(const std::string& name);
    void loadWorldsManifest();

    std::unordered_set<std::string> ops_;

    std::string dataPath_;
    std::atomic<bool> running_{false};
    std::atomic<bool> start_failed_{false};
    uint64_t currentTick_{0};
    std::atomic<bool> tick_loop_exited_{false}; // Set when runTickLoop() exits.
    // Read only by runTickLoop() on the main thread.
    const volatile std::sig_atomic_t* external_stop_flag_ = nullptr;
    int tps_ = 20;
    // EMA of measured tick cost (see getMSPT). Updated once per tick by
    // the tick loop; read from command/console threads.
    std::atomic<double> mspt_{0.0};
    // Max single-tick cost since boot (see getMSPTPeak). Freeze detector:
    // a save stall lands here as one spike even when the EMA stays low.
    std::atomic<double> mspt_peak_{0.0};

    // Configuration from server.properties and cursestone.yml.
    std::string ip_ = "0.0.0.0";
    uint16_t port_ = 19132;
    std::string motd_ = "CurseStone";
    int max_players_ = 20;
    int view_distance_ = 8;
    size_t max_mobs_ = 1000000;
    int gamemode_ = 0;
    int difficulty_ = 1;
    bool whitelist_ = false;
    bool online_mode_ = false;
    // Master switch for every debug/diagnostic console line
    // (settings.debug-mode in cursestone.yml, default false).
    bool debug_mode_ = false;
    // Per-client wire tracing (settings.client-debug, default false).
    bool client_debug_ = false;

    // Fire spread and Nether portal behavior.
    bool fire_spread_enabled_ = true;
    bool nether_enabled_ = true;

    // Gameplay rules.
    bool keep_inventory_ = false;
    bool packet_hooks_enabled_ = false;
    bool bed_spawn_enabled_ = true;
    TrafficLimits traffic_;
    int async_workers_ = 8;
    int autosave_ticks_ = 6000; // Five minutes at 20 TPS.

    // Spawn pre-generation (world.spawn-pregen-radius): -1 follows
    // view-distance, 0 disables, otherwise the radius in chunks (clamped
    // into 1..16). The tracking fields are written by the boot thread
    // before the tick loop starts and polled by the tick loop afterwards,
    // so no extra synchronization is needed.
    int spawn_pregen_radius_ = -1;
    bool spawn_pregen_waiting_ = false;
    uint64_t spawn_pregen_start_ms_ = 0;
    uint64_t spawn_pregen_last_poll_tick_ = 0;
    size_t spawn_pregen_target_ = 0;

    // Incremental autosave state.
    bool autosave_draining_ = false;
    // True when the active drain was requested by /save (manual): report
    // progress to the requester and finish with the level-dat pass.
    bool autosave_drain_manual_ = false;
    std::string autosave_drain_requester_;
    uint64_t autosave_drain_last_progress_ms_ = 0;
    uint64_t autosave_drain_start_ms_ = 0;
    size_t autosave_drain_written_ = 0;
    uint64_t autosave_drain_ticks_ = 0;
    uint64_t autosave_drain_max_tick_ms_ = 0;
    int autosave_drain_idle_ticks_ = 0;

    // Subsystems initialized during startup.
    std::shared_ptr<network::Network> network_;
    std::shared_ptr<World> world_;               // Default world and spawn.
    std::vector<std::shared_ptr<World>> worlds_; // All loaded worlds; worlds_[0] is the default.
    std::shared_ptr<CommandMap> command_map_;
    std::shared_ptr<inventory::CraftingManager> crafting_;
    std::shared_ptr<resourcepacks::ResourcePackManager> resource_pack_manager_;
    std::shared_ptr<scheduler::AsyncPool> async_pool_;
    std::unique_ptr<CommandReader> console_reader_;
    std::vector<std::shared_ptr<Player>> players_;
    mutable std::mutex players_mtx_; // Protects players_.

    // Snapshot cache behind playersSnapshotRef(). Every mutation of
    // players_ (tick-start reap, addPlayer) bumps players_version_ under
    // players_mtx_; a version mismatch rebuilds the cache on the next
    // read. mutable because the fast path is a const method (a read that
    // may refresh the cache); all current call sites are main-thread.
    mutable std::vector<std::shared_ptr<Player>> player_snapshot_cache_;
    mutable uint64_t player_snapshot_cache_version_ = ~static_cast<uint64_t>(0);
    mutable std::atomic<uint64_t> players_version_{0};

    // Monotonic runtime entity ID allocator; IDs 0 and 1 are reserved.
    std::atomic<int64_t> next_eid_{2};

    // Lazily initialized ban lists.
    std::unique_ptr<permission::BanList> name_bans_;
    std::unique_ptr<permission::BanList> ip_bans_;
};

} // namespace cursestone