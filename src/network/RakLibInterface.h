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
// RakLibInterface — C++ wrapper around the C raklib/RakLibServer.
//
// ARCHITECTURE: RakLib runs on its OWN THREAD (raklib_thread_) at
// ~100Hz (10ms sleep). It processes UDP recv/send, keepalives,
// ACKs/NACKs, retransmits and timeouts independently of the main
// tick loop.
//
// Two thread-safe FIFO queues bridge RakLib ↔ main thread:
//   inbound_queue_  (RakLib → main): received packets + session events
//   outbound_queue_ (main → RakLib): packets to send + session closes
//
// The main thread drains inbound_queue_ in Network::tick(), processes
// packets, then posts any responses to outbound_queue_. The RakLib
// thread drains outbound_queue_ before each mcp_raklib_server_tick().
//
// This mirrors the reference server's RakLibServer (which extends Thread) and
// communicates via ThreadSafeArray.
#pragma once
#include "cursestone/CsExport.h"

#include "AdvancedSourceInterface.h"
#include "raklib/RakLibServer.h"
#include "raklib/ServerInstance.h"
#include "raklib/SessionManager.h"
#include "../CurseStone.h"
#include <string>
#include <unordered_map>
#include <vector>
#include <thread>
#include <atomic>
#include <mutex>
#include <queue>
#include <condition_variable>

namespace cursestone {
class CS_API Server;

namespace network {

// Inbound event types (RakLib → main thread)
enum class RakLibEventType { SESSION_OPEN, SESSION_CLOSE, PACKET_RECEIVED };

struct CS_API RakLibEvent {
    RakLibEventType type;
    std::string ip;
    uint16_t port = 0;
    int64_t clientId = 0;
    std::string reason;
    std::vector<uint8_t> data;
};

// Outbound action types (main → RakLib)
enum class RakLibActionType { SEND_PACKET, CLOSE_SESSION };

struct CS_API RakLibAction {
    RakLibActionType type;
    // The dotted-quad endpoint is parsed ONCE on the main thread, at
    // enqueue time. The drain loop used to run sscanf() on a string
    // copy for every packet — pure waste on the chunk-stream path,
    // where the same endpoint is re-parsed dozens of times a tick.
    uint8_t ip_bytes[4] = {0, 0, 0, 0};
    uint16_t port = 0;
    std::vector<uint8_t> data;
    // Which ordering stream this send rides (see WireStream in
    // AdvancedSourceInterface.h for the reliability/channel table and
    // why tile NBT shares the chunk stream).
    WireStream stream = WireStream::Unordered;
};

class CS_API RakLibInterface : public AdvancedSourceInterface {
  public:
    explicit RakLibInterface(Server* server);
    ~RakLibInterface() override;

    std::string getName() const override {
        return "raklib";
    }
    void start() override;
    void shutdown() override;
    void tick() override; // Drains inbound_queue_ on main thread

    // AdvancedSourceInterface — these now enqueue to outbound_queue_. The
    // WireStream picks the RakNet reliability + ordering channel: login
    // handshake on channel 0, chunk stream (chunks + their tile NBT) on
    // channel 2, everything else unordered RELIABLE on channel 1. See the
    // WireStream doc in AdvancedSourceInterface.h.
    void sendRawPacket(const std::string& ip, uint16_t port, std::vector<uint8_t> data,
                       WireStream stream = WireStream::Unordered) override;
    void closeSession(const std::string& ip, uint16_t port, const std::string& reason) override;
    uint32_t sessionPing(const std::string& ip, uint16_t port) override;
    bool isLinkCongested(const std::string& ip, uint16_t port) override;
    uint64_t orderedPayloadDrops(const std::string& ip, uint16_t port) override;

    void setServerName(const std::string& motd);

    // C-to-C++ callbacks (called from RakLib thread)
    void onOpenSession(const std::string& ip, uint16_t port, int64_t clientId);
    void onCloseSession(const std::string& ip, uint16_t port, const std::string& reason);
    void onPacketReceive(const std::string& ip, uint16_t port, const uint8_t* data, size_t len);
    void onRawPacket(const std::string& ip, uint16_t port, const uint8_t* data, size_t len);
    void onTick();
    void onPingUpdate(const std::string& ip, uint16_t port, uint32_t rtt_ms);
    void onLinkCongestion(const std::string& ip, uint16_t port, bool congested);
    void onOrderedDrops(const std::string& ip, uint16_t port, uint64_t droppedTotal);

    int64_t getServerId() const {
        return serverId_;
    }
    bool isRunning() const {
        return running_;
    }

    // Drain pending events (called by Network::tick on main thread).
    // Returns the number of events processed.
    size_t drainEvents();

  private:
    static void c_onOpen(void* impl, const char* ip, uint16_t port, int64_t cid);
    static void c_onClose(void* impl, const char* ip, uint16_t port, const char* reason);
    static void c_onPacket(void* impl, const char* ip, uint16_t port, const uint8_t* data,
                           size_t len);
    static void c_onRaw(void* impl, const char* ip, uint16_t port, const uint8_t* data, size_t len);
    static void c_onTick(void* impl);
    static void c_onPing(void* impl, const char* ip, uint16_t port, uint32_t rtt_ms);
    static void c_onLinkCongestion(void* impl, const char* ip, uint16_t port, bool congested);
    static void c_onOrderedDrops(void* impl, const char* ip, uint16_t port,
                                 uint64_t dropped_total);

    // RakLib thread loop — runs at ~100Hz
    void raklibThreadLoop();

    Server* server_;
    mcp_raklib_server_t raklib_;
    mcp_server_instance_t instance_;
    int64_t serverId_ = 0;
    std::atomic<bool> running_{false};
    std::atomic<bool> stop_flag_{false};

    // RakLib worker thread
    std::thread raklib_thread_;

    // Inbound queue (RakLib → main): events to process on main thread
    std::queue<RakLibEvent> inbound_queue_;
    std::mutex inbound_mtx_;

    // Outbound queue (main → RakLib): packets to send / sessions to close
    std::queue<RakLibAction> outbound_queue_;
    std::mutex outbound_mtx_;
    // FIX (audit priority 12/13): peak observed outbound_queue_ size —
    // diagnostic only, read by getOutboundQueuePeak() so it can be
    // surfaced if this session's disconnect needs correlating with
    // outbound backlog. Updated under outbound_mtx_ alongside the queue
    // itself, so no separate synchronization is needed for it.
    std::atomic<size_t> outbound_queue_peak_{0};

  public:
    size_t getOutboundQueuePeak() const {
        return outbound_queue_peak_.load(std::memory_order_relaxed);
    }

  private:
    // Motd update flag (main → RakLib)
    std::mutex motd_mtx_;
    std::string pending_motd_;
    std::atomic<bool> motd_changed_{false};

    // Published keepalive RTTs keyed by "ip:port". The RakLib thread
    // writes on every pong (once per keepalive interval per session) and
    // erases on close; the main thread reads through sessionPing(). One
    // mutex is fine at that rate and keeps the handoff race-free.
    std::mutex ping_mtx_;
    std::unordered_map<std::string, uint32_t> ping_by_endpoint_;

    // Link congestion flags keyed by "ip:port", guarded by the same mutex
    // and at the same write rate (the tick sweep publishes state changes
    // only). The main thread reads through isLinkCongested() so the chunk
    // feed can hold a saturated link instead of queueing onto it.
    std::unordered_map<std::string, bool> congested_by_endpoint_;

    // Cumulative ordered-payload drop counts keyed by "ip:port", guarded
    // by the same mutex and published on change by the same tick sweep.
    // The main thread reads through orderedPayloadDrops() so a player
    // whose stream lost ordered payloads can re-request its view — the
    // client never asks for terrain it did not receive.
    std::unordered_map<std::string, uint64_t> ordered_drops_by_endpoint_;
};

} // namespace network
} // namespace cursestone
