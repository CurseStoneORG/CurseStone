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
// RakLibInterface.cpp — C++ bridge: RakLib C ↔ Server
//
// RakLib runs on its OWN THREAD. Two FIFO queues bridge it to the
// main thread. This prevents chunk generation from blocking
// keepalive processing.
#include "RakLibInterface.h"
#include "Network.h"
#include "../CurseStone.h"
#include "raklib/RakLib.h"
#include "../Server.h"
#include "../utils/ThreadPort.h"
#include "../utils/Utils.h"
#include "../utils/MainLogger.hpp"

#include <sstream>
#include <cstring>
#include <iostream>
#include <cstdio>
#include <string>
#include <chrono>

namespace cursestone {
namespace network {

// parse_ipv4_dotted — strict dotted-quad parser, no locale, no allocations.
// Replaces the per-drain-loop sscanf("%hhu.%hhu.%hhu.%hhu") on the packet
// path: format-string interpretation per datagram was the most expensive
// line in the outbound drain for a job four comparisons can do.
static bool parse_ipv4_dotted(const std::string& s, uint8_t out[4]) {
    const char* p = s.c_str();
    for (int octet = 0; octet < 4; ++octet) {
        if (*p < '0' || *p > '9')
            return false;
        int v = 0, digits = 0;
        while (*p >= '0' && *p <= '9' && digits < 3) {
            v = v * 10 + (*p - '0');
            ++p;
            ++digits;
        }
        if (digits == 0 || v > 255)
            return false;
        out[octet] = (uint8_t)v;
        if (octet < 3) {
            if (*p != '.')
                return false;
            ++p;
        }
    }
    return *p == '\0';
}

// ============================================================================
// Constructor / Destructor
// ============================================================================
RakLibInterface::RakLibInterface(Server* server) : server_(server) {
    serverId_ = static_cast<int64_t>(mcp_utils_time_ms()) ^
                static_cast<int64_t>(reinterpret_cast<uintptr_t>(this));
    instance_.impl = this;
    instance_.on_open_session = &RakLibInterface::c_onOpen;
    instance_.on_close_session = &RakLibInterface::c_onClose;
    instance_.on_packet_receive = &RakLibInterface::c_onPacket;
    instance_.on_raw_packet = &RakLibInterface::c_onRaw;
    instance_.on_tick = &RakLibInterface::c_onTick;
    instance_.on_ping_update = &RakLibInterface::c_onPing;
    instance_.on_link_congestion = &RakLibInterface::c_onLinkCongestion;
    instance_.on_ordered_drops = &RakLibInterface::c_onOrderedDrops;
}

RakLibInterface::~RakLibInterface() {
    shutdown();
}

// ============================================================================
// start() — init RakLib + spawn the worker thread
// ============================================================================
void RakLibInterface::start() {
    if (running_.load())
        return;

    std::string host_str = "0.0.0.0";
    uint16_t port = 19132;
    std::string motd_str = "CurseStone";
    int max_players = 20;
    int online = 0;
    if (server_) {
        host_str = server_->ip();
        port = server_->port();
        motd_str = server_->getMotd();
        max_players = server_->maxPlayers();
        online = (int)server_->playersSnapshot().size();
    }
    // FIX ("stuck on Sincronizando paquetes" on a hosted Linux box): 1492
    // only fits a path whose MTU is the full 1500 of plain Ethernet. A
    // VPS/VM/container/WSL2/tunnel typically has 1400 (VXLAN/overlay),
    // 1392 (some cloud fabrics) or 1350 (WSL2) — and the datagrams are
    // sent with the don't-fragment bit, so they are dropped, not split.
    // 1400 is the IPv6 minimum MTU and the conservative value RakNet
    // itself falls back to; it costs one extra datagram per ~20 fragments
    // (an 83KB chunk goes 57 -> 60 fragments) and works on every path.
    // This value is the max IP PACKET size; Session.c subtracts the IPv4
    // and UDP headers before sizing any payload.
    const uint16_t mtu = 1400;

    mcp_raklib_server_init(&raklib_, serverId_, mtu, &instance_);

    // Traffic pacing (cursestone.yml traffic.* keys via Server::loadConfig):
    // applied after init (which memsets the manager) and before bind — the
    // recv loop reads the copy without synchronization from here on. With
    // pacing: false in the config the limits arrive disabled and the whole
    // gate is skipped in the recv loop.
    if (server_) {
        const Server::TrafficLimits& tl = server_->trafficLimits();
        mcp_traffic_limits_t lim;
        memset(&lim, 0, sizeof(lim));
        lim.enabled = tl.pacing;
        lim.max_packets_per_tick = tl.max_packets_per_tick;
        lim.max_pings_per_sec = tl.max_pings_per_sec;
        lim.max_handshakes_per_sec = tl.max_handshakes_per_sec;
        lim.max_new_sessions_per_sec = tl.max_new_sessions_per_sec;
        lim.max_sessions_per_ip = tl.max_sessions_per_ip;
        lim.strikes_before_pacing = tl.strikes_before_pacing;
        lim.hold_ms = tl.pacing_hold_ms;
        lim.hold_max_ms = tl.pacing_hold_max_ms;
        lim.expire_ms = tl.pacing_expire_ms;
        mcp_rak_session_manager_apply_limits(&raklib_.manager, &lim);
    }

    char motd[512];
    // MCPE 1.1.x server list entry: name, protocol, version, players, max,
    // server GUID, software, gamemode — the version field stays empty the
    // way the 1.1 era servers emit it.
    const int gamemode = server_ ? server_->gamemode() : 0;
    const char* gm = gamemode == 1
                         ? "Creative"
                         : gamemode == 2 ? "Adventure" : gamemode == 3 ? "Spectator" : "Survival";
    snprintf(motd, sizeof(motd), "MCPE;%s;%d;;%d;%d;%lld;%s;%s;", motd_str.c_str(), MCPE_PROTOCOL,
             online, max_players, (long long)serverId_, CURSESTONE_NAME, gm);
    mcp_rak_session_manager_set_name(&raklib_.manager, motd);

    if (mcp_raklib_server_start(&raklib_, host_str.c_str(), port) != 0) {
        // The bind failure surfaces as a fatal Diagnostic Engine block from
        // Server::openNetwork; keep a plain trace for the log file here.
        utils::MainLogger::get().debug(std::string("[RakLib] Failed to bind ") + host_str + ":" +
                                       std::to_string(port));
        return;
    }
    running_.store(true);
    stop_flag_.store(false);

    // Spawn the RakLib worker thread — runs at ~100Hz (10ms sleep)
    raklib_thread_ = std::thread([this]() {
        mcp_set_thread_name("CS-RakLib");
        this->raklibThreadLoop();
    });

    utils::MainLogger::get().debug(std::string("[RakLib] Listening on ") + host_str + ":" +
                                   std::to_string(port) + " (Protocol " +
                                   std::to_string(MCPE_PROTOCOL) + " / MCPE " +
                                   MCPE_MINECRAFT_VERSION + ") [separate thread]");
    utils::MainLogger::get().debug(std::string("[RakLib] MOTD: ") + motd);
}

// ============================================================================
// shutdown() — stop thread + cleanup
// ============================================================================
void RakLibInterface::shutdown() {
    if (!running_.load())
        return;
    // Fix #2: set stop_flag FIRST, then running_=false. This prevents
    // the RakLib thread from entering another tick cycle between the
    // two stores.
    stop_flag_.store(true);
    running_.store(false);

    // Wait for the RakLib thread to exit
    if (raklib_thread_.joinable()) {
        raklib_thread_.join();
    }

    mcp_raklib_server_stop(&raklib_);
}

// ============================================================================
// raklibThreadLoop() — runs on the RakLib worker thread
// ============================================================================
void RakLibInterface::raklibThreadLoop() {
    // FIX #4 (quantified per audit priority 7 — not an arbitrary number):
    // MTU is 1400 bytes (see the comment on the `mtu` constant below),
    // giving ~1360 usable bytes per fragment after the IPv4 + UDP +
    // RakNet datagram + encapsulation header overhead.
    // A serialized 0.15-format chunk (16 sections of block+data+skylight+
    // blocklight) is roughly 80-90KB raw; after the zlib compression this
    // codebase applies to every BatchPacket, NOTE this is an ESTIMATE, not
    // a measurement taken from an actual running server — real compressed
    // size varies widely with terrain repetition, anywhere from a few KB
    // (flat/repetitive terrain) up to 20-40KB (varied terrain, less
    // compressible). Call it roughly 2-30 fragments per chunk depending
    // on terrain. At the server's actual chunk-streaming rate of 1
    // chunk/tick (confirmed directly in Player.cpp — MAX_CHUNKS_PER_TICK
    // = 1; an earlier comment elsewhere in this codebase claiming 4/tick
    // does not match what the code currently does) and 20 TPS, that's
    // roughly 40-600 chunk-fragment datagrams/second in the estimated
    // range — well under what 64 sends/loop-iteration (at ~100Hz, since
    // this loop sleeps 10ms) can drain: 64 * 100 = 6400 sends/second
    // capacity leaves comfortable headroom even at the high end of the
    // estimate, while still capping how long any single loop iteration
    // can spend sending before yielding back to ACK/NACK/retransmit
    // processing — the actual failure mode this guards against.
    static constexpr size_t MAX_SENDS_PER_LOOP = 64;

    // --- Core debug: this loop is the heart of every player's connection,
    // so when two players are online and things go wrong we need to see
    // the loop's own health live, not 30 seconds later in a disconnect
    // dump. Three probes, all rate-limited to one line every 5s:
    //   * a tick that overruns badly (the thread is not keeping up, so
    //     datagrams pile up in the kernel and other players' packets get
    //     dropped -> they "stop responding" for no visible reason),
    //   * the outbound queue growing (the main thread is producing faster
    //     than RakLib can send — usually one client that cannot keep up),
    //   * how long the drain itself takes.
    uint64_t last_probe_ms = 0;
    constexpr uint64_t kProbeIntervalMs = 5000;
    constexpr uint64_t kSlowTickMs = 50;

    // Recv-cadence state: how many consecutive sweeps found the socket dry.
    // Three modes:
    //   * IDLE (dry sweeps) — 1 ms confirms twice, then the classic 10 ms
    //     cadence; an idle server burns nothing.
    //   * LIGHT traffic (a few datagrams per sweep — normal play, chunk
    //     streams) — the classic 1 ms pause. Spinning here would pin a core
    //     for as long as the stream lasts and on a small box that steals
    //     scheduling from the main thread: chunk eviction timing shifted
    //     enough to move a regression check's expectations. A 1 ms pause
    //     queues at most a few datagrams — nothing near the kernel buffer's
    //     ~300-datagram ceiling.
    //   * FLOOD (>= kBusySweep datagrams in one sweep) — re-poll with NO
    //     pause. With the kernel receive buffer capped near ~300 datagrams
    //     (rmem_max on unprivileged hosts), a pause long enough to queue
    //     more than that makes the kernel drop NEW arrivals — the honest
    //     player's included. Sweeps cost ~10-20 us for ~330 datagrams, so
    //     spinning on recv keeps the queue permanently near-empty at a
    //     fraction of a core and returns to the 1 ms cadence the moment
    //     the flood stops.
    int idle_sweeps = 0;
    constexpr uint32_t kBusySweep = 256;

    while (!stop_flag_.load(std::memory_order_relaxed)) {
        const auto tick_start = std::chrono::steady_clock::now();

        // 1. Drain up to MAX_SENDS_PER_LOOP outbound actions (main → RakLib)
        size_t queueDepth = 0, drainedTotal = 0;
        {
            std::lock_guard<std::mutex> lk(outbound_mtx_);
            queueDepth = outbound_queue_.size();
            size_t drained = 0;
            while (!outbound_queue_.empty() && drained < MAX_SENDS_PER_LOOP) {
                auto& action = outbound_queue_.front();
                {
                    // Endpoint bytes arrive pre-parsed (enqueue time) — the
                    // drain loop is now a straight dispatch on the action.
                    const uint8_t* ipBytes = action.ip_bytes;
                    if (action.type == RakLibActionType::SEND_PACKET) {
                        // WireStream → RakNet reliability + ordering channel.
                        // Three channels, three independent delivery streams:
                        //
                        //   - LoginOrdered → RELIABLE_ORDERED on channel 0.
                        //     The login/spawn handshake (PlayStatus →
                        //     StartGame → SetTime → SetSpawnPosition →
                        //     SetDifficulty → SetHealth): the client does not
                        //     tolerate those arriving reordered, and the
                        //     sequence is short enough that a lost one and
                        //     its retransmit-then-unblock is never observed.
                        //
                        //   - ChunkOrdered → RELIABLE_ORDERED on channel 2.
                        //     FullChunkDataPacket plus the BlockEntityData
                        //     of its tiles. The 0.15 client rebuilds a chunk
                        //     when the payload arrives and destroys the
                        //     block actors it held for it, so tile NBT that
                        //     overtakes its chunk binds an actor the next
                        //     datagram wipes — the chest renders invisible
                        //     and cannot open. Plain RELIABLE never
                        //     prevented that: real networks reorder UDP
                        //     datagrams, and a chunk spans 2-30 of them.
                        //     One ordered channel makes tile-after-chunk a
                        //     wire guarantee.
                        //
                        //   - Unordered → RELIABLE on channel 1. Movement,
                        //     entity updates, everything order-agnostic —
                        //     never blocked by either ordered stream.
                        //
                        // RakNet supports 32 independent ordering channels
                        // precisely so unrelated traffic doesn't have to
                        // share one queue.
                        uint8_t reliability;
                        uint8_t order_channel;
                        switch (action.stream) {
                        case WireStream::LoginOrdered:
                            reliability = MCP_RELIABILITY_RELIABLE_ORDERED;
                            order_channel = 0;
                            break;
                        case WireStream::ChunkOrdered:
                            reliability = MCP_RELIABILITY_RELIABLE_ORDERED;
                            order_channel = 2;
                            break;
                        default:
                            reliability = MCP_RELIABILITY_RELIABLE;
                            order_channel = 1;
                            break;
                        }
                        mcp_rak_session_manager_send_encapsulated(
                            &raklib_.manager, ipBytes, action.port, action.data.data(),
                            action.data.size(), reliability, order_channel);
                    } else if (action.type == RakLibActionType::CLOSE_SESSION) {
                        mcp_server_handler_close_session(&raklib_.handler, ipBytes, action.port);
                    }
                }
                outbound_queue_.pop();
                ++drained;
            }
            drainedTotal = drained;
        }

        // 2. Check for MOTD update
        if (motd_changed_.load(std::memory_order_relaxed)) {
            std::lock_guard<std::mutex> lk(motd_mtx_);
            mcp_rak_session_manager_set_name(&raklib_.manager, pending_motd_.c_str());
            pending_motd_.clear();
            motd_changed_.store(false, std::memory_order_relaxed);
        }

        // 3. Tick RakLib — this processes UDP recv/send, keepalives,
        //    ACK/NACK, retransmit, timeout sweep. All on THIS thread.
        //    Running this every loop iteration — even mid-burst, after
        //    only a partial drain of outbound_queue_ — is exactly the
        //    point of the cap above.
        mcp_raklib_server_tick(&raklib_);

        // 5. Core health probe (see the comment above the loop).
        const uint64_t now_ms = mcp_utils_time_ms();
        if (now_ms - last_probe_ms >= kProbeIntervalMs) {
            const auto tick_ms = (uint64_t)std::chrono::duration_cast<std::chrono::milliseconds>(
                                     std::chrono::steady_clock::now() - tick_start)
                                     .count();
            if (tick_ms >= kSlowTickMs || queueDepth >= MAX_SENDS_PER_LOOP) {
                char buf[256];
                snprintf(buf, sizeof buf,
                         "[RakLib][debug] tick=%llums outbound_queue=%zu "
                         "drained=%zu peak=%zu — %s",
                         (unsigned long long)tick_ms, queueDepth, drainedTotal,
                         outbound_queue_peak_.load(std::memory_order_relaxed),
                         queueDepth >= MAX_SENDS_PER_LOOP
                             ? "main thread is producing faster than RakLib sends"
                             : "network thread is behind, datagrams may be dropped");
                utils::MainLogger::get().warn(buf);
                last_probe_ms = now_ms;
            }
        }

        // 4. Cadence: see the idle_sweeps/kBusySweep note above. The
        //    outbound backlog rule (queue left work behind) keeps its
        //    1 ms burst pause from before this file's flood work.
        const auto tick_end = std::chrono::steady_clock::now();
        raklib_.manager.diag_tick_us =
            (uint32_t)std::chrono::duration_cast<std::chrono::microseconds>(tick_end - tick_start)
                .count();
        uint32_t drained = raklib_.manager.last_drain_count;
        int pause_ms;
        if (queueDepth >= MAX_SENDS_PER_LOOP)
            pause_ms = 1; // outbound backlog: existing burst rule
        else if (drained >= kBusySweep) {
            pause_ms = 0; // flood: re-poll immediately, queue stays empty
            idle_sweeps = 0;
        } else if (drained > 0) {
            pause_ms = 1; // light traffic: classic burst cadence
            idle_sweeps = 0;
        } else if (++idle_sweeps < 3)
            pause_ms = 1; // momentarily dry: confirm idle quickly
        else
            pause_ms = 10; // idle: full cadence
        const auto pause_start = std::chrono::steady_clock::now();
        if (pause_ms == 0) {
            raklib_.manager.diag_pause_us = 0;
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(pause_ms));
            raklib_.manager.diag_pause_us =
                (uint32_t)std::chrono::duration_cast<std::chrono::microseconds>(
                    std::chrono::steady_clock::now() - pause_start)
                    .count();
        }
    }
}

// ============================================================================
// tick() — called by Network::tick() on the MAIN thread
// Drains the inbound queue (RakLib → main)
// ============================================================================
void RakLibInterface::tick() {
    drainEvents();
}

size_t RakLibInterface::drainEvents() {
    size_t count = 0;
    // Process all pending events from RakLib
    while (true) {
        RakLibEvent event;
        {
            std::lock_guard<std::mutex> lk(inbound_mtx_);
            if (inbound_queue_.empty())
                break;
            event = std::move(inbound_queue_.front());
            inbound_queue_.pop();
        }
        count++;

        switch (event.type) {
        case RakLibEventType::SESSION_OPEN: {
            // Session churn is not admin-visible in the normal log; the
            // login line ("Player X logged in...") is the user-facing event.
            // Debug mode keeps the RakLib-level trace.
            utils::MainLogger::get().debug("[RakLib] Session opened: " + event.ip + ":" +
                                           std::to_string(event.port) +
                                           " (clientId=" + std::to_string(event.clientId) + ")");
            if (server_ && server_->getNetwork()) {
                server_->getNetwork()->onSessionOpen(event.ip, event.port, event.clientId);
            }
            break;
        }
        case RakLibEventType::SESSION_CLOSE: {
            utils::MainLogger::get().debug("[RakLib] Session closed: " + event.ip + ":" +
                                           std::to_string(event.port) + " (" + event.reason + ")");
            if (server_ && server_->getNetwork()) {
                server_->getNetwork()->onSessionClose(event.ip, event.port, event.reason);
            }
            break;
        }
        case RakLibEventType::PACKET_RECEIVED: {
            if (server_ && server_->getNetwork()) {
                server_->getNetwork()->processIncoming(event.ip, event.port, event.data.data(),
                                                       event.data.size());
            }
            break;
        }
        }
    }
    return count;
}

// ============================================================================
// setServerName() — enqueue MOTD update for RakLib thread
// ============================================================================
void RakLibInterface::setServerName(const std::string& motd) {
    if (!running_.load())
        return;
    {
        std::lock_guard<std::mutex> lk(motd_mtx_);
        pending_motd_ = motd;
    }
    motd_changed_.store(true, std::memory_order_relaxed);
}

// ============================================================================
// sendRawPacket() — enqueue to outbound queue (main → RakLib)
// ============================================================================
void RakLibInterface::sendRawPacket(const std::string& ip, uint16_t port,
                                    std::vector<uint8_t> data, WireStream stream) {
    if (!running_.load())
        return;
    RakLibAction action;
    action.type = RakLibActionType::SEND_PACKET;
    if (!parse_ipv4_dotted(ip, action.ip_bytes))
        return; // malformed endpoint — same outcome as the old per-drain
                // sscanf failure, just detected before it ever queues
    action.port = port;
    action.data = std::move(data); // payload moves, zero heap copy
    action.stream = stream;
    {
        std::lock_guard<std::mutex> lk(outbound_mtx_);
        outbound_queue_.push(std::move(action));
        size_t sz = outbound_queue_.size();
        size_t prev = outbound_queue_peak_.load(std::memory_order_relaxed);
        if (sz > prev)
            outbound_queue_peak_.store(sz, std::memory_order_relaxed);
    }
}

// ============================================================================
// closeSession() — enqueue close to outbound queue (main → RakLib)
// ============================================================================
void RakLibInterface::closeSession(const std::string& ip, uint16_t port,
                                   const std::string& reason) {
    (void)reason;
    if (!running_.load())
        return;
    RakLibAction action;
    action.type = RakLibActionType::CLOSE_SESSION;
    if (!parse_ipv4_dotted(ip, action.ip_bytes))
        return; // malformed endpoint — nothing to close
    action.port = port;
    {
        std::lock_guard<std::mutex> lk(outbound_mtx_);
        outbound_queue_.push(std::move(action));
        size_t sz = outbound_queue_.size();
        size_t prev = outbound_queue_peak_.load(std::memory_order_relaxed);
        if (sz > prev)
            outbound_queue_peak_.store(sz, std::memory_order_relaxed);
    }
}

// ============================================================================
// C++ event handlers — called from RAKLIB THREAD, enqueue to inbound
// ============================================================================
void RakLibInterface::onOpenSession(const std::string& ip, uint16_t port, int64_t clientId) {
    RakLibEvent event;
    event.type = RakLibEventType::SESSION_OPEN;
    event.ip = ip;
    event.port = port;
    event.clientId = clientId;
    {
        std::lock_guard<std::mutex> lk(inbound_mtx_);
        inbound_queue_.push(std::move(event));
    }
}

void RakLibInterface::onCloseSession(const std::string& ip, uint16_t port,
                                     const std::string& reason) {
    // The session is gone: drop its published RTT and link-congestion
    // state so a future player on the same endpoint never inherits the
    // previous session's values. The congestion flag must go with the
    // ping: a replacement session starts uncongested and therefore never
    // fires the congestion-change callback that would clear a stale
    // flag, so a player who leaves on a congested link would otherwise
    // starve the endpoint's next session of chunks indefinitely. The
    // ordered-drop counter goes too — a fresh session restarts loss
    // accounting from zero, and the player layer keys its recovery
    // tracking on the endpoint.
    {
        std::lock_guard<std::mutex> lk(ping_mtx_);
        const std::string key = ip + ":" + std::to_string(port);
        ping_by_endpoint_.erase(key);
        congested_by_endpoint_.erase(key);
        ordered_drops_by_endpoint_.erase(key);
    }
    RakLibEvent event;
    event.type = RakLibEventType::SESSION_CLOSE;
    event.ip = ip;
    event.port = port;
    event.reason = reason;
    {
        std::lock_guard<std::mutex> lk(inbound_mtx_);
        inbound_queue_.push(std::move(event));
    }
}

void RakLibInterface::onPacketReceive(const std::string& ip, uint16_t port, const uint8_t* data,
                                      size_t len) {
    RakLibEvent event;
    event.type = RakLibEventType::PACKET_RECEIVED;
    event.ip = ip;
    event.port = port;
    event.data.assign(data, data + len);
    {
        std::lock_guard<std::mutex> lk(inbound_mtx_);
        inbound_queue_.push(std::move(event));
    }
}

void RakLibInterface::onRawPacket(const std::string& ip, uint16_t port, const uint8_t* data,
                                  size_t len) {
    (void)ip;
    (void)port;
    (void)data;
    (void)len;
}

void RakLibInterface::onTick() {
    // No-op — the RakLib thread handles its own ticking.
}

// ============================================================================
// Static C shims
// ============================================================================
void RakLibInterface::c_onOpen(void* impl, const char* ip, uint16_t port, int64_t cid) {
    static_cast<RakLibInterface*>(impl)->onOpenSession(ip, port, cid);
}
void RakLibInterface::c_onClose(void* impl, const char* ip, uint16_t port, const char* reason) {
    static_cast<RakLibInterface*>(impl)->onCloseSession(ip, port, reason ? reason : "");
}
void RakLibInterface::c_onPacket(void* impl, const char* ip, uint16_t port, const uint8_t* data,
                                 size_t len) {
    static_cast<RakLibInterface*>(impl)->onPacketReceive(ip, port, data, len);
}
void RakLibInterface::c_onRaw(void* impl, const char* ip, uint16_t port, const uint8_t* data,
                              size_t len) {
    static_cast<RakLibInterface*>(impl)->onRawPacket(ip, port, data, len);
}
void RakLibInterface::c_onTick(void* impl) {
    static_cast<RakLibInterface*>(impl)->onTick();
}
void RakLibInterface::c_onPing(void* impl, const char* ip, uint16_t port, uint32_t rtt_ms) {
    static_cast<RakLibInterface*>(impl)->onPingUpdate(ip, port, rtt_ms);
}

void RakLibInterface::c_onLinkCongestion(void* impl, const char* ip, uint16_t port, bool congested) {
    static_cast<RakLibInterface*>(impl)->onLinkCongestion(ip, port, congested);
}

void RakLibInterface::c_onOrderedDrops(void* impl, const char* ip, uint16_t port,
                                       uint64_t dropped_total) {
    static_cast<RakLibInterface*>(impl)->onOrderedDrops(ip, port, dropped_total);
}

// RakLib thread side of the RTT handoff: the pong handler calls this on
// every keepalive answer (roughly one write per session every two
// seconds), so the mutex costs nothing measurable on either side.
void RakLibInterface::onPingUpdate(const std::string& ip, uint16_t port, uint32_t rtt_ms) {
    std::lock_guard<std::mutex> lk(ping_mtx_);
    ping_by_endpoint_[ip + ":" + std::to_string(port)] = rtt_ms;
}

// RakLib thread side of the congestion handoff: the tick sweep calls this
// only when a session's drain state CHANGES, so the map stays small and
// the mutex is uncontended.
void RakLibInterface::onLinkCongestion(const std::string& ip, uint16_t port, bool congested) {
    const std::string key = ip + ":" + std::to_string(port);
    std::lock_guard<std::mutex> lk(ping_mtx_);
    if (congested) {
        congested_by_endpoint_[key] = true;
    } else {
        congested_by_endpoint_.erase(key);
    }
}

bool RakLibInterface::isLinkCongested(const std::string& ip, uint16_t port) {
    std::lock_guard<std::mutex> lk(ping_mtx_);
    return congested_by_endpoint_.count(ip + ":" + std::to_string(port)) > 0;
}

// RakLib thread side of the ordered-loss handoff: the tick sweep calls
// this only when a session's drop count CHANGES, so the map stays small
// and the mutex is uncontended.
void RakLibInterface::onOrderedDrops(const std::string& ip, uint16_t port,
                                     uint64_t droppedTotal) {
    std::lock_guard<std::mutex> lk(ping_mtx_);
    ordered_drops_by_endpoint_[ip + ":" + std::to_string(port)] = droppedTotal;
}

// Main thread side: the player layer watches this to re-stream a view
// whose ordered payloads were dropped — the client never re-requests
// terrain on its own.
uint64_t RakLibInterface::orderedPayloadDrops(const std::string& ip, uint16_t port) {
    std::lock_guard<std::mutex> lk(ping_mtx_);
    auto it = ordered_drops_by_endpoint_.find(ip + ":" + std::to_string(port));
    return it == ordered_drops_by_endpoint_.end() ? 0 : it->second;
}

// Main thread side: plugins reach this through Player::getPing().
uint32_t RakLibInterface::sessionPing(const std::string& ip, uint16_t port) {
    std::lock_guard<std::mutex> lk(ping_mtx_);
    auto it = ping_by_endpoint_.find(ip + ":" + std::to_string(port));
    return it == ping_by_endpoint_.end() ? 0 : it->second;
}

} // namespace network
} // namespace cursestone
