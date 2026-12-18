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
#pragma once
#include "cursestone/CsExport.h"
#include "CurseStone.h" // Defines math::Vector3.
#include "IPlayer.h"
#include "entity/Human.h"
#include "world/Location.h"
#include "permission/PermissibleBase.h"
#include "network/AdvancedSourceInterface.h"
#include "Server.h"         // Defines NbtPtr.
#include "item/ItemStack.h" // ItemStack for getDrops().
#include "event/player/PlayerHungerChangeEvent.h" // HungerChangeReason for setFoodLevel.
#include "event/player/PlayerExhaustEvent.h"      // Exhaustion cause constants.
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include "utils/MainLogger.hpp"
#include <atomic>
#include <deque>
#include <mutex>
#include <unordered_set>
#include <vector>
#include "utils/CRaii.h" // utils::BufferPtr — the async chunk encode pipeline.
#include "diagnostics/PacketForensics.h" // per-player always-on wire recorder.
// world/format/Chunk.h owns this C struct; Player only ever passes
// pointers to it (the async chunk encode pipeline snapshots and hands
// them to workers).
struct CS_API mcp_chunk;
typedef struct mcp_chunk mcp_chunk_t;

namespace cursestone {
class CS_API Server;
class CS_API Network;
class CS_API SourceInterface;
namespace world {
class CS_API World;
}
namespace network::protocol {
class CS_API DataPacket;
class CS_API LoginPacket;
class CS_API DropItemPacket;
class CS_API BlockEntityDataPacket;
class CS_API ResourcePackClientResponsePacket;
class CS_API ResourcePackChunkRequestPacket;
class CS_API CommandStepPacket;
class CS_API LevelSoundEventPacket;
class CS_API SetEntityDataPacket;
// Forward-declared: the violation record only appears by reference in the
// Player interface (PlayerNetwork.cpp includes the full header).
struct CS_API SanitizeViolation;
}
namespace inventory {
class CS_API PlayerInventory;
class CS_API DoubleChestInventory;
}
namespace tile {
class CS_API Tile;
class CS_API TileChest;
class CS_API TileFurnace;
}

// Portal anchor and axis resolved during cross-dimension travel.
struct CS_API PortalArrival {
    int32_t x = -1, y = 0, z = 0; // -1 means no portal.
    uint8_t axis = 0;
};

/**
 * @brief A non-owning view of one player's skin pair (the id string plus
 *        the raw RGBA blob the login packet decoded).
 *
 * @details The views point INTO the Player's own storage: they stay valid
 * while that Player object is alive and its skin fields are untouched —
 * the login is the only write today, so for a live session the views are
 * stable. Do not use them after the Player is destroyed or after a future
 * skin mutation on it, and never hand the views to another thread without
 * keeping the Player alive yourself. Copy the strings when the data must
 * outlive the call:
 *
 * @code
 *   const auto skin = player->getPlayerSkin();
 *   std::string skinId(skin.id);
 *   std::string skinData(skin.data);
 * @endcode
 *
 * The binary blob is preserved byte-exactly — std::string_view carries
 * embedded 0x00 bytes fine, which is exactly why this getter exists
 * alongside the const std::string& references skinId()/skinData() return.
 */
struct CS_API PlayerSkinView {
    std::string_view id;   ///< The skin's identifier (e.g. "Standard_Custom").
    std::string_view data; ///< The raw RGBA skin bytes (64x32x4 or 64x64x4).
};

struct CS_API PlayerConfig {
    std::string username;
    std::string uuid;
    std::string xuid;      // Xbox Live ID.
    std::string client_id; // RakNet GUID.
    // Skin data received during login.
    std::string skin_id;
    std::string skin_data;
    std::string ip;
    uint16_t port = 0;
    int gamemode = 0;
    int view_distance = 8;
    int64_t runtime_eid = 1; // Server-allocated entity ID.
};

class CS_API Player : public IPlayer,
               public entity::Human,
               public permission::PermissibleBase,
               public std::enable_shared_from_this<Player> {
  public:
    Player(Server* srv, PlayerConfig cfg);
    ~Player() override;

    // --- IPlayer ---
    std::string getName() const override {
        return cfg_.username;
    }
    // Nametag appears above the player and in the player list.
    // Display name is used in chat; both default to the username.
    const std::string& getNameTag() const {
        return nametag_.empty() ? cfg_.username : nametag_;
    }
    void setNameTag(const std::string& tag); // Broadcast name changes.
    // Reads display_name_ with username fallback.
    void setDisplayName(const std::string& name) {
        display_name_ = name;
    }
    // Skin forwarded to other players.
    const std::string& skinId() const {
        return cfg_.skin_id;
    }
    const std::string& skinData() const {
        return cfg_.skin_data;
    }
    /**
     * @brief The player's skin pair in one call, without copying either
     *        string.
     *
     * @return A PlayerSkinView referencing cfg_'s own storage (see
     *         PlayerSkinView for the exact lifetime contract). Plugins
     *         reusing a player's skin for their own human entities copy
     *         the fields out of the view.
     *
     * @note The views are valid while this Player is alive and its skin
     *       fields stay untouched; copy the strings to retain the data.
     */
    PlayerSkinView getPlayerSkin() const {
        return PlayerSkinView{cfg_.skin_id, cfg_.skin_data};
    }
    bool isOnline() const override {
        return connected_.load(std::memory_order_relaxed);
    }
    bool isOp() const override;
    void setOp(bool v) override;
    bool isBanned() const override;
    void setBanned(bool v) override;
    bool isWhitelisted() const override;
    void setWhitelisted(bool v) override;
    // Operators inherit the cursestone.* permission subtree.
    bool hasPermission(const std::string& name) const override {
        if (PermissibleBase::hasPermission(name))
            return true;
        if (!isOp())
            return false;
        static const std::string kRoot = "cursestone.";
        return name.size() > kRoot.size() && name.compare(0, kRoot.size(), kRoot) == 0;
    }
    void recalculatePermissions() override {
    }

    // --- Session lifecycle ---
    bool isConnected() const {
        return connected_.load(std::memory_order_relaxed);
    }
    bool loggedIn() const {
        return logged_in_.load(std::memory_order_relaxed);
    }
    void close(const std::string& reason = "disconnect.quitting");

    // --- Network callbacks ---
    void handleDataPacket(network::protocol::DataPacket& p);
    // Records one inbound wire frame for crash forensics. Called from the
    // network drain with the raw frame size (pid byte included) BEFORE
    // decode, so malformed frames — the interesting ones — still appear in
    // a client-loss tail.
    void recordInboundWire(uint8_t pid, size_t wire_len) {
        net_trace_.recordIn(pid, wire_len > 0 ? wire_len - 1 : 0);
    }
    // Logs packet-handler errors and kicks the player with details.
    void handlePacketError(uint8_t pid, const std::string& what);
    // Logs a PacketSanitizer violation in forensics-report style (packet name, field,
    // offending value, offset, hex dump) and records it in Diagnostics;
    // the packet has already been dropped by sendEncodedBody. Rate-limits
    // the crashdumps/ report file so a runaway producer cannot flood disk.
    void handleOutboundViolation(uint8_t pid, const std::vector<uint8_t>& body,
                                 const network::protocol::SanitizeViolation& v);
    // Client-loss forensics: classifies an abnormal disconnect (crash vs
    // forced close), prints one self-sufficient console line, and drops a
    // self-contained report under crashdumps/ with this client's exact
    // wire tail. Called from close() for every non-clean disconnect.
    void handleClientLost(const std::string& reason);
    void handleLogin(network::protocol::LoginPacket& p);
    void handleResourcePackClientResponse(network::protocol::ResourcePackClientResponsePacket& p);
    void handleResourcePackChunkRequest(network::protocol::ResourcePackChunkRequestPacket& p);
    void handleCommandStep(network::protocol::CommandStepPacket& p);
    void relaySoundEvent(network::protocol::LevelSoundEventPacket& p);
    void handleMovePlayer(double x, double y, double z, float yaw, float pitch, bool onGround);
    // Updates hunger and environmental damage each tick.
    void tickHungerAndDamage(uint64_t current_tick);
    void handleChat(const std::string& message);
    void handleBlockBreak(int x, int y, int z);
    void handleBlockPlace(int x, int y, int z, uint8_t face, int16_t heldItemId, uint8_t heldCount,
                          uint16_t heldDamage, float fx = 0.5f, float fy = 0.5f, float fz = 0.5f);
    // Hatches a spawn egg (item 383, aux = protocol-84 entity network id)
    // on the tapped face: drops the spawn cell to the first solid ground
    // below it, validates the egg's entity against the mob registry and
    // consumes one egg in survival. Kept public so the block-use path can
    // route here before any placement logic.
    void handleSpawnEggUse(world::World* lvl, int placeX, int placeY, int placeZ,
                           uint16_t eggAux, uint8_t face);
    void handlePlayerAction(int action, int x, int y, int z, int face);

    // --- Bow handling ---
    // Starts drawing a bow when the player uses it in the air.
    void handleUseItemAir(int16_t heldItemId);
    // Releases the bow, consumes arrows, and spawns the projectile.
    void releaseBow();

    // Broadcasts this player's pose state (sneak, sprint, bow draw,
    // on-fire, invisibility, breathing) as the complete metadata set, to
    // the player itself and every viewer.
    void broadcastPoseFlags();

    // Broadcasts the bow-use pose (DATA_FLAG_ACTION) to other players;
    // drawing = true raises the flag, false clears it. Deduplicated via
    // bow_pose_active_ so repeated air-use packets cannot spam viewers.
    void broadcastBowPose(bool drawing);

    // True when the inventory holds at least one arrow (creative players
    // are always considered stocked). Gates the bow-use pose so viewers
    // never see a draw animation a bow without ammo cannot back up.
    bool hasArrowInStock() const;

    // Sends the currently held item to every other client (MobEquipment
    // broadcast) so remote players render the item in this player's hand.
    void broadcastHeldItemToViewers();

    // Adds this player to the lists and entity views of other players.
    void announceSelfToOthers();

    // Respawns nearby players for this client.
    // Handles melee attacks against supported player entities.
    void handleInteract(int action, int64_t targetEid);

    // Respawns the player after death.
    void respawn();

    // Opens a chest, creates its tile if needed, and fires InventoryOpenEvent.
    void openChestAt(int x, int y, int z);

    // Closes the currently open chest or furnace.
    void closeOpenChest();

    // Resyncs a container slot on every OTHER player who has the same
    // tile open — each viewer with its own window id. Vanilla co-viewer
    // sync: without it the second viewer keeps the stale content and its
    // next click overwrites the first one's change.
    void broadcastChestSlotToViewers(int slot);
    void broadcastFurnaceSlotToViewers(int slot);

    // Opens a furnace and synchronizes its inventory and progress.
    void openFurnaceAt(int x, int y, int z);

    // Spawns a dropped item and returns its runtime entity ID.
    int64_t dropItem(double x, double y, double z, uint16_t itemId, uint8_t count, uint16_t damage,
                     double motionX = 0.0, double motionY = 0.2, double motionZ = 0.0,
                     uint32_t pickup_delay = 10, const std::string& nbt = "");

    // Returns the unit vector in the direction the player is looking.
    math::Vector3 getDirectionVector() const;

    // Validates and processes a dropped inventory item.
    void handleDropItem(network::protocol::DropItemPacket& pk);

    // --- Floating inventory ---
    // Tracks items temporarily held by the client cursor.
    void floatingAdd(const item::ItemStack& it);
    // Removes matching items from the floating buffer.
    item::ItemStack floatingTake(const item::ItemStack& want);
    bool floatingContains(const item::ItemStack& want) const;
    bool floatingRemove(const item::ItemStack& want);
    // Validates survival-mode slot changes against the floating buffer.
    bool beginSurvivalSlotWrite(inventory::Inventory* inv, int absSlot,
                                const item::ItemStack& target);
    // Honors a client-side pickup write: claims the matching dropped item
    // inside the pickup volume so the write is accepted instead of wiped
    // (the real client picks up drops before the server pickup delay ends).
    bool tryClaimNearbyDrop(const item::ItemStack& want);
    // Broadcasts the pickup of entity `taken_eid` by this player: every other
    // chunk viewer gets TakeItemEntityPacket(item, this player) followed by
    // RemoveEntityPacket(item), and the picker gets the same pair. Both
    // entity ids travel as real values — the 0.15.10 client resolves them
    // with Level::getEntity()/Level::getPlayer() and only plays the absorb
    // animation (TakeAnimationParticle, 3 ticks) plus the random.pop sound
    // when both lookups hit, so the historical eid=0 self-addressed form
    // leaves the picker without animation. The particle snapshots the item
    // entity into its own copy, making the immediate removal invisible.
    // `viewers` optionally receives the count of other viewers notified.
    void sendPickupSequence(world::World* lvl, int64_t taken_eid, int32_t cx, int32_t cz,
                            int* viewers = nullptr);
    // Returns cursor items to inventory and drops any overflow.
    void returnFloatingItems();

    // Validates sign edits and fires SignChangeEvent.
    void handleSignEdit(network::protocol::BlockEntityDataPacket& pk);

    // Consumes held food and updates hunger.
    void consumeHeldItem();

    // Sends block entity NBT to one player or all chunk viewers.
    void sendBlockEntityData(int32_t x, int32_t y, int32_t z, tile::Tile& t,
                             Player* only = nullptr);

    // The WorldEdit-route block write for one tile cell: an
    // UpdateBlockPacket carrying the LIVE grid's id + meta (a chest cell
    // reads 54 + facing 2..5, a furnace cell 61 + facing 2..5) with
    // FLAG_ALL_PRIORITY — byte-for-byte the packet World::
    // broadcastBlockUpdate builds for world.setBlock(). The 0.15 client
    // auto-creates the block actor when a block update lands (the exact
    // path a player-placed chest takes — the /we set 54:0 chests and
    // /we set 61:0 furnaces that render and open), while a standalone
    // BlockEntityData can only UPDATE an actor the client already holds,
    // never create one. Sent on the chunk stream (ordered channel 2) so
    // it can never overtake its own chunk: chunk -> block update (actor
    // born) -> BlockEntityData (actor refreshed). Read-only over the
    // tile state — no tile is created, moved or emptied by this packet.
    // Call it for the tiles tileNeedsActorAnnounce() accepts (chest,
    // furnace); signs and spawners bind from the chunk suffix alone.
    void sendTileBlockUpdate(int32_t x, int32_t y, int32_t z);

    // Appends the era-format tile suffix to a FullChunkData payload: the
    // serialized CLIENT spawn compound of every tile in the chunk,
    // concatenated as consecutive little-endian NBT compounds right after
    // the extra-data section. The 0.15 client creates its block actors
    // (chest model, sign text, furnace face) from exactly this suffix —
    // both era providers appended getSpawnCompound() of every Spawnable
    // to the chunk blob, and a standalone BlockEntityData never creates
    // an actor, so a chunk stream without the suffix ships invisible
    // chests. Empty tile list appends zero bytes: tile-less chunks keep
    // their exact old payload.
    void appendTileSpawnPayload(int32_t cx, int32_t cz,
                                std::vector<uint8_t>& blob);

    // Sends tile data for all block entities in a chunk.
    void sendChunkTiles(int32_t cx, int32_t cz);

    // Post-spawn tile resync: re-sends the BlockEntityData of every tile
    // in every chunk this player already tracks. The 0.15 client binds
    // block actors only from in-world traffic — tiles that rode the
    // loading screen can be dropped with it, and a normal session never
    // re-streams those chunks (the used-chunks marker stays set, and the
    // spawn acknowledgment this side once waited for does not exist in
    // the 0.15.10 protocol), so the tile would be lost forever and the
    // chest would render as an invisible, solid, loot-dropping block.
    // Cheap: only tile-bearing chunks produce packets, each one a ~35-byte
    // spawn compound on the chunk stream AFTER the client is in-world.
    void resendTrackedTiles();

    // --- Async chunk encode pipeline (PlayerChunks.cpp) ---
    // Snapshots @p ch on the tick thread and hands the snapshot to an
    // AsyncPool worker that produces the FullChunkDataPacket payload.
    // Deduplicates (cx,cz) against the in-flight slots and stops at the
    // outstanding-encode cap; falls back to an inline encode when the
    // pool is unavailable, stopping, or saturated.
    void submitChunkEncode(mcp_chunk_t* ch, int32_t cx, int32_t cz);
    // Sends ready encodes strictly in submission order (front of the
    // slot deque), respecting the per-tick chunk-count and byte budgets;
    // tiles, the used-chunks marker and the chunk's mobs ride each send.
    void flushChunkEncodes(int max_chunks, size_t max_bytes);

    // Sends the creative inventory contents.
    void sendCreativeInventory();

    // Synchronizes the main inventory and armor.
    void sendInventory();

    // Confirms an inventory slot change to the client.
    void sendSlot(int slot);

    // Saves player NBT and inventory data.
    // Serializes the player NBT and hands the file to the server's data
    // path. With @p async the gzip pass and the write run on a worker
    // thread (the periodic autosave path); synchronous callers (quit,
    // shutdown) keep the on-disk-before-return guarantee.
    void saveData(bool async = false);

    // Checks whether the player tracks a given chunk.
    bool isTrackingChunk(int32_t cx, int32_t cz) const;

    // Checks whether a block's chunk is within the player's view distance.
    bool canSeeBlock(int32_t cx, int32_t cz) const;

    // --- Mob-entity viewer knowledge ---
    // The 0.15.10 client keeps a received entity until an explicit
    // RemoveEntityPacket, so each mob's AddEntityPacket must reach a
    // client exactly once per session. The World's chunk-stream resend
    // consults this set before building the packet and records the id
    // after sending. Cleared on dimension switches — the client drops
    // its entity map there, and the re-stream re-sends every mob.
    // Main thread only, guarded by chunks_mtx_ like the streaming state.
    bool knowsMob(int64_t eid) const;
    void rememberMob(int64_t eid);
    // Drops one mob id from the known set: the crossing broadcast in
    // World::moveMob uses it when a mob leaves this viewer's chunk
    // range, so the client stops rendering a ghost the future move
    // packets (new-chunk scope) will never update.
    void forgetMob(int64_t eid);
    void clearKnownMobs();

    // --- Server-to-player packets ---
    // Sends a packet, optionally using the ordered channel. Takes the
    // packet by const&: the callee only serializes, so broadcast loops
    // stop paying two atomic refcount ops per recipient.
    void sendPacket(const std::shared_ptr<network::protocol::DataPacket>& p,
                    bool ordered = false);
    // Broadcast fast path: the caller encodes once and hands each player a
    // copy of the encoded [pid][body] bytes; queueing/flushing is shared
    // with sendPacket().
    void sendEncodedBody(std::vector<uint8_t> body, uint8_t pid, bool ordered = false);
    // Same queue path with the wire stream already resolved — the escape
    // hatch for packets whose ordering class the pid table cannot express
    // (the tile-announce UpdateBlock rides the chunk stream while ordinary
    // block edits keep the unordered stream).
    void sendEncodedBodyOnStream(std::vector<uint8_t> body, uint8_t pid,
                                 network::WireStream stream);
    // Flushes pending packets into batches.
    void flushPendingPackets();
    // Drains and sends ONLY the unordered stream right now. Combat
    // feedback (the hurt flash, the knockback motion) rides the unordered
    // stream and is perceived latency-critical: flushing it at the hit
    // keeps the strike and the client's red flash inside one round trip
    // even when the tick still has heavy phases ahead. The ordered
    // streams keep the end-of-tick flush.
    void flushUnorderedNow();
    void sendMessage(const std::string& msg) override;
    void kick(const std::string& reason = "disconnect.kicked");
    // Includes diagnostic details in the client's disconnect message.
    void kick(const std::string& reason, const std::string& detail);
    void teleport(double x, double y, double z);

    // playSound — plays one sound for THIS player only: a targeted
    // LevelEventPacket, the reference Level::addSound with an explicit
    // one-player list. The sound resolves from the reference catalog by
    // name ("random.click", "random.explode", ...) or decimal event id
    // ("1051"); @p pitch packs on the wire as (int)(pitch*1000), 0 =
    // the client default. Returns false for an unknown name (nothing is
    // sent).
    bool playSound(const std::string& sound, double x, double y, double z,
                   float pitch = 0.0f);

    // --- Spawning ---
    void doFirstSpawn();
    void completeLoginSequence();
    void sendCommandData();
    void sendChunksAroundSpawn();
    // Lifts a join position the terrain no longer fits (feet or head cell
    // solid — terrain regenerated differently, blocks placed over the
    // spot) to the first two-cell gap above solid ground. Bounded cell
    // walk in the spawn chunk, once per join at doFirstSpawn — the chunk
    // is resident by then, so the check never triggers generation.
    void settleJoinPosition();
    bool spawned() const {
        return spawned_.load(std::memory_order_relaxed);
    }
    int gamemode() const {
        return cfg_.gamemode;
    }
    void setGamemode(int gm);

    // --- Tick ---
    void onUpdate(uint64_t current_tick);
    // Re-streams chunks after the client's first spawn acknowledgment.
    void handleClientSpawnAck() {
        if (!srv_ || !srv_->getDefaultWorld())
            return;
        // Process only the first spawn acknowledgment.
        bool expected = false;
        if (!spawn_ack_done_.compare_exchange_strong(expected, true))
            return;
        {
            std::lock_guard<std::mutex> lk(chunks_mtx_);
            used_chunks_.clear();
        }
        // Fresh encode pipeline: the re-stream sends everything again, and
        // encodes already in flight for the old view must not be flushed
        // as duplicates (in-flight workers finish into the orphaned
        // pipeline and their payloads are dropped).
        chunk_encodes_.reset();
        // Restart chunk streaming around the player's current position.
        int cx = (int)(pos_.x) >> 4;
        int cz = (int)(pos_.z) >> 4;
        {
            std::lock_guard<std::mutex> lk(queue_mtx_);
            chunk_queue_.clear();
            chunk_queue_.emplace_back(cx, cz);
        }
        if (srv_ && srv_->debugMode()) {
            utils::MainLogger::get().info("[CHUNKS] Client spawn ACK for " + cfg_.username +
                                          " - re-streaming view radius " +
                                          std::to_string(cfg_.view_distance));
        }
    }

    // --- Inventory ---
    std::shared_ptr<inventory::PlayerInventory> getInventory() const {
        return inv_;
    }

    // Returns the inventory of the currently open container.
    inventory::Inventory* openContainerInventory() const;

    // Checks whether a chest or furnace is currently open.
    bool hasOpenContainer() const {
        return open_chest_ != nullptr || open_furnace_ != nullptr;
    }

    // --- Chunk coordinates ---
    int chunkX() const {
        return (int)(pos_.x) >> 4;
    }
    int chunkZ() const {
        return (int)(pos_.z) >> 4;
    }
    int viewDistance() const {
        return cfg_.view_distance;
    }

    // --- Network session ---
    // The network interface is owned by Network and is not transferred.
    void setSourceInterface(network::AdvancedSourceInterface* iface) {
        adv_iface_ = iface;
    }
    network::AdvancedSourceInterface* sourceInterface() const {
        return adv_iface_;
    }
    // Timestamp of the last received packet.
    uint64_t lastActivityMs() const {
        return last_activity_ms_;
    }
    Server* server() const {
        return srv_;
    }
    const PlayerConfig& config() const {
        return cfg_;
    }
    const std::string& ip() const {
        return cfg_.ip;
    }
    uint16_t port() const {
        return cfg_.port;
    }

    // --- Player NBT ---
    NbtPtr namedTag() const {
        return named_tag_;
    }
    void setNamedTag(NbtPtr n) {
        named_tag_ = std::move(n);
    }

    // --- Gamemode helpers ---
    bool isSurvival() const {
        return cfg_.gamemode == 0;
    }
    bool isCreative() const {
        return (cfg_.gamemode & 1) != 0;
    }
    // Checks whether the player's burn timer is active.
    bool isOnFire() const {
        return fire_ticks_ > 0;
    }
    bool isAdventure() const {
        return cfg_.gamemode == 2;
    }
    bool isSpectator() const {
        return cfg_.gamemode == 3;
    }

    // --- Player information ---
    // Returns the configured display name or the username.
    const std::string& getDisplayName() const {
        return display_name_.empty() ? cfg_.username : display_name_;
    }
    std::string getAddress() const {
        return cfg_.ip;
    }
    /**
     * @brief Last measured keepalive round-trip time of this player's
     *        session.
     * @return The RTT in milliseconds; 0 while no keepalive pong has
     *         arrived for the session yet.
     */
    uint32_t getPing() const {
        return adv_iface_ ? adv_iface_->sessionPing(cfg_.ip, cfg_.port) : 0;
    }
    /**
     * @brief The client UUID string the login packet carried.
     * @return The UUID exactly as the client sent it; empty before the
     *         login packet is processed.
     */
    const std::string& getUniqueId() const {
        return cfg_.uuid;
    }
    int64_t getClientId() const {
        return std::stoll(cfg_.client_id.empty() ? "0" : cfg_.client_id);
    }
    bool hasPlayedBefore() const {
        return named_tag_ != nullptr;
    }

    // --- Position and teleport ---
    math::Vector3 getNextPosition() const {
        return pos_;
    }
    // Returns the personal bed spawn or the world spawn.
    math::Vector3 getSpawn() const;
    void setSpawn(int x, int y, int z, bool save);
    // Returns the server spawn adjusted to safe terrain.
    math::Vector3 getServerSpawnSafe() const;
    void sendPosition(double x, double y, double z, double yaw = 0, double pitch = 0,
                      uint8_t mode = 0);

    // --- Chat and messaging ---
    void sendPopup(const std::string& msg);
    void sendTip(const std::string& msg);
    // --- Titles (the 1.1.x SetTitlePacket channel, the reference
    // Player::addTitle / addActionBarMessage / removeTitles /
    // setTitleDuration surface) ---
    // sendTitle shows the big title with an optional subtitle; negative
    // durations keep the client-side defaults.
    void sendTitle(const std::string& title, const std::string& subtitle = "",
                   int fadeIn = -1, int stay = -1, int fadeOut = -1);
    // addActionBarMessage shows small text above the hotbar.
    void addActionBarMessage(const std::string& msg);
    // removeTitles hides every title layer on the client's screen.
    void removeTitles();
    // setTitleDuration sets the title fade-in/stay/fade-out times in
    // ticks; negative values keep the client defaults (no packet is sent
    // unless every duration is non-negative).
    void setTitleDuration(int fadeIn, int stay, int fadeOut);
    // Sends a raw lang key with positional parameters as a TYPE_TRANSLATION
    // text packet. The client resolves the key in its own language table and
    // substitutes the %1$s..%9$s placeholders, so every player reads the
    // text in the language their game is set to.
    // `prefix` (e.g. TC::YELLOW) is prepended to the key like PMMP's
    // TextFormat::YELLOW . "%key": the client colors the translated line.
    void sendTranslation(const std::string& key,
                         const std::vector<std::string>& parameters = {},
                         const std::string& prefix = "");
    // CommandSender bridge: a connected client always carries a language
    // table, so the English fallback is unused on this path.
    void sendTranslatable(const std::string& key, const std::string& fallback,
                          const std::vector<std::string>& parameters = {},
                          const std::string& prefix = "") override;

    // --- Experience ---
    // Vanilla orb pickup gate (ExperienceOrb::playerTouch): an orb can only
    // be taken while the delay is 0; the pickup sets it back to 2 ticks.
    bool canTakeXpOrb() const {
        return xp_take_delay_ == 0;
    }
    void setXpTakeDelay(int ticks) {
        xp_take_delay_ = ticks < 0 ? 0 : ticks;
    }
    // Per-tick velocity estimate from accepted MovePlayerPacket deltas
    // (blocks per tick) — the motion throwables inherit at launch.
    double velocityEstX() const {
        return vel_est_x_;
    }
    double velocityEstY() const {
        return vel_est_y_;
    }
    double velocityEstZ() const {
        return vel_est_z_;
    }
    // --- Experience ---
    // Vanilla MCPE 0.15.10 model (Throwable/ExperienceOrb binary): the player carries a level, a
    // 0..1 progress within that level and a total-points counter. Orb
    // pickups route through addExperience, which applies the era level
    // cost curve and rolls level-ups in a loop, then pushes both HUD
    // attributes (player.experience, player.level).
    // exp: 0..100 progress percent within the level (attribute carries 0..1).
    // Kept for the plugin ABI (the SDK setExperience documents percent).
    void setExperience(int exp, int level);
    void sendExperience(int exp);
    void sendExperienceLevel(int level);
    int experienceLevel() const {
        return xp_level_;
    }
    int experienceProgressPercent() const {
        return (int)(xp_progress_ * 100.0f + 0.5f);
    }
    // Experience points inside the current level (progress × level cost).
    int experiencePoints() const;
    int experienceTotal() const {
        return xp_total_;
    }
    // Points needed to go from @p level to level+1 — the era curve the
    // 0.15.10 client binary uses (smmla bucket at Player::addExperience):
    // level<16 → 2L+7, 16..30 → 5L-38, 31+ → 9L-158.
    static int xpLevelCost(int level);
    // Vanilla orb pickup entry point: adds @p amount points, rolls level
    // ups, refreshes the total and syncs both attributes. Clamps negative
    // amounts to zero.
    void addExperience(int amount);
    // Direct level grant (commands/plugins path): keeps the progress bar
    // and recomputes the total, like the binary addLevels(int).
    void addLevels(int levels);

    // --- Health and food ---
    void setHealth(int h);
    // Heals and syncs the hearts attribute right away (potion effects
    // heal outside the hunger tick loop, which otherwise never pushes).
    void heal(float amount, const char* regainCause = "custom") override;
    // Synchronizes hunger, saturation, and exhaustion attributes.
    void sendFoodLevel();
    // Adds exhaustion; hunger drains after the exhaustion threshold.
    // The cause overload fires PlayerExhaustEvent BEFORE the accumulator
    // moves (cancel drops the increment, the amount can be rewritten);
    // the bare form reports the generic custom cause.
    void addExhaustion(float amount, int32_t cause);
    void addExhaustion(float amount) {
        addExhaustion(amount, event::player::PlayerExhaustEvent::CAUSE_CUSTOM);
    }
    // Applies a food level change through PlayerHungerChangeEvent; the
    // reason tells listeners which mechanic asked for it. Listener
    // side-effects that call back into setFoodLevel apply silently
    // (re-entrancy guard) so event storms are impossible.
    void setFoodLevel(int f, event::player::HungerChangeReason reason);
    // Shadows entity::Human::setFoodLevel so every Player-level food
    // write goes through the event path with the generic plugin reason.
    void setFoodLevel(int f) {
        setFoodLevel(f, event::player::HungerChangeReason::PLUGIN);
    }
    float foodExhaustion() const {
        return food_exhaustion_;
    }
    float foodSaturation() const {
        return food_saturation_;
    }
    // Sends updated health attributes.
    void sendHealthAttribute();
    // Sends health and hunger attributes.
    void sendAllAttributes();
    // Broadcasts the complete player metadata — the refreshed underwater
    // air counter (DATA_AIR) included — to self and viewers.
    void sendAir();
    // Blended potion-effect particle color, 0 when no effect is active.
    uint32_t blendedEffectColor() const;
    /**
     * @brief Composes the complete entity metadata packet for this player
     *        body, addressed to the given entity id.
     *
     * @details Carries the pose flag word (with the nametag-show bits 14/15
     * a named body must hold), the air counter, the nametag string, the
     * leash holder and the potion tint. Every player SetEntityDataPacket on
     * this server travels as this complete set: the 1.1.x client applies
     * metadata entries per key, so a flags-only word replaces the flag
     * value alone and clears the nametag-show bits the spawn metadata set,
     * hiding the nametag until the next rejoin.
     *
     * @param eid Entity id the packet is addressed to (the runtime id, or
     *            the eid 0 self alias).
     * @return The composed packet; delivery to the target clients is the
     *         caller's job.
     */
    std::shared_ptr<network::protocol::SetEntityDataPacket>
    buildFullEntityData(int64_t eid) const;
    // Full spawn metadata block (flags, air, nametag, silent, no-ai, lead,
    // potion tint, sleep state) — mirrors the reference spawn dataProperties.
    void sendFullEntityData(Player* viewer);
    bool isFoodEnabled() const {
        return cfg_.gamemode == 0;
    }

    // --- Chunk management ---
    bool isChunkLoaded(int cx, int cz) const;
    bool isChunkLoading(int cx, int cz) const;
    void unloadChunk(int cx, int cz);
    void sendChunk(int cx, int cz);

    // --- Visibility ---
    bool canSee(Player* other) const {
        return other != nullptr;
    }
    void hidePlayer(Player* /*other*/) {
    }
    void showPlayer(Player* /*other*/) {
    }
    void spawnTo(Player* player);
    void announceTo(Player* viewer);
    // uuid string -> the 16 raw bytes the player-list and AddPlayer
    // encoders write. Lenient: dashes and non-hex characters are skipped,
    // so every login UUID form lands on the same 16 bytes.
    static void parseUuidBytes(const std::string& s, std::array<uint8_t, 16>& out);

    // --- Sneaking ---
    // Reports whether the client is sneaking.
    bool isSneaking() const {
        return sneaking_;
    }
    void setSneaking(bool v);

    // --- Sleeping ---
    // Starts sleeping if the bed is available and the event allows it.
    bool sleepOn(int bx, int by, int bz);
    // Checks whether the player is currently sleeping.
    bool isSleeping() const {
        return sleeping_;
    }
    // Stops sleeping and resets the world sleep state.
    void stopSleep();
    // Returns the coordinates of the bed head.
    void sleepPos(int& bx, int& by, int& bz) const {
        bx = sleep_x_;
        by = sleep_y_;
        bz = sleep_z_;
    }
    // True while the personal spawn point overrides the world spawn (bed spawn).
    bool hasSpawnOverride() const {
        return has_spawn_override_;
    }
    // Returns the personal spawn coordinates (bed head when set).
    void spawnPos(int& sx, int& sy, int& sz) const {
        sx = spawn_x_;
        sy = spawn_y_;
        sz = spawn_z_;
    }
    // Wakes players sleeping in or near the specified bed.
    static void wakeSleepersOnBed(Server* srv, world::World* lvl, int bx, int by, int bz);
    // Clears the personal spawn of every player whose respawn point is the
    // specified bed (any of its halves) and points them back at the world spawn.
    static void clearSpawnsOnBed(Server* srv, world::World* lvl, int bx, int by, int bz);
    // Drops the personal spawn override back to the world spawn (bed broken
    // or missing, or bed spawn disabled) and informs the client.
    void resetSpawnToDefault();

    // --- Interaction ---
    bool canInteract(math::Vector3 pos, double maxDistance) const;
    /**
     * @brief Returns whether a position is within the interaction reach.
     *
     * Mirrors the reference check: the distance from the attacker's eye
     * line stays inside the range, and the position lies roughly ahead of
     * the attacker's facing direction (within the tolerance on the
     * direction-plane dot difference).
     *
     * @param pos The target position.
     * @param maxDistance The maximum reach.
     * @param maxDiff Tolerance of the direction-plane dot difference.
     * @return True when the position is reachable.
     */
    bool canInteract(math::Vector3 pos, double maxDistance, double maxDiff) const;
    bool canCollideWith(Entity* /*e*/) const {
        return false;
    }
    void resetFallDistance() {
    }

    // --- Flight ---
    bool getAllowFlight() const {
        return (cfg_.gamemode & 1) != 0;
    }
    void setAllowFlight(bool /*v*/) {
    }
    bool hasAutoJump() const {
        return true;
    }
    void setAutoJump(bool /*v*/) {
    }

    // --- Drops ---
    std::vector<cursestone::item::ItemStack> getDrops() const;

    // --- Windows ---
    int getWindowId(void* /*inventory*/) const {
        return -1;
    }
    int addWindow(void* /*inventory*/, int /*forceId*/ = -1) {
        return -1;
    }
    void removeWindow(void* /*inventory*/) {
    }

    // --- Crafting ---
    // Processes the crafting recipe and its reported inputs and outputs.
    void handleCraftingEvent(const std::array<uint8_t, 16>& recipe_uuid,
                             const std::vector<cursestone::item::ItemStack>& input,
                             const std::vector<cursestone::item::ItemStack>& output,
                             uint8_t window_id);

    // Matches and executes recipes in the 2x2 inventory grid.
    void handleInventoryCraft();

    // --- Dimensions ---
    // Returns the player's current world.
    World* getWorld() const;
    // Switches worlds and fires a cancellable teleport event.
    bool switchWorld(World* target, double x, double y, double z, bool throughPortal);
    // Travels to the Nether, scaling coordinates and resolving a portal.
    bool teleportToNether();
    // Returns to the Overworld, scaling coordinates and resolving a portal.
    bool teleportToOverworld();
    // Checks portal contact and initiates dimensional travel.
    void checkPortal();
    // Completes a dimension switch after chunks have streamed.
    void finishDimensionSwitch();
    // --- Multiworld player-visibility sync ---
    // Player entities spawn unconditionally between spawned players of the
    // SAME world (doFirstSpawn / announceSelfToOthers), so every world
    // change has to repair both ends of that contract by hand:
    //   - the world left behind keeps the departed body frozen at the last
    //     accepted position, because every per-player broadcast is
    //     world-scoped and no packet ever moves or removes it again;
    //   - the destination world has never held the arriving player;
    //   - the moving client keeps the previous world's bodies on a
    //     same-dimension switch (only a ChangeDimensionPacket wipes its
    //     entity map) and has never held the destination's.
    // The spawn primitive is announceTo() (PlayerList ADD + AddPlayerPacket
    // + full metadata); the despawn primitive is one RemoveEntityPacket
    // with the entity's runtime id. Clients ignore unknown entity ids, so
    // the removals are safe even for viewers that never held the entity.
    // The tab list is global — switching worlds must never send a
    // PlayerList REMOVE.
    // Removes this player's body from every spawned viewer of @p world.
    void despawnSelfFrom(World* world);
    // Spawns this player to every spawned viewer of @p world.
    void spawnSelfTo(World* world);
    // Removes every player of @p world from this client's view.
    void despawnWorldPlayersFrom(World* world);
    // Spawns every player of @p world on this client's view.
    void spawnWorldPlayersTo(World* world);

    // --- Settings ---
    void setMovementSpeed(float speed);
    void setAttribute(int attrId, float value);
    void sendSettings();

    // --- Potion effects (protocol 84 MobEffectPacket) ---
    // Sends the movement-speed attribute derived from the walk speed
    // base and the active speed/slowness effects.
    void sendMovementSpeedAttribute();
    // Recomputes the health capacity from the active Health Boost
    // effect (4 points per level over the vanilla 20) and clamps the
    // current health into it. Recomputed — never delta-stacked — so
    // expiry restores the plain 20-point pool.
    void applyHealthBoost();
    // Sends the vanilla generic.absorption attribute so the local client
    // draws the absorption heart row (0.15.10 reads it from UpdateAttributes).
    void sendAbsorptionAttribute();
    // Re-sends every active effect as an ADD packet (used at first spawn
    // after a login that restored persisted effects).
    void sendActiveEffects();
    // Throws the held splash potion as entity type 86 and consumes it.
    void throwSplashPotion();
    // Bottle o' Enchanting throw (item 384): same vanilla Throwable::shoot
    // pipeline as the splash potion, entity type 68, break → 3..10 XP orbs.
    void throwExpBottle();

    // --- Killer ---
    Entity* getKiller() const {
        return nullptr;
    }

    // Fist damage of an unarmed attack, kept for plugin compatibility:
    // the melee base now comes from Item::getAttackDamage(), whose default
    // matches this constant.
    static constexpr float BASE_ATTACK_DAMAGE = 1.0f;

    // Returns the current container window ID.
    uint8_t containerWindowId() const {
        return container_window_id_;
    }

    // Allocates the next container window ID.
    uint8_t openContainerWindow();

    // --- Batch packets ---
    bool batchDataPacket(const std::vector<uint8_t>& data);
    bool dataPacket(std::shared_ptr<network::protocol::DataPacket> pk) {
        sendPacket(pk);
        return true;
    }
    bool directDataPacket(std::shared_ptr<network::protocol::DataPacket> pk) {
        sendPacket(pk);
        return true;
    }

  protected:
    // Handles player death events and broadcasts the death message.
    void onDeath() override;
    // Broadcasts the hurt animation and updates health attributes.
    void onHealthChanged() override;

    // Effect lifecycle hooks (entity::Living): sync the effect to the
    // owner's client and to viewers, and refresh derived client state.
    void onEffectAdded(const entity::Effect& e) override;
    void onEffectModified(const entity::Effect& e) override;
    void onEffectRemoved(const entity::Effect& e) override;
    // Hunger effect interval: drains one food point per occurrence.
    void onHungerEffectTick(int amplifier) override;
    // Saturation effect interval: restores food and saturation.
    void onSaturationEffectTick(int amplifier) override;

    // Absorption pool sync: pushes the generic.absorption attribute packet.
    void setAbsorption(float v) override;
    void onAbsorptionChanged() override;

  private:
    // Sends one MobEffectPacket (self eid=0 + same-world viewers).
    void sendEffectPacket(const entity::Effect& e, uint8_t eventId);
    // One text layer of the title channel (title, subtitle, action bar,
    // or a clear/reset whose text stays empty); the fade durations ride
    // only the TYPE_TIMES packet.
    void sendTitleText(const std::string& text, int32_t type);
    // Recomputes the blended effect tint and broadcasts it as
    // DATA_POTION_COLOR / DATA_POTION_AMBIENT metadata to same-world
    // viewers (the reference Entity::recalculateEffectColor).
    void broadcastPotionColor();

  public:
    // Shared chunk spiral algorithm: center-out order over a Chebyshev
    // square of radius vd. Used by the per-player stream loop and by the
    // server's boot-time spawn pre-generation.
    static std::vector<std::pair<int32_t, int32_t>> buildChunkSpiral(int vd);

    // --- Damage pipeline ---
    /**
     * @brief Applies a prepared damage event following the reference
     *        attack pipeline.
     *
     * Players keep their creative immunity rules (creative victims only
     * take void and custom damage), stamp the death-message source before
     * the pipeline runs, and pay the damage exhaustion after a hit lands.
     *
     * @param amount The projected final damage used by the immunity window.
     * @param source The prepared damage event to fire.
     * @return CANCELLED when the event was cancelled, otherwise HURT/KILLED.
     */
    entity::DamageApply attack(float amount, event::entity::EntityDamageEvent& source) override;
    // Keeps the single-argument attack entry visible alongside the
    // two-argument overload above.
    using entity::Living::attack;
    // Creative players ignore ordinary damage, except void and custom causes.
    entity::DamageApply damage(float amount) override;
    entity::DamageApply damage(float amount, event::entity::DamageCause cause) override;
    entity::DamageApply damageByEntity(
        float amount, entity::Entity* damager,
        event::entity::DamageCause cause = event::entity::DamageCause::ENTITY_ATTACK) override;
    /// @brief The era Mob::knockback applied to this player as the
    ///        victim: halves the current motion and shoves it away from
    ///        the horizontal source point at the given strength, then
    ///        streams the SetEntityMotion to the victim's own client and
    ///        the chunk viewers. The hit feedback a mob melee or a
    ///        projectile owes its victim beyond the red flash.
    void applyKnockbackFrom(double source_x, double source_z, double base = 0.4) override;
    // Updates the burn timer and broadcasts the fire metadata flag.
    void setOnFire(int seconds) override;
    // Clears the burn timer and drops the on-fire overlay flag from every
    // client. Idempotent and packet-free when the player was not burning.
    void extinguishFire();

  private:
    Server* srv_;
    PlayerConfig cfg_;
    network::AdvancedSourceInterface* adv_iface_ = nullptr;
    std::shared_ptr<inventory::PlayerInventory> inv_;
    // Borrowed pointer; Server owns world instances.
    World* world_ = nullptr;
    // Only one chest or furnace can be open at a time.
    std::shared_ptr<tile::TileChest> open_chest_;
    std::shared_ptr<tile::TileFurnace> open_furnace_;
    // The vanilla 54-slot large-chest window, set instead of the plain
    // 27-slot inventory whenever the opened chest is one half of a
    // double chest. Shared by both halves, so co-viewers opening the
    // pair from opposite sides still sync against the same instance.
    std::shared_ptr<inventory::DoubleChestInventory> open_double_;
    // Active and next container window IDs.
    uint8_t container_window_id_ = 0;
    uint8_t next_container_window_id_ = 2;
    // Items temporarily held by the client cursor.
    std::vector<item::ItemStack> floating_items_;
    NbtPtr named_tag_; // Player data.
    std::atomic<bool> connected_{false};
    std::atomic<bool> logged_in_{false};
    std::atomic<bool> spawned_{false};

    // 1.1.x resource pack handshake progress: the info leg went out, the
    // DataInfo batch was answered once, and the pack stack was delivered
    // (COMPLETED only releases the play sequence after it).
    bool pack_info_sent_ = false;
    bool pack_data_sent_ = false;
    bool pack_stack_sent_ = false;

    // Delays first spawn until enough chunks reach the client.
    std::atomic<bool> awaiting_first_spawn_{false};
    static constexpr int FIRST_SPAWN_CHUNK_THRESHOLD = 9; // 3x3 area.
    uint64_t last_save_tick_ = 0;
    uint64_t start_time_ms_ = 0;    // Session start time.
    uint64_t last_activity_ms_ = 0; // Last packet timestamp.
    // --- Nametag and display name ---
    std::string nametag_;      // Empty means username.
    std::string display_name_; // Empty means username.
    // --- Bow draw state ---
    int64_t bow_start_action_ = -1; // Start tick; -1 means inactive.
    bool bow_pose_active_ = false;  // Action pose currently broadcast to viewers.

    // --- Hunger and environmental damage ---
    float food_saturation_ = 5.0f;   // Saturation drains before food.
    float food_exhaustion_ = 0.0f;   // Exhaustion accumulator.
    uint64_t last_eat_ms_ = 0;       // Eating/drinking cooldown.
    float movement_speed_base_ = 0.1f; // Walk speed before effect multipliers.
    bool invisible_ = false;         // Invisibility effect pose bit.
    float tick_move_dist_ = 0.0f;    // Horizontal distance moved this tick.
    bool food_attrs_dirty_ = false;  // Food attributes need syncing.
    // Re-entrancy guard for the exhaustion/hunger event dispatch: while
    // >0, nested addExhaustion/setFoodLevel calls apply directly without
    // firing another event, so a listener callback can never loop.
    uint8_t mechanic_event_depth_ = 0;
    uint64_t last_pos_y_ = 0;        // Previous Y position.
    bool last_pos_set_ = false;      // Fall-damage initialization guard.
    bool was_in_lava_ = false;       // Lava damage state.
    bool was_on_fire_ = false;       // Previous fire state.
    uint64_t last_fire_dmg_ms_ = 0;  // Fire damage interval.
    uint64_t last_lava_dmg_ms_ = 0;  // Lava damage interval.
    uint64_t last_fire_tick_dmg_ms_ = 0;
    uint64_t last_drown_dmg_ms_ = 0; // Drowning damage interval.
    uint64_t last_cactus_dmg_ms_ = 0;
    uint64_t last_regen_ms_ = 0;     // Natural regeneration interval.
    int starve_ticks_ = 0;           // Starvation damage accumulator.
    int air_ticks_ = 300;            // Remaining underwater air.
    int fire_ticks_ = 0;             // Remaining burn time.

    // --- Last damage state (drives the client-translatable death message) ---
    // damage()/damageByEntity() stamp these before the pipeline runs: a
    // lethal hit fires onDeath() synchronously, so the death message reads
    // the stamp set by the very hit that killed. onDeath() trusts a stamp
    // only inside the fight window, so stale state (e.g. /kill) degrades to
    // the vanilla generic death text instead of inventing a cause.
    event::entity::DamageCause last_damage_cause_ = event::entity::DamageCause::CUSTOM;
    uint64_t last_damage_tick_ = 0;     // Server tick of the last applied damage.
    std::string last_attacker_name_;    // Display name of the last entity damager.
    bool last_attacker_player_ = false; // True when the last damager was a player.
    uint64_t last_attacker_tick_ = 0;   // Server tick of the last entity damage.
    // Stamps the state above from the damage overrides in PlayerCombat.cpp.
    // Must run BEFORE the pipeline delegates into Living: a lethal hit fires
    // onDeath() synchronously, so the stamp set by the very killing hit is
    // the one the death message sees. Attacker records are kept separate
    // from the cause stamp — an environmental death (lava, fire, ...) after
    // a hit still resolves its ".player" fight variant while the attacker is
    // fresh, and never from a stale one.
    void stampLastDamage(event::entity::DamageCause cause, entity::Entity* damager);
    // Last pose flags word actually broadcast — broadcastPoseFlags() skips
    // its packets when the word has not changed, so repeated edge calls
    // (water tick, burn expiry) never touch the wire.
    int64_t last_sent_pose_flags_ = 0;
    bool pose_flags_sent_ = false;   // Guard for the cache above.
    // False only while the head is submerged without water breathing: it
    // holds the 1.1.x BREATHING flag bit down, which is what makes the
    // client draw the oxygen bar, and flips back on the first dry tick.
    bool breathing_ = true;

    // --- Experience state ---
    int xp_level_ = 0;               // Displayed level (player.level).
    float xp_progress_ = 0.0f;       // 0..1 progress within the level.
    int xp_total_ = 0;               // Lifetime points (NBT XpTotal).
    int xp_take_delay_ = 0;          // Ticks before the next orb pickup
                                     // (vanilla setXpTakeDelay(2)).
    double vel_est_x_ = 0.0;         // MovePlayer delta estimate (per tick).
    double vel_est_y_ = 0.0;
    double vel_est_z_ = 0.0;
    bool moved_this_tick_ = false;   // Movement flag for hunger updates.
    bool sprinting_ = false;         // Client sprint state.
    int sprint_dust_cd_ = 0;         // Ticks until the next sprint dust burst.
    bool sneaking_ = false;          // Client crouch state.

    // --- Vanilla mining timing ---
    // Server-side validation of the client's own break progress: the
    // earliest un-aborted ACTION_START_BREAK for the block being mined.
    // A repeated START_BREAK for the same position keeps the original
    // timestamp (clients re-announce while holding); a new position or
    // ACTION_ABORT_BREAK restarts it. Consumed by handleBlockBreak().
    int64_t mining_start_ms_ = 0;
    int32_t mining_x_ = 0, mining_y_ = 0, mining_z_ = 0;
    bool mining_tracked_ = false;

    // --- Sleep state ---
    // Stores the sleeping state and bed head coordinates.
    bool sleeping_ = false;
    int32_t sleep_x_ = 0, sleep_y_ = 0, sleep_z_ = 0;

    // --- Personal spawn ---
    // Uses the world spawn until a bed spawn is set.
    bool has_spawn_override_ = false;
    int32_t spawn_x_ = 0, spawn_y_ = 64, spawn_z_ = 0;

    // --- Nether portal state ---
    bool in_portal_ = false;      // Player is inside a portal.
    uint64_t last_portal_ms_ = 0; // Last portal travel timestamp.
    // Waits for chunks before completing a dimension switch.
    bool dimension_spawn_pending_ = false;
    uint64_t dimension_switch_ms_ = 0;
    // World to return to after Nether travel.
    World* portal_return_ = nullptr;
    // Stores the last portal pair for round-trip travel.
    bool portal_link_used_ = false;
    int32_t portal_link_ax_ = 0, portal_link_ay_ = 0, portal_link_az_ = 0;
    int32_t portal_link_bx_ = 0, portal_link_by_ = 0, portal_link_bz_ = 0;
    uint8_t portal_link_adim_ = 0, portal_link_bdim_ = 0;

    bool on_ground_fall_check_ = true; // Last client-reported ground state.
    float fall_distance_ = 0.0f;       // Accumulated fall distance.
    // One hard-landing dust per landing: armed again as soon as the client
    // reports airborne, so a grounded streak never repeats the burst while
    // the fall distance waits for the stats tick to clear it.
    bool landing_dust_sent_ = false;

    // Resolves a portal destination in the target world.
    bool resolvePortalDestination(World* target, double& x, double& y, double& z,
                                  PortalArrival& arrival);
    // Stores a completed portal link.
    void storePortalLink(const PortalArrival& from, uint8_t from_dim, const PortalArrival& to,
                         uint8_t to_dim);

    // Spiral for the radius onUpdate() used last; main thread only.
    int spiral_cache_radius_ = -1;
    std::vector<std::pair<int32_t, int32_t>> spiral_cache_;
    // Steady-clock ms of the last accepted chat message (anti-spam).
    int64_t last_chat_ms_ = 0;

    // Chunks already sent to this player, protected by chunks_mtx_.
    std::unordered_set<int64_t> used_chunks_;
    mutable std::mutex chunks_mtx_;
    // Mob entity ids this client has received an AddEntityPacket for.
    // Append-only: eids are monotonically allocated, so a stale entry of
    // a removed mob can never collide with a fresh one, and the client
    // keeps entities across chunk unloads anyway. Protected by
    // chunks_mtx_.
    std::unordered_set<int64_t> known_mobs_;
    // View radius the client last requested, already clamped to
    // cfg_.view_distance. 0 until the first RequestChunkRadiusPacket
    // arrives; chunk streaming then falls back to cfg_.view_distance.
    // Written by the network thread, read by the tick thread.
    std::atomic<int32_t> client_chunk_radius_{0};
    // Ordered-payload drop total last seen for this endpoint. When the
    // transport reports a higher value, ordered payloads were discarded
    // without ever reaching the client and it will never re-request
    // them — clearing used_chunks_ makes the streaming loop re-send the
    // whole view. Tick thread only.
    uint64_t last_ordered_drops_seen_ = 0;
    // Ensures the spawn acknowledgment triggers re-streaming only once.
    std::atomic<bool> spawn_ack_done_{false};

    // --- Post-spawn tile resync ---
    // Set by doFirstSpawn (tick thread), consumed one tick later by the
    // stream loop: by then the client has processed PLAYER_SPAWN and is
    // in-world, so the re-sent tile NBT actually binds block actors. The
    // latch carries the tick the resync may fire at; the pending flag and
    // the latch both live on the tick thread.
    bool tile_resync_pending_ = false;
    uint64_t tile_resync_at_tick_ = 0;

    // Pending chunk requests in spiral order.
    std::vector<std::pair<int32_t, int32_t>> chunk_queue_;
    mutable std::mutex queue_mtx_;

    // --- Async chunk encode pipeline state ---
    // The stream loop no longer runs mcp_chunk_network_serialize() on the
    // tick thread: it snapshots the chunk (memcpy-bound) and hands the
    // snapshot to an AsyncPool worker, which produces the wire payload.
    // Chunks are sent strictly in submission order: flushChunkEncodes()
    // only sends from the front of `slots` and stops at the first entry
    // that is not ready yet — the per-player reorder buffer.
    //
    // The pipeline lives in a shared_ptr because worker tasks outlive the
    // player: a task captures ONLY the pipeline, its sequence number and
    // the snapshot it owns — never the Player, the World or ChunkManager —
    // so a disconnect or a server shutdown can never leave a worker
    // touching freed state. On disconnect the pending slots are simply
    // never flushed; tasks fill them, drop their reference, and the
    // pipeline dies with the last worker that used it.
    struct ChunkEncodeSlot {
        uint64_t seq = 0;      // Submission order == wire order.
        int32_t cx = 0, cz = 0;
        bool ready = false;    // Worker finished (wire may still be null on OOM).
        size_t wire_len = 0;
        utils::BufferPtr wire; // FullChunkDataPacket payload once ready.
    };
    struct ChunkEncodePipeline {
        std::mutex mtx;
        uint64_t next_seq = 0;             // Submission sequence counter.
        std::deque<ChunkEncodeSlot> slots; // Submission (== send) order.
    };
    // Null until the first submit; reset on every re-stream trigger
    // (spawn ack, teleport, world switch, disconnect) so stale encodes of
    // the old view can never be sent.
    std::shared_ptr<ChunkEncodePipeline> chunk_encodes_;
    // Outstanding encodes (pending + ready-unflushed) per player. The
    // cap keeps the reorder buffer and the wire buffers bounded — worst
    // case ~24 x 83 KB of payload per player.
    static constexpr size_t kMaxOutstandingChunkEncodes = 24;

    mutable std::mutex batch_mtx_;
    // Per-WireStream outbound queues (see AdvancedSourceInterface.h). The
    // chunk queue is its own list so FullChunkData and the BlockEntityData
    // of its tiles leave in one FIFO per flush and share one
    // RELIABLE_ORDERED channel: the 0.15 client wipes a chunk's block
    // actors when the chunk payload arrives, so tile NBT that overtakes its
    // chunk on a reordering network binds an actor the client then
    // destroys — the invisible-chest bug.
    std::vector<std::vector<uint8_t>> batch_unordered_; // channel 1 (RELIABLE)
    std::vector<std::vector<uint8_t>> batch_login_;     // channel 0 (RELIABLE_ORDERED)
    std::vector<std::vector<uint8_t>> batch_chunks_;    // channel 2 (RELIABLE_ORDERED)
    size_t batch_bytes_ = 0;
    // Flush batches immediately when they reach 32 KB.
    static constexpr size_t BATCH_FLUSH_BYTES = 32 * 1024;

    // --- Crash forensics ---
    // Always-on per-client wire recorder: the last outbound frames (with a
    // 16-byte payload preview each) and the last inbound pids. A client
    // crash dump needs "what did THIS client receive last", which the
    // global Diagnostics ring cannot answer. Written from the same thread
    // that owns the batch queues; read at close() time.
    diagnostics::PacketForensics net_trace_;
    // Rate limiter for the sanitizer's crashdumps/ report files: one file
    // per violation burst, console logging stays unlimited.
    uint64_t last_violation_report_ms_ = 0;

    // Ensures close() cleanup runs only once across threads.
    std::once_flag close_once_;
    // Defers player removal to the main server thread.
    std::atomic<bool> pending_removal_{false};

  public:
    // Checks whether player removal is pending.
    bool isPendingRemoval() const {
        return pending_removal_.load(std::memory_order_acquire);
    }
};
} // namespace cursestone