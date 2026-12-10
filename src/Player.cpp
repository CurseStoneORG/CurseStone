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
#include "Player.h"
#include "plugin/api/BindRuntime.h"
#include "player/PlayerInternal.h"
#include "utils/TextColor.h"
#include "workbench/WorkbenchManager.h"
#include "diagnostics/Diagnostics.h"
#include "diagnostics/DiagnosticEngine.h"
#include "world/World.h"
#include "world/format/Chunk.h"
#include "block/BlockIds.h"
#include "network/protocol/DisconnectPacket.h"
#include "network/protocol/MovePlayerPacket.h"
#include "network/protocol/PlayerListPacket.h"
#include "network/protocol/RemoveEntityPacket.h"
#include "inventory/PlayerInventory.h"
#include "permission/BanEntry.h"
#include "permission/BanList.h"
#include "event/EventManager.h"
#include "event/player/PlayerQuitEvent.h"
#include "event/player/PlayerTeleportEvent.h"
#include "event/player/PlayerGamemodeChangeEvent.h"
#include "nbt/tag/CompoundTag.h"
#include "nbt/tag/DoubleTag.h"
#include "nbt/tag/FloatTag.h"
#include "nbt/tag/ListTag.h"
#include "nbt/tag/StringTag.h"
#include "nbt/tag/Tag.h"
#include "item/ItemNbt.h"
#include "utils/CRaii.h"
#include "utils/MainLogger.hpp"
#include "utils/Utils.h"
#include <atomic>
#include <chrono>
#include <cmath>
#include <ctime>
#include <fstream>
#include <sstream>

namespace cursestone {

// Phase 0: Player construction and destruction.
Player::Player(Server* srv, PlayerConfig cfg)
    : entity::Human(cfg.runtime_eid, nullptr), srv_(srv), cfg_(std::move(cfg)) {
    inv_ = std::make_shared<inventory::PlayerInventory>();
    inv_->setOwner(this); // Enables slot-change packets.
    connected_.store(true, std::memory_order_relaxed);
    setMaxHealth(20);
    setHealth(20);
    // Initialize hunger.
    food_saturation_ = 5.0f;
    food_exhaustion_ = 0.0f;
    last_eat_ms_ = 0;
    last_pos_set_ = false;
    was_in_lava_ = false;
    was_on_fire_ = false;
    // Use world spawn unless login data overrides it.
    if (getWorld()) {
        auto sp = getWorld()->spawn();
        pos_.x = sp.x + 0.5;
        pos_.y = sp.y;
        pos_.z = sp.z + 0.5;
    }
}
Player::~Player() {
    // F11: every Lua handle to this player expires with it.
    plugin::invalidateHandles<Player>(this);
    // Never call close() here: shared_from_this() may throw during destruction.
    // close() normally saves data before the object is destroyed.
    // Perform a minimal save if shutdown bypassed close().
    if (connected_.load(std::memory_order_relaxed)) {
        try {
            if (named_tag_ && srv_ && !cfg_.username.empty()) {
                cursestone::nbt::set_double(named_tag_.get(), "PosX", pos_.x);
                cursestone::nbt::set_double(named_tag_.get(), "PosY", pos_.y);
                cursestone::nbt::set_double(named_tag_.get(), "PosZ", pos_.z);
                cursestone::nbt::set_float(named_tag_.get(), "Yaw", yaw_);
                cursestone::nbt::set_float(named_tag_.get(), "Pitch", pitch_);
                cursestone::nbt::set_int(named_tag_.get(), "playerGameType", cfg_.gamemode);
                srv_->saveOfflinePlayerData(cfg_.username, named_tag_);
            }
        } catch (...) {}
        connected_.store(false, std::memory_order_relaxed);
    }
}

bool Player::isOp() const {
    // Read the server's in-memory operator list.
    return srv_ && srv_->isOp(cfg_.username);
}
void Player::setOp(bool v) {
    if (srv_)
        srv_->setOp(cfg_.username, v);
}
bool Player::isBanned() const {
    if (!srv_)
        return false;
    return srv_->getNameBans().isBanned(cfg_.username);
}
void Player::setBanned(bool v) {
    if (!srv_ || cfg_.username.empty())
        return;
    if (v) {
        srv_->getNameBans().add(permission::BanEntry(cfg_.username, "Banned"));
    } else {
        srv_->getNameBans().remove(cfg_.username);
    }
}
bool Player::isWhitelisted() const {
    if (!srv_ || !srv_->whitelistEnabled())
        return true;
    // No whitelist file support yet.
    return true;
}
void Player::setWhitelisted(bool /*v*/) {
}

// uuid string -> the 16 raw bytes the player-list and AddPlayer encoders
// write. Lenient: dashes and non-hex characters are skipped, so both the
// dashed and the packed login UUID forms land on the same 16 bytes.
void Player::parseUuidBytes(const std::string& s, std::array<uint8_t, 16>& out) {
    out.fill(0);
    if (s.empty())
        return;
    size_t bi = 0;
    auto hexVal = [](char c) -> int {
        if (c >= '0' && c <= '9')
            return c - '0';
        if (c >= 'a' && c <= 'f')
            return c - 'a' + 10;
        if (c >= 'A' && c <= 'F')
            return c - 'A' + 10;
        return -1;
    };
    for (size_t i = 0; i + 1 < s.size() && bi < 16; ++i) {
        int hi = hexVal(s[i]);
        if (hi < 0)
            continue; // dashes (and anything non-hex) are skipped
        size_t j = i + 1;
        while (j < s.size() && s[j] == '-')
            ++j;
        if (j >= s.size())
            break;
        int lo = hexVal(s[j]);
        if (lo < 0)
            continue;
        out[bi++] = (uint8_t)((hi << 4) | lo);
        i = j;
    }
}

// Phase 9: Thread-safe player shutdown.
void Player::close(const std::string& reason) {
    // Keep the player alive throughout cleanup.
    // Continue safely if shared_from_this() fails during shutdown.
    std::shared_ptr<Player> self;
    try {
        self = shared_from_this();
    } catch (...) {
        // Continue without the shared ownership safeguard.
    }

    std::call_once(close_once_, [this, &reason]() {
        // Flush queued packets before marking the player disconnected.
        flushPendingPackets();

        bool expected = true;
        if (!connected_.compare_exchange_strong(expected, false)) {
            // Already closed; ensure removal.
            pending_removal_.store(true, std::memory_order_release);
            return;
        }

        // Session teardown detail rides DEBUG: the normal log shows the
        // player leaving via the chat line ("X left the game"), while debug
        // mode keeps the close reason for forensics.
        utils::MainLogger::get().debug("Closing player " + cfg_.username + " (" + cfg_.ip + ":" +
                                       std::to_string(cfg_.port) + "): " + reason);

        // Client-crash diagnostics: a clean quit carries the client's own
        // disconnect packet ("client disconnect"), the quit path uses the
        // default reason and kicks are prefixed. Anything else means the
        // session died from silence (client crash, dead uplink) or a
        // server-side error — classify it forensics-style and preserve this
        // client's exact wire tail in a crashdumps/ report.
        if (reason != "client disconnect" && reason != "disconnect.quitting" &&
            reason.rfind("kicked: ", 0) != 0) {
            try {
                handleClientLost(reason);
            } catch (...) {
                // Never let diagnostics fail the close path.
            }
        }

        // Release the player's open chest and update its viewer count.
        closeOpenChest();

        // Clear the sleeping state before despawning the player.
        stopSleep();

        // Record session statistics for diagnostics.
        {
            uint64_t now_ms = (uint64_t)(std::chrono::duration_cast<std::chrono::milliseconds>(
                                             std::chrono::system_clock::now().time_since_epoch())
                                             .count());
            uint64_t session_ms = now_ms - (start_time_ms_ > 0 ? start_time_ms_ : now_ms);
            uint64_t last_act = now_ms - (last_activity_ms_ > 0 ? last_activity_ms_ : now_ms);
            size_t chunk_q = 0;
            {
                std::lock_guard<std::mutex> lk(queue_mtx_);
                chunk_q = chunk_queue_.size();
            }
            WorkbenchManager::get().onDisconnect(cfg_.username, reason, session_ms, last_act,
                                                 chunk_q);
        }

        // Return cursor items before saving player data.
        returnFloatingItems();
        try {
            if (named_tag_ && srv_ && !cfg_.username.empty()) {
                saveData();
            }
        } catch (...) {
            utils::MainLogger::get().warn("[CLOSE] " + cfg_.username + " saveData threw exception");
        }

        // Despawn this entity for other players.
        // Use a snapshot to keep recipients alive during packet delivery.
        // Skip players who never received this entity's spawn packet.
        try {
            if (srv_) {
                const auto& snapshot = srv_->playersSnapshotRef();
                auto pk = std::make_shared<network::protocol::RemoveEntityPacket>();
                pk->eid = runtimeId();
                for (auto& other : snapshot) {
                    if (!other)
                        continue;
                    if (other.get() == this)
                        continue;
                    if (other->isPendingRemoval())
                        continue;
                    if (!other->spawned())
                        continue;
                    if (other->getWorld() != getWorld())
                        continue; // Same world.
                    try {
                        other->sendPacket(pk);
                    } catch (...) {}
                }
            }
        } catch (...) {}

        // Drop this player from the other clients' player list. The tab
        // entry only disappears when an explicit REMOVE reaches the client
        // — without it the name lingers there until the viewer reconnects.
        // The list is global (doFirstSpawn announces every spawned player),
        // so the removal is broadcast to everyone still listed.
        try {
            if (srv_ && !cfg_.uuid.empty()) {
                auto rm = std::make_shared<network::protocol::PlayerListPacket>();
                rm->type = network::protocol::PlayerListPacket::TYPE_REMOVE;
                network::protocol::PlayerListPacket::Entry re;
                parseUuidBytes(cfg_.uuid, re.uuid);
                rm->entries.push_back(std::move(re));
                for (auto& other : srv_->playersSnapshotRef()) {
                    if (!other || other.get() == this)
                        continue;
                    if (other->isPendingRemoval() || !other->spawned())
                        continue;
                    try {
                        other->sendPacket(rm);
                    } catch (...) {}
                }
            }
        } catch (...) {}

        // Broadcast the quit message while allowing event cancellation.
        // The blank line ahead of it visually closes the session block that
        // opened with the login line.
        try {
            if (srv_ && !cfg_.username.empty()) {
                const std::string english = cfg_.username + " left the game";
                auto ev = event::EventManager::get().fire<event::player::PlayerQuitEvent>(
                    this, english);
                if (!ev.isCancelled() && !ev.message.empty()) {
                    utils::MainLogger::get().raw("\n");
                    // Unchanged default -> client-translated multiplayer.player.left;
                    // a listener-rewritten message keeps the raw-text path.
                    if (ev.message == english)
                        srv_->broadcastTranslation("multiplayer.player.left", {cfg_.username},
                                                   english, TC::YELLOW);
                    else
                        srv_->broadcastMessage(ev.message);
                }
            }
        } catch (...) {}

        // Release loaded chunks and pending chunk requests.
        {
            std::lock_guard<std::mutex> lk(chunks_mtx_);
            used_chunks_.clear();
        }
        // Drop the async chunk encode pipeline: in-flight workers keep
        // their shared_ptr copy and finish filling the orphaned slots, but
        // nothing will ever flush them (the connection is going away).
        chunk_encodes_.reset();
        {
            std::lock_guard<std::mutex> lk(queue_mtx_);
            chunk_queue_.clear();
        }

        // Do not call closeSession() here; see the shutdown notes above.
        // Mark for removal on the next server tick.
        pending_removal_.store(true, std::memory_order_release);
    });
}

void Player::kick(const std::string& reason) {
    kick(reason, "");
}

void Player::kick(const std::string& reason, const std::string& detail) {
    // Include optional diagnostic details in the disconnect message.
    std::string message = reason;
    if (!detail.empty()) {
        message += "\n";
        message += detail;
    }
    if (connected_.load(std::memory_order_relaxed)) {
        auto dp = std::make_shared<network::protocol::DisconnectPacket>();
        dp->message = message;
        sendPacket(dp);
        // Flush the disconnect packet before closing the session.
        flushPendingPackets();
    }
    // Close the session before close() to avoid re-entrant shutdown crashes.
    if (adv_iface_ && !cfg_.ip.empty()) {
        adv_iface_->closeSession(cfg_.ip, cfg_.port, message);
    }
    // Prefix so Player::close can tell a server-side kick from a client
    // that died in silence (the client-lost report must not fire here).
    close("kicked: " + reason);
}

namespace {

// Local UTC stamp for client-loss report filenames ("%Y%m%d_%H%M%S"),
// same style the server crashdump uses.
std::string clientLostStamp(uint64_t wall_ms) {
    std::time_t t = static_cast<std::time_t>(wall_ms / 1000);
    std::tm tm{};
#if defined(_WIN32)
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y%m%d_%H%M%S", &tm);
    return buf;
}

} // namespace

// ---------------------------------------------------------------------------
// Client-loss forensics (self-contained single-line report style)
//
// A dead 0.15.10 client cannot tell the operator anything — the device just
// shows its own generic crash screen. This is the server's answer: classify
// the loss, print ONE self-sufficient console line, and drop a self-contained
// report under crashdumps/ carrying this client's exact wire tail (with hex
// previews) plus the global server context.
// ---------------------------------------------------------------------------
void Player::handleClientLost(const std::string& reason) {
    diagnostics::Diagnostics& diags = diagnostics::Diagnostics::get();

    const uint64_t now_ms = (uint64_t)(std::chrono::duration_cast<std::chrono::milliseconds>(
                                           std::chrono::system_clock::now().time_since_epoch())
                                           .count());
    const uint64_t session_ms = now_ms - (start_time_ms_ > 0 ? start_time_ms_ : now_ms);
    const uint64_t idle_ms = now_ms - (last_activity_ms_ > 0 ? last_activity_ms_ : now_ms);

    // Classification. The RakNet timeout sweep reaping the session means
    // the client stopped answering entirely — for a game client that is a
    // crash (process gone) or a dead uplink, never a deliberate quit.
    const char* classification;
    if (reason == "timeout") {
        classification =
            "CLIENT CRASH or dead uplink — the client stopped answering entirely "
            "(no 0x15 disconnect; session reaped by the timeout sweep)";
    } else if (reason == "bad batch") {
        classification = "client sent an undecodable batch — corrupt client or tampering";
    } else {
        classification = "forced close (server-side error path)";
    }

    // The wire tail is the smoking gun: whatever went out last is what the
    // client parsed last. A loss within a second of a big packet is a
    // malformed-payload lead, so state it on the console directly.
    const std::string out_summary = net_trace_.summarizeOutbound();

    // One self-sufficient console line, forensics-report style.
    // Client-side crashes render as a Diagnostic Engine block (E5002):
    // what happened, the wire tail lead, and where the full report lives.
    // No file:line is invented — this is a runtime event, so the block has
    // no snippet, only notes and help.
    {
        diagnostics::Diagnostic d;
        d.code = 5002;
        d.severity = diagnostics::DiagSeverity::Error;
        d.title = "Client lost: " + cfg_.username + " (" + cfg_.ip + ":" +
                  std::to_string(cfg_.port) + ")";
        if (reason == "timeout") {
            d.notes.push_back(
                "the client stopped answering entirely (no 0x15 disconnect; session reaped by "
                "the timeout sweep) — a client crash or a dead uplink");
        } else if (reason == "bad batch") {
            d.notes.push_back("the client sent an undecodable batch — corrupt client or tampering");
        } else {
            d.notes.push_back("forced close (server-side error path): " + reason);
        }
        if (!out_summary.empty())
            d.notes.push_back("last outbound wire traffic: " + out_summary);
        d.help.push_back("The client device may have crashed; ask the player to restart the game.");
        diagnostics::DiagEngine::emit(d);
    }

    // Record in the global error ring (a later server crashdump shows the
    // lead-up) without printing a second console line.
    try {
        diags.report("client-lost",
                     "Player " + cfg_.username + " lost connection (" + reason + ")",
                     out_summary, /*console=*/false);
    } catch (...) {
    }

    // ---- self-contained report: this client's final wire moments ----
    std::ostringstream detail;
    detail << "Classification: " << classification << "\n"
           << "Reason string:  " << reason << "\n"
           << "Address:        " << cfg_.ip << ":" << cfg_.port << "\n"
           << "Session:        " << session_ms / 1000 << "s; silent for the last "
           << idle_ms / 1000 << "s\n"
           << "Position:       " << pos_.x << ", " << pos_.y << ", " << pos_.z << " (chunk "
           << chunkX() << ", " << chunkZ() << ")\n"
           << "Gamemode:       " << cfg_.gamemode << "\n"
           << "Wire totals:    " << net_trace_.totalOut() << " out / " << net_trace_.totalIn()
           << " in\n"
           << "Last outbound:  " << out_summary << "\n"
           << "\n--- Outbound tail (what THIS client received last) ---\n"
           << net_trace_.renderOutboundTail(srv_ && srv_->clientDebug()
                                                ? diagnostics::PacketForensics::kOutCapacity
                                                : 32)
           << "\n--- Inbound tail (what the client last managed to send) ---\n"
           << net_trace_.renderInboundTail(srv_ && srv_->clientDebug()
                                               ? diagnostics::PacketForensics::kInCapacity
                                               : 8)
           << "\n--- Server context ---\n"
           << diags.renderContext()
           << "\n--- Players online ---\n"
           << diags.renderPlayers()
           << "\n--- Recent server errors ---\n"
           << diags.renderRecentErrors(20)
           << "\n--- Recent server packet flow (global) ---\n"
           << diags.renderRecentPackets(40);

    // Unique, filesystem-safe paths beside the other crashdumps.
    static std::atomic<uint64_t> report_seq{0};
    const uint64_t seq = report_seq.fetch_add(1, std::memory_order_relaxed);
    std::ostringstream fname;
    fname << diags.dumpDir() << "/crashdumps/client-lost_" << clientLostStamp(now_ms) << "_"
          << (now_ms % 1000) << "_" << seq;
    const std::string json_path = fname.str() + ".json";
    const std::string log_path = fname.str() + ".log";

    {
        std::ofstream f(json_path);
        if (f) {
            f << "{\n"
              << "  \"kind\": \"client-lost\",\n"
              << "  \"player\": \"" << diagnostics::json_escape(cfg_.username) << "\",\n"
              << "  \"reason\": \"" << diagnostics::json_escape(reason) << "\",\n"
              << "  \"classification\": \"" << diagnostics::json_escape(classification) << "\",\n"
              << "  \"time_utc\": \"" << diagnostics::json_escape(clientLostStamp(now_ms))
              << "\",\n"
              << "  \"detail\": \"" << diagnostics::json_escape(detail.str()) << "\"\n"
              << "}\n";
        }
    }
    {
        std::ofstream lf(log_path);
        if (lf) {
            lf << "CurseStone client-loss report\n"
               << "==============================\n"
               << "Player:   " << cfg_.username << " (" << cfg_.ip << ":" << cfg_.port << ")\n"
               << "Time:     " << clientLostStamp(now_ms) << " UTC\n\n"
               << detail.str();
        }
    }

    utils::MainLogger::get().debug("Client-loss report written to " + json_path);
}

void Player::teleport(double x, double y, double z) {
    // Allow teleport events to cancel the operation.
    auto ev = event::EventManager::get().fire<event::player::PlayerTeleportEvent>(
        this, pos_.x, pos_.y, pos_.z, x, y, z);
    if (ev.isCancelled())
        return;

    int32_t old_cx = (int)pos_.x >> 4;
    int32_t old_cz = (int)pos_.z >> 4;
    pos_.x = ev.toX;
    pos_.y = ev.toY;
    pos_.z = ev.toZ;
    int32_t new_cx = (int)pos_.x >> 4;
    int32_t new_cz = (int)pos_.z >> 4;

    // Reset chunk streaming when teleporting to another chunk.
    // Previously sent chunks may no longer be loaded by the client.
    if (new_cx != old_cx || new_cz != old_cz) {
        {
            std::lock_guard<std::mutex> lk(chunks_mtx_);
            used_chunks_.clear();
        }
        // Fresh encode pipeline: encodes of the old view must never be
        // flushed into the new view (in-flight workers finish into the
        // orphaned pipeline and their payloads are dropped).
        chunk_encodes_.reset();
        {
            std::lock_guard<std::mutex> lk(queue_mtx_);
            chunk_queue_.clear();
            chunk_queue_.emplace_back(new_cx, new_cz);
        }

        // Destination pre-warm: the spiral stream only starts asking for the
        // destination next tick, and the 3x3 core decides whether arrival
        // feels instant or frozen-in-air. Submitting it here (the same seam
        // switchWorld() uses) has the core chunks generating while the
        // position reset is still in flight to the client.
        if (srv_ && getWorld() && srv_->getAsyncPool()) {
            auto& chunks = getWorld()->chunks();
            for (int dx = -1; dx <= 1; ++dx)
                for (int dz = -1; dz <= 1; ++dz)
                    chunks.getChunkOrRequestAsync(new_cx + dx, new_cz + dz,
                                                  srv_->getAsyncPool());
        }
    }

    // Send a position reset packet if the player has spawned.
    if (spawned_.load(std::memory_order_relaxed)) {
        auto pk = std::make_shared<network::protocol::MovePlayerPacket>();
        pk->eid = runtimeId();
        pk->x = (float)pos_.x;
        pk->y = (float)(pos_.y + kEyeHeight); // Eye position.
        pk->z = (float)pos_.z;
        pk->yaw = yaw_;
        pk->bodyYaw = yaw_;
        pk->pitch = pitch_;
        pk->mode = network::protocol::MovePlayerPacket::MODE_RESET;
        pk->onGround = onGround();
        sendPacket(pk);
    }
}
void Player::setGamemode(int gm) {
    int new_gm = gm & 0x03;
    // A no-op switch fires nothing and skips every side effect — callers
    // that refresh packets unconditionally keep doing their own work.
    if (new_gm == cfg_.gamemode)
        return;
    // Plugins may hold the previous mode; cancelling changes nothing.
    auto ev = event::EventManager::get().fire<event::player::PlayerGamemodeChangeEvent>(
        this, cfg_.gamemode, new_gm);
    if (ev.isCancelled())
        return;
    bool was_creative = (cfg_.gamemode & 1) != 0;
    bool is_creative = (new_gm & 1) != 0;
    cfg_.gamemode = new_gm;
    // Cancel fall damage when switching between creative and survival.
    if (was_creative != is_creative)
        fall_distance_ = 0.0f;
    // Refresh the creative catalog when needed.
    if (was_creative != is_creative || new_gm == 3) {
        sendCreativeInventory();
    }
    // Resync inventory to prevent stale client slots after mode changes.
    // Avoid sending inventory packets before the login handshake completes.
    if (spawned_.load(std::memory_order_relaxed)) {
        sendInventory();
    }
}

// Save player NBT and inventory data.
void Player::saveData(bool async) {
    if (!srv_ || cfg_.username.empty())
        return;
    if (!named_tag_) {
        // Create an NBT root if none exists.
        named_tag_ = adoptNbt(new cursestone::nbt::CompoundTag());
    }
    cursestone::nbt::Tag* root = named_tag_.get();
    if (!root)
        return;

    // Save position, rotation, health, and hunger.
    cursestone::nbt::set_double(root, "PosX", pos_.x);
    cursestone::nbt::set_double(root, "PosY", pos_.y);
    cursestone::nbt::set_double(root, "PosZ", pos_.z);
    cursestone::nbt::set_float(root, "Yaw", yaw_);
    cursestone::nbt::set_float(root, "Pitch", pitch_);
    // legacy-era layout keys. Pos/Motion are double lists and Rotation a
    // float list; the scalar PosX/Yaw keys above stay so files remain
    // readable by the previous server builds.
    cursestone::nbt::Tag* pos = new cursestone::nbt::ListTag("Pos", cursestone::nbt::TAG_DOUBLE);
    cursestone::nbt::append(pos, new cursestone::nbt::DoubleTag(pos_.x));
    cursestone::nbt::append(pos, new cursestone::nbt::DoubleTag(pos_.y));
    cursestone::nbt::append(pos, new cursestone::nbt::DoubleTag(pos_.z));
    cursestone::nbt::set(root, "Pos", pos);
    cursestone::nbt::Tag* motion = new cursestone::nbt::ListTag("Motion", cursestone::nbt::TAG_DOUBLE);
    cursestone::nbt::append(motion, new cursestone::nbt::DoubleTag(vel_est_x_));
    cursestone::nbt::append(motion, new cursestone::nbt::DoubleTag(vel_est_y_));
    cursestone::nbt::append(motion, new cursestone::nbt::DoubleTag(vel_est_z_));
    cursestone::nbt::set(root, "Motion", motion);
    cursestone::nbt::Tag* rot = new cursestone::nbt::ListTag("Rotation", cursestone::nbt::TAG_FLOAT);
    cursestone::nbt::append(rot, new cursestone::nbt::FloatTag(yaw_));
    cursestone::nbt::append(rot, new cursestone::nbt::FloatTag(pitch_));
    cursestone::nbt::set(root, "Rotation", rot);
    cursestone::nbt::set_float(root, "FallDistance", fall_distance_);
    cursestone::nbt::set_short(root, "Fire",
                               (int16_t)(fire_ticks_ > 32767 ? 32767 : fire_ticks_));
    cursestone::nbt::set_byte(root, "OnGround", on_ground_fall_check_ ? 1 : 0);
    // Players are never granted invulnerability on this server, so the
    // byte the era reference writes always carries 0.
    cursestone::nbt::set_byte(root, "Invulnerable", 0);
    cursestone::nbt::set_int(root, "playerGameType", cfg_.gamemode);
    cursestone::nbt::set_short(root, "Health", (int16_t)health());
    cursestone::nbt::set_short(root, "MaxHealth", (int16_t)maxHealth());
    cursestone::nbt::set_short(root, "Hunger", (int16_t)foodLevel());
    cursestone::nbt::set_float(root, "FoodSaturation", food_saturation_);
    cursestone::nbt::set_float(root, "FoodExhaustion", food_exhaustion_);
    // Active potion effects (vanilla ActiveEffects list).
    utils::TagGuard fx_list(new cursestone::nbt::ListTag("ActiveEffects", cursestone::nbt::TAG_COMPOUND));
    if (fx_list) {
        for (const auto& e : effects()) {
            utils::TagGuard entry(new cursestone::nbt::CompoundTag(""));
            if (!entry)
                continue;
            cursestone::nbt::set_byte(entry.get(), "Id", (int8_t)e->id());
            cursestone::nbt::set_byte(entry.get(), "Amplifier", (int8_t)e->amplifier());
            cursestone::nbt::set_int(entry.get(), "Duration", e->duration());
            // Ambient and ShowParticles have no per-effect state on this
            // server; effects always render particles.
            cursestone::nbt::set_byte(entry.get(), "Ambient", 0);
            cursestone::nbt::set_byte(entry.get(), "ShowParticles", 1);
            if (cursestone::nbt::append(fx_list.get(), entry.get()))
                entry.release();
        }
    }
    if (cursestone::nbt::set(root, "ActiveEffects", fx_list.get()))
        fx_list.release();
    cursestone::nbt::set_short(root, "Air", (int16_t)air_ticks_);
    // Experience (same keys as the reference Human::saveNBT; XpTotal adds
    // the lifetime points counter the 0.15.10 server keeps at Player+0xd18).
    cursestone::nbt::set_int(root, "XpLevel", xp_level_);
    cursestone::nbt::set_float(root, "XpP", xp_progress_);
    cursestone::nbt::set_int(root, "XpTotal", xp_total_);
    // legacy-era experience keys: the lifetime total and the level.
    cursestone::nbt::set_long(root, "Experience", xp_total_);
    cursestone::nbt::set_long(root, "ExpLevel", xp_level_);
    cursestone::nbt::set_long(root, "RuntimeId", runtimeId());
    cursestone::nbt::set_long(root, "lastPlayed", (int64_t)mcp_utils_time_ms());

    // Save the player's personal spawn point if set.
    if (has_spawn_override_) {
        cursestone::nbt::set_int(root, "SpawnX", spawn_x_);
        cursestone::nbt::set_int(root, "SpawnY", spawn_y_);
        cursestone::nbt::set_int(root, "SpawnZ", spawn_z_);
        if (getWorld())
            cursestone::nbt::set_string(root, "SpawnLevel", getWorld()->name().c_str());
    }
    if (getWorld())
        cursestone::nbt::set_string(root, "Level", getWorld()->name().c_str());
    // Skin pair, written only when the client actually delivered one —
    // the same condition the era reference uses for its Skin compound.
    if (!cfg_.skin_data.empty()) {
        cursestone::nbt::Tag* skin = new cursestone::nbt::CompoundTag("Skin");
        // Skin blobs are binary RGBA that usually start on a transparent
        // pixel, so the value goes in through the length-based StringTag
        // constructor: the const char* path stops at the first 0x00 byte.
        utils::TagGuard skin_data(new cursestone::nbt::StringTag(
            cfg_.skin_data.data(), cfg_.skin_data.size()));
        if (cursestone::nbt::set(skin, "Data", skin_data.get()))
            skin_data.release();
        cursestone::nbt::set_string(skin, "Name", cfg_.skin_id.c_str());
        cursestone::nbt::set(root, "Skin", skin);
    }

    // Save the inventory in the legacy layout: nine hotbar entries
    // (slots 0-8) carrying the TrueSlot link, the whole main inventory at
    // slots 9-44, and armor at slots 100-103. Files written this way load
    // in legacy-era servers unchanged.
    utils::TagGuard inv_list(new cursestone::nbt::ListTag("Inventory", cursestone::nbt::TAG_COMPOUND));
    if (inv_list && inv_) {
        for (int hotbar = 0; hotbar < inventory::PLAYER_INV_HOTBAR_SIZE; ++hotbar) {
            auto it = inv_->getItem(hotbar);
            utils::TagGuard entry(new cursestone::nbt::CompoundTag(""));
            if (!entry)
                continue;
            cursestone::nbt::set_byte(entry.get(), "Slot", (int8_t)hotbar);
            if (it.isEmpty()) {
                // Empty hotbar link in the legacy empty-entry shape.
                cursestone::nbt::set_byte(entry.get(), "TrueSlot", -1);
                cursestone::nbt::set_short(entry.get(), "id", 0);
                cursestone::nbt::set_byte(entry.get(), "Count", 0);
                cursestone::nbt::set_short(entry.get(), "Damage", 0);
            } else {
                // Hotbar slot i IS inventory slot i on this server, so the
                // link always points back at its own slot.
                cursestone::nbt::set_byte(entry.get(), "TrueSlot", (int8_t)hotbar);
                item::itemStackToNbt(it, entry.get());
            }
            if (cursestone::nbt::append(inv_list.get(), entry.get()))
                entry.release();
        }
        for (int slot = 0; slot < inventory::PlayerInventory::ARMOR_OFFSET; ++slot) {
            auto it = inv_->getItem(slot);
            utils::TagGuard entry(new cursestone::nbt::CompoundTag(""));
            if (!entry)
                continue;
            cursestone::nbt::set_byte(entry.get(), "Slot", (int8_t)(9 + slot));
            // Serialize item data, including enchantments.
            item::itemStackToNbt(it, entry.get());
            if (cursestone::nbt::append(inv_list.get(), entry.get()))
                entry.release();
        }
        for (int slot = inventory::PlayerInventory::ARMOR_OFFSET;
             slot < inventory::PlayerInventory::ARMOR_OFFSET + 4; ++slot) {
            auto it = inv_->getItem(slot);
            if (it.isEmpty())
                continue;
            utils::TagGuard entry(new cursestone::nbt::CompoundTag(""));
            if (!entry)
                continue;
            cursestone::nbt::set_byte(entry.get(), "Slot",
                                      (int8_t)(100 + slot -
                                               inventory::PlayerInventory::ARMOR_OFFSET));
            item::itemStackToNbt(it, entry.get());
            if (cursestone::nbt::append(inv_list.get(), entry.get()))
                entry.release();
        }
        cursestone::nbt::set_int(root, "SelectedItemSlot", inv_->heldSlot());
    }
    if (cursestone::nbt::set(root, "Inventory", inv_list.get()))
        inv_list.release();

    srv_->saveOfflinePlayerData(cfg_.username, named_tag_, async);
    if (srv_->debugMode()) {
        utils::MainLogger::get().info("[SAVE] Player " + cfg_.username + " data saved.");
    }
}

// Return the player's personal spawn or the world spawn.
math::Vector3 Player::getSpawn() const {
    // Prefer the last bed spawn when available.
    if (has_spawn_override_) {
        return math::Vector3{(double)spawn_x_, (double)spawn_y_, (double)spawn_z_};
    }
    if (getWorld())
        return getWorld()->spawn();
    return math::Vector3{0, 64, 0};
}

// Find a safe position at the server spawn.
math::Vector3 Player::getServerSpawnSafe() const {
    math::Vector3 sp = getSpawn();
    auto* lvl = getWorld();
    if (!lvl)
        return sp;
    int32_t bx = (int32_t)std::floor(sp.x);
    int32_t bz = (int32_t)std::floor(sp.z);
    auto& chunks = lvl->chunks();
    // Load the spawn chunk if necessary.
    mcp_chunk_t* c = chunks.getChunk(bx >> 4, bz >> 4);
    if (c) {
        for (int y = 127; y > 0; --y) {
            uint8_t id = mcp_chunk_get_block_id(c, bx & 15, y, bz & 15);
            if (id == 0)
                continue; // Air.
            if (id == block::LEAVES || id == block::LEAVES_2)
                continue; // Leaves.
            // Find the first block with space above it.
            uint8_t above = mcp_chunk_get_block_id(c, bx & 15, y + 1, bz & 15);
            if (above == 0 || above == block::WATER || above == block::FLOWING_WATER) {
                sp.y = (double)y + 1.0;
                return sp;
            }
            // Continue searching below obstructed blocks.
        }
    }
    if (sp.y < 1.0)
        sp.y = 64.0; // Default fallback height.
    return sp;
}

} // namespace cursestone