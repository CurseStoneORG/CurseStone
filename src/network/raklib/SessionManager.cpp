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
// SessionManager.cpp — full RakNet handshake + dispatch loop.
// Ported from raklib/server/Session + SessionManager
// (the reference server 0.15.x / Protocol 84 compatible)
//
// Handshake flow implemented:
//   CLIENT                         SERVER
//   ──────                         ──────
//   UNCONNECTED_PING   (0x01/0x02) ──►  UNCONNECTED_PONG   (0x1c)
//   OCR1               (0x05)      ──►  OCR_REPLY_1        (0x06)   → STATE_CONNECTING_1
//   OCR2               (0x07)      ──►  OCR_REPLY_2        (0x08)   → STATE_CONNECTING_2
//   CLIENT_CONNECT     (0x09) enc  ──►  SERVER_HANDSHAKE   (0x10)   (unreliable encap)
//   CLIENT_HANDSHAKE   (0x13) enc  ──►  (open session)              → STATE_CONNECTED
//   [game packets]
//
#include "SessionManager.h"
#include "RakLib.h"
#include "../../utils/Utils.h"
#include "../../utils/BinaryStream.h"
#include "../../utils/DebugFlag.h"
#include <stdio.h>

// RakNet protocol packets

#include <stdlib.h>
#include <string.h>
#include <stdio.h>

// RakNet magic bytes (offline message data id)
static const uint8_t RAKLIB_MAGIC_BYTES[16] = {0x00, 0xff, 0xff, 0x00, 0xfe, 0xfe, 0xfe, 0xfe,
                                               0xfd, 0xfd, 0xfd, 0xfd, 0x12, 0x34, 0x56, 0x78};

// =========================================================================
// Init / Destroy
// =========================================================================
void mcp_rak_session_manager_init(mcp_rak_session_manager_t* sm, int64_t server_id, uint16_t mtu,
                                  mcp_server_instance_t* instance) {
    if (!sm)
        return;
    memset(sm, 0, sizeof(*sm));
    sm->socket.fd = -1;
    sm->server_id = server_id;
    sm->mtu = mtu ? mtu : RAKLIB_MAX_MTU;
    sm->instance = instance;
    snprintf(sm->server_name, sizeof(sm->server_name), "MCCPP;Demo;84;0.15.10;0;20");
}

void mcp_rak_session_manager_destroy(mcp_rak_session_manager_t* sm) {
    if (!sm)
        return;
    mcp_udp_socket_close(&sm->socket);
    if (sm->sessions) {
        for (size_t i = 0; i < sm->session_count; ++i) {
            mcp_rak_session_destroy(sm->sessions[i]);
            free(sm->sessions[i]);
        }
        free(sm->sessions);
    }
    memset(sm, 0, sizeof(*sm));
}

void mcp_rak_session_manager_set_name(mcp_rak_session_manager_t* sm, const char* name) {
    if (!sm || !name)
        return;
    snprintf(sm->server_name, sizeof(sm->server_name), "%s", name);
}

void mcp_rak_session_manager_apply_limits(mcp_rak_session_manager_t* sm,
                                          const mcp_traffic_limits_t* limits) {
    if (!sm)
        return;
    // Built-in defaults, used verbatim when the operator configures nothing:
    // pacing ON, budgets sized far above anything an honest client produces.
    // Server::loadConfig always passes a struct, so the deployed defaults
    // come from cursestone.yml — these only exist so a bare RakLib user
    // (tests, tooling) boots protected.
    mcp_traffic_limits_t lim;
    lim.enabled = true;
    lim.max_packets_per_tick = MCP_SM_PACKET_LIMIT;
    lim.max_pings_per_sec = 30;
    lim.max_handshakes_per_sec = 25;
    lim.max_new_sessions_per_sec = 6;
    lim.max_sessions_per_ip = 4;
    lim.strikes_before_pacing = 1;
    lim.hold_ms = 3000;
    lim.hold_max_ms = 60000;
    lim.expire_ms = 30000;
    if (limits)
        lim = *limits;
    sm->traffic = lim;
}

// =========================================================================
// Bind
// =========================================================================
int mcp_rak_session_manager_bind(mcp_rak_session_manager_t* sm, const char* host, uint16_t port) {
    if (!sm)
        return -1;
    int r = mcp_udp_socket_open(&sm->socket, host ? host : "0.0.0.0", port);
    if (r == 0) {
        mcp_udp_socket_set_blocking(&sm->socket, false);
        sm->bind_port = port;
    }
    return r;
}

// =========================================================================
// Session lookup / creation
// =========================================================================
// Endpoint key: (ip big-endian u32 << 16) | port, stored +1 so that a key
// of 0 always means "empty slot" in the open-addressing map.
static inline uint64_t sm_ep_key(const uint8_t ip[4], uint16_t port) {
    uint64_t k = ((uint64_t)ip[0] << 24) | ((uint64_t)ip[1] << 16) | ((uint64_t)ip[2] << 8) |
                 (uint64_t)ip[3];
    return ((k << 16) | port) + 1;
}

static inline size_t sm_map_home(uint64_t key) {
    return (size_t)((key * 0x9E3779B97F4A7C15ULL) >> (64 - MCP_SM_MAP_BITS));
}

static void sm_map_insert(mcp_rak_session_manager_t* sm, uint64_t key, mcp_rak_session_t* s) {
    const size_t mask = MCP_SM_MAP_SIZE - 1;
    size_t i = sm_map_home(key) & mask;
    while (sm->map_ptr[i])
        i = (i + 1) & mask;
    sm->map_key[i] = key;
    sm->map_ptr[i] = s;
}

// Backward-shift deletion so probe chains stay intact without tombstones.
static void sm_map_erase(mcp_rak_session_manager_t* sm, uint64_t key, const mcp_rak_session_t* s) {
    const size_t mask = MCP_SM_MAP_SIZE - 1;
    size_t i = sm_map_home(key) & mask;
    while (sm->map_ptr[i] && !(sm->map_key[i] == key && sm->map_ptr[i] == s))
        i = (i + 1) & mask;
    if (!sm->map_ptr[i])
        return; // not present (should not happen)
    for (;;) {
        size_t j = (i + 1) & mask;
        while (sm->map_ptr[j]) {
            size_t home = sm_map_home(sm->map_key[j]) & mask;
            // Can slot j legally move into the hole at i?
            bool can_move = (i <= j) ? (home <= i || home > j) : (home <= i && home > j);
            if (can_move)
                break;
            j = (j + 1) & mask;
        }
        if (!sm->map_ptr[j])
            break;
        sm->map_key[i] = sm->map_key[j];
        sm->map_ptr[i] = sm->map_ptr[j];
        sm->map_key[j] = 0;
        sm->map_ptr[j] = NULL;
        i = j;
    }
    sm->map_key[i] = 0;
    sm->map_ptr[i] = NULL;
}

// =========================================================================
// Traffic pacing (see the block comment on mcp_traffic_limits_t in the
// header). Two fixed open-addressing tables, both swept once per second:
//
//   * endpoint table — one datagram budget per recv sweep, lazily reset per
//     entry via tick_id (no full-table scan on the hot path);
//   * source-IP table — 1 s windows for the unconnected packet classes
//     (pings, handshake requests, fresh sessions), paced sources ignored.
//
// Lookups are a single multiply-shift hash + linear probe. Everything
// fails OPEN when a table is momentarily full: an untracked source is
// served, never refused — the per-sweep drain cap already bounds the worst
// case, and refusing honest traffic to punish scanners is the wrong trade.
// =========================================================================
static inline size_t sm_ep_hash(uint64_t key) {
    return (size_t)((key * 0x9E3779B97F4A7C15ULL) >> (64 - MCP_TRAFFIC_EP_BITS));
}

static inline uint32_t sm_ip_key(const uint8_t ip[4]) {
    return ((uint32_t)ip[0] << 24) | ((uint32_t)ip[1] << 16) | ((uint32_t)ip[2] << 8) |
           (uint32_t)ip[3];
}

static inline size_t sm_ip_hash(uint32_t ip) {
    return (size_t)(((uint64_t)ip * 0xC2B2AE3D27D4EB4FULL) >> (64 - MCP_TRAFFIC_IP_BITS));
}

// Keep 1/16 of each table free so a rotating-port scan never wedges itself
// between second sweeps: insert pauses are reclaimed by traffic_sweep.
#define MCP_TRAFFIC_EP_RESERVE (MCP_TRAFFIC_EP_SIZE - MCP_TRAFFIC_EP_SIZE / 16)
#define MCP_TRAFFIC_IP_RESERVE (MCP_TRAFFIC_IP_SIZE - MCP_TRAFFIC_IP_SIZE / 16)

// Backward-shift erasures (same pattern as sm_map_erase): no tombstones,
// probe chains stay intact. The walk to the next empty slot is BOUNDED by
// one table lap: backward-shift deletion needs an empty slot to know where
// a chain ends, and a 100% full table has none — clearing the slot without
// the shift then breaks the chain behind it. That is acceptable HERE and
// only here: these tables are caches, an orphaned entry stops refreshing
// (its packets can no longer reach it by probe) and the second sweep evicts
// it at expire_ms like any other idle entry. The session index never hits
// this case (1024 slots, 512 sessions) and keeps the strict algorithm.
static void sm_ep_traffic_erase(mcp_rak_session_manager_t* sm, size_t i) {
    const size_t mask = MCP_TRAFFIC_EP_SIZE - 1;
    for (;;) {
        size_t j = (i + 1) & mask;
        size_t steps = 0;
        while (sm->ep_key[j] && steps < MCP_TRAFFIC_EP_SIZE) {
            size_t home = sm_ep_hash(sm->ep_key[j]) & mask;
            bool can_move = (i <= j) ? (home <= i || home > j) : (home <= i && home > j);
            if (can_move)
                break;
            j = (j + 1) & mask;
            ++steps;
        }
        // Empty slot: chain ends here, the shift is done. A lapped walk
        // (steps hit the lap bound) means the table is full and no shift is
        // possible — stop after clearing the slot (see the note above).
        if (!sm->ep_key[j] || steps >= MCP_TRAFFIC_EP_SIZE)
            break;
        sm->ep_key[i] = sm->ep_key[j];
        sm->ep_val[i] = sm->ep_val[j];
        sm->ep_key[j] = 0;
        memset(&sm->ep_val[j], 0, sizeof(sm->ep_val[j]));
        i = j;
    }
    sm->ep_key[i] = 0;
    memset(&sm->ep_val[i], 0, sizeof(sm->ep_val[i]));
    sm->ep_count--;
}

static void sm_ip_traffic_erase(mcp_rak_session_manager_t* sm, size_t i) {
    const size_t mask = MCP_TRAFFIC_IP_SIZE - 1;
    for (;;) {
        size_t j = (i + 1) & mask;
        size_t steps = 0;
        while (sm->ip_key[j] && steps < MCP_TRAFFIC_IP_SIZE) {
            size_t home = sm_ip_hash(sm->ip_key[j]) & mask;
            bool can_move = (i <= j) ? (home <= i || home > j) : (home <= i && home > j);
            if (can_move)
                break;
            j = (j + 1) & mask;
            ++steps;
        }
        if (!sm->ip_key[j] || steps >= MCP_TRAFFIC_IP_SIZE)
            break;
        sm->ip_key[i] = sm->ip_key[j];
        sm->ip_val[i] = sm->ip_val[j];
        sm->ip_key[j] = 0;
        memset(&sm->ip_val[j], 0, sizeof(sm->ip_val[j]));
        i = j;
    }
    sm->ip_key[i] = 0;
    memset(&sm->ip_val[i], 0, sizeof(sm->ip_val[i]));
    sm->ip_count--;
}

// Second sweep: evict idle entries (backward shift), decay strikes after ten
// quiet seconds. Runs once per second from the manager tick — 4096 + 1024
// plain array slots, microseconds — and on demand from find_or_add when a
// table approaches full, which is how a scan that fills the endpoint table
// reclaims its own slots instead of wedging honest sources out.
static void traffic_sweep(mcp_rak_session_manager_t* sm, uint64_t now) {
    for (size_t i = 0; i < MCP_TRAFFIC_EP_SIZE;) {
        if (!sm->ep_key[i]) {
            ++i;
            continue;
        }
        mcp_traffic_ep_t* v = &sm->ep_val[i];
        if (now - v->last_seen_ms > sm->traffic.expire_ms) {
            sm_ep_traffic_erase(sm, i);
            continue; // the backward shift brings the next entry into slot i
        }
        if (v->strikes && now - v->last_violation_ms > 10000) {
            v->strikes = 0;
            v->over_ticks = 0;
        }
        ++i;
    }
    for (size_t i = 0; i < MCP_TRAFFIC_IP_SIZE;) {
        if (!sm->ip_key[i]) {
            ++i;
            continue;
        }
        mcp_traffic_ip_t* v = &sm->ip_val[i];
        if (now - v->last_seen_ms > sm->traffic.expire_ms) {
            sm_ip_traffic_erase(sm, i);
            continue;
        }
        if (v->strikes && now - v->last_violation_ms > 10000) {
            v->strikes = 0;
        }
        ++i;
    }
}

// Endpoint entry, creating it on first sight. Returns NULL only when the
// table stays full after an emergency sweep (fail open for that datagram).
// The count is checked BEFORE probing: open addressing terminates a probe
// on an empty slot, and a full table has none — probing first would spin
// forever (the wave test wedged the RakLib thread exactly that way: 4096
// active rotating-port entries, then the 4097th port spun the probe loop
// for good).
static mcp_traffic_ep_t* sm_ep_traffic(mcp_rak_session_manager_t* sm, uint64_t key, uint64_t now) {
    const size_t mask = MCP_TRAFFIC_EP_SIZE - 1;
    if (sm->ep_count >= MCP_TRAFFIC_EP_RESERVE) {
        // Emergency sweep at most once per tick: during a flood every
        // new-endpoint datagram lands here, and a full-table scan per
        // datagram would burn a core for nothing (nothing is idle yet).
        if (sm->ep_sweep_tick != sm->tick_id) {
            sm->ep_sweep_tick = sm->tick_id;
            traffic_sweep(sm, now);
        }
        if (sm->ep_count >= MCP_TRAFFIC_EP_SIZE)
            return NULL; // still full: this datagram is served untracked
    }
    size_t i = sm_ep_hash(key) & mask;
    while (sm->ep_key[i]) {
        if (sm->ep_key[i] == key)
            return &sm->ep_val[i];
        i = (i + 1) & mask;
    }
    if (sm->ep_count >= MCP_TRAFFIC_EP_SIZE)
        return NULL; // unreachable given the count pre-check, kept as a guard
    sm->ep_key[i] = key;
    memset(&sm->ep_val[i], 0, sizeof(sm->ep_val[i]));
    sm->ep_val[i].last_seen_ms = now;
    sm->ep_count++;
    return &sm->ep_val[i];
}

static mcp_traffic_ip_t* sm_ip_traffic(mcp_rak_session_manager_t* sm, uint32_t ip, uint64_t now) {
    const size_t mask = MCP_TRAFFIC_IP_SIZE - 1;
    if (sm->ip_count >= MCP_TRAFFIC_IP_RESERVE) {
        if (sm->ip_sweep_tick != sm->tick_id) {
            sm->ip_sweep_tick = sm->tick_id;
            traffic_sweep(sm, now);
        }
        if (sm->ip_count >= MCP_TRAFFIC_IP_SIZE)
            return NULL;
    }
    size_t i = sm_ip_hash(ip) & mask;
    while (sm->ip_key[i]) {
        if (sm->ip_key[i] == ip)
            return &sm->ip_val[i];
        i = (i + 1) & mask;
    }
    if (sm->ip_count >= MCP_TRAFFIC_IP_SIZE)
        return NULL;
    sm->ip_key[i] = ip;
    memset(&sm->ip_val[i], 0, sizeof(sm->ip_val[i]));
    sm->ip_val[i].last_seen_ms = now;
    sm->ip_count++;
    return &sm->ip_val[i];
}

// One strike per budget overflow; pacing starts at strikes_before_pacing and
// its hold doubles per repeat offense up to hold_max_ms. Log lines are capped
// at one per source per second by comparing against the previous violation —
// a flood that trips a window 500 times a second may not also flood the log.
static void traffic_violate(mcp_rak_session_manager_t* sm, uint8_t* strikes,
                            uint64_t* paced_until_ms, uint64_t* last_violation_ms, uint64_t now,
                            const uint8_t ip[4], uint16_t port, const char* what) {
    const mcp_traffic_limits_t* lim = &sm->traffic;
    const uint64_t prev = *last_violation_ms;
    const bool loggable = (prev == 0) || (now - prev >= 1000);

    const uint32_t s = (uint32_t)*strikes + 1;
    *strikes = s > 255 ? 255 : (uint8_t)s;
    *last_violation_ms = now;
    if (s < lim->strikes_before_pacing)
        return;

    uint64_t over = (uint64_t)(s - lim->strikes_before_pacing);
    if (over > 16)
        over = 16;
    uint64_t hold = (uint64_t)lim->hold_ms << over;
    if (lim->hold_max_ms && hold > lim->hold_max_ms)
        hold = lim->hold_max_ms;
    *paced_until_ms = now + hold;

    if (loggable) {
        if (port)
            fprintf(stderr,
                    "[NET] pacing %u.%u.%u.%u:%u for %llums (%s over budget)\n", ip[0], ip[1],
                    ip[2], ip[3], (unsigned)port, (unsigned long long)hold, what);
        else
            fprintf(stderr, "[NET] pacing %u.%u.%u.%u for %llums (%s over budget)\n", ip[0],
                    ip[1], ip[2], ip[3], (unsigned long long)hold, what);
    }
}

// Lazy 1 s window: rolls over on first use after the previous window ended.
static bool budget_take(uint32_t* cnt, uint64_t* win_start, uint64_t now, uint32_t max) {
    if (*win_start == 0 || now - *win_start >= 1000) {
        *win_start = now;
        *cnt = 0;
    }
    ++*cnt;
    return *cnt <= max;
}

// Exact concurrent-session count for one source IP. Only called on the
// new-session path (a handful of packets per connection), never on the
// datagram hot path, so the O(session_count) scan is effectively free and
// the count can never drift.
static size_t sm_sessions_for_ip(mcp_rak_session_manager_t* sm, const uint8_t ip[4]) {
    size_t n = 0;
    for (size_t i = 0; i < sm->session_count; ++i)
        if (memcmp(sm->sessions[i]->ip, ip, 4) == 0)
            ++n;
    return n;
}

// ---- Budget gates for the unconnected packet classes --------------------
// All three return true when the datagram may proceed. Pacing is only ever
// enforced on these UNCONNECTED classes: established sessions are
// dispatched by endpoint before any per-IP budget is consulted, which keeps
// players behind a shared NAT immune to one another's abuse.
static bool sm_allow_ping(mcp_rak_session_manager_t* sm, const uint8_t ip[4], uint64_t now) {
    if (!sm->traffic.enabled)
        return true;
    mcp_traffic_ip_t* v = sm_ip_traffic(sm, sm_ip_key(ip), now);
    if (!v)
        return true;
    v->last_seen_ms = now;
    if (v->paced_until_ms > now)
        return false;
    if (budget_take(&v->ping_cnt, &v->ping_win_ms, now, sm->traffic.max_pings_per_sec))
        return true;
    traffic_violate(sm, &v->strikes, &v->paced_until_ms, &v->last_violation_ms, now, ip, 0,
                    "ping");
    return false;
}

static bool sm_allow_handshake(mcp_rak_session_manager_t* sm, const uint8_t ip[4], uint64_t now) {
    if (!sm->traffic.enabled)
        return true;
    mcp_traffic_ip_t* v = sm_ip_traffic(sm, sm_ip_key(ip), now);
    if (!v)
        return true;
    v->last_seen_ms = now;
    if (v->paced_until_ms > now)
        return false;
    if (budget_take(&v->hs_cnt, &v->hs_win_ms, now, sm->traffic.max_handshakes_per_sec))
        return true;
    traffic_violate(sm, &v->strikes, &v->paced_until_ms, &v->last_violation_ms, now, ip, 0,
                    "handshake");
    return false;
}

static bool sm_allow_new_session(mcp_rak_session_manager_t* sm, const uint8_t ip[4], uint64_t now) {
    if (!sm->traffic.enabled)
        return true;
    mcp_traffic_ip_t* v = sm_ip_traffic(sm, sm_ip_key(ip), now);
    if (!v)
        return true;
    v->last_seen_ms = now;
    if (v->paced_until_ms > now)
        return false;
    if (sm->traffic.max_sessions_per_ip &&
        sm_sessions_for_ip(sm, ip) >= sm->traffic.max_sessions_per_ip) {
        traffic_violate(sm, &v->strikes, &v->paced_until_ms, &v->last_violation_ms, now, ip, 0,
                        "session-per-ip");
        return false;
    }
    if (budget_take(&v->ns_cnt, &v->ns_win_ms, now, sm->traffic.max_new_sessions_per_sec))
        return true;
    traffic_violate(sm, &v->strikes, &v->paced_until_ms, &v->last_violation_ms, now, ip, 0,
                    "new-session");
    return false;
}

// The per-sweep gate every datagram crosses (recv loop). Returns false when
// the datagram must be dropped (endpoint paced, or over its sweep budget).
// Excess datagrams over the budget do NOT strike on their own: three
// consecutive over-budget sweeps count as one violation, so a client that
// briefly bursts cannot pace itself out, while a sustained flood is struck
// within a tenth of a second.
static bool sm_ep_gate(mcp_rak_session_manager_t* sm, const uint8_t ip[4], uint16_t port,
                       uint64_t now) {
    if (!sm->traffic.enabled)
        return true;
    mcp_traffic_ep_t* v = sm_ep_traffic(sm, sm_ep_key(ip, port), now);
    if (!v) {
        sm->diag_untracked++;
        return true;
    }
    v->last_seen_ms = now;
    if (v->paced_until_ms > now) {
        sm->diag_gate_paced++;
        return false;
    }
    if (sm->traffic.max_packets_per_tick == 0)
        return true;
    if (v->tick_id != sm->tick_id) {
        v->tick_id = sm->tick_id;
        v->pkt_cnt = 0;
    }
    if (v->pkt_cnt >= sm->traffic.max_packets_per_tick) {
        ++v->over_ticks;
        if (v->over_ticks >= 3) {
            traffic_violate(sm, &v->strikes, &v->paced_until_ms, &v->last_violation_ms, now, ip,
                            port, "datagram");
            v->over_ticks = 0;
        }
        sm->diag_gate_budget++;
        return false;
    }
    v->pkt_cnt++;
    return true;
}

mcp_rak_session_t* mcp_rak_session_manager_find(mcp_rak_session_manager_t* sm, const uint8_t ip[4],
                                                uint16_t port) {
    const uint64_t key = sm_ep_key(ip, port);
    const size_t mask = MCP_SM_MAP_SIZE - 1;
    size_t i = sm_map_home(key) & mask;
    while (sm->map_ptr[i]) {
        if (sm->map_key[i] == key)
            return sm->map_ptr[i];
        i = (i + 1) & mask;
    }
    return NULL;
}

mcp_rak_session_t* mcp_rak_session_manager_get_or_create(mcp_rak_session_manager_t* sm,
                                                         const uint8_t ip[4], uint16_t port) {
    mcp_rak_session_t* s = mcp_rak_session_manager_find(sm, ip, port);
    if (s)
        return s;
    if (sm->session_count >= MCP_SM_MAX_SESSIONS)
        return NULL;
    if (sm->session_count == sm->session_capacity) {
        size_t nc = sm->session_capacity == 0 ? 8 : sm->session_capacity * 2;
        mcp_rak_session_t** arr =
            (mcp_rak_session_t**)realloc(sm->sessions, nc * sizeof(mcp_rak_session_t*));
        if (!arr)
            return NULL;
        sm->sessions = arr;
        sm->session_capacity = nc;
    }
    mcp_rak_session_t* ns = (mcp_rak_session_t*)calloc(1, sizeof(*ns));
    if (!ns)
        return NULL;
    mcp_rak_session_init(ns, ip, port, 0, sm->server_id);
    sm->sessions[sm->session_count++] = ns;
    sm_map_insert(sm, sm_ep_key(ip, port), ns);
    return ns;
}

// Single teardown sequence shared by every close path. `idx` must be a valid
// index into sm->sessions. Erases the endpoint-index entry with the exact
// (key, pointer) pair, releases the session-owned buffers, frees the struct
// and compacts the owner array with a swap-remove.
static void sm_teardown_at(mcp_rak_session_manager_t* sm, size_t idx) {
    mcp_rak_session_t* s = sm->sessions[idx];
    sm_map_erase(sm, sm_ep_key(s->ip, s->port), s);
    mcp_rak_session_destroy(s);
    free(s);
    sm->sessions[idx] = sm->sessions[--sm->session_count];
}

bool mcp_rak_session_manager_close(mcp_rak_session_manager_t* sm, const uint8_t ip[4],
                                   uint16_t port) {
    if (!sm || !ip)
        return false;
    // Locate by scanning the owner array, never the endpoint index: the
    // index is non-owning, and after any past or future incoherence a
    // map-guided lookup could alias a live session of another player that
    // reused the same memory block.
    for (size_t i = 0; i < sm->session_count; ++i) {
        mcp_rak_session_t* s = sm->sessions[i];
        if (memcmp(s->ip, ip, 4) == 0 && s->port == port) {
            sm_teardown_at(sm, i);
            return true;
        }
    }
    return false;
}

// =========================================================================
// Send helpers
// =========================================================================
ssize_t mcp_rak_session_manager_send(mcp_rak_session_manager_t* sm, const uint8_t* data, size_t len,
                                     const uint8_t ip[4], uint16_t port) {
    if (!sm || !data || !ip)
        return -1;
    return mcp_udp_socket_send(&sm->socket, data, len, ip, port);
}

// The effective split-start interval: at least MCP_SPLIT_START_INTERVAL_MS,
// widened to half the measured RTT so the one split packet mid-reception a
// high-RTT link always holds fits the receiver's table alongside the
// stuck ones (0 rtt_ms = keepalive not answered yet: use the floor).
static uint32_t session_split_interval_ms(const mcp_rak_session_t* s) {
    if (s && s->rtt_ms / 2 > MCP_SPLIT_START_INTERVAL_MS)
        return s->rtt_ms / 2;
    return MCP_SPLIT_START_INTERVAL_MS;
}

// Delays the next split-packet start by the effective interval.
// Called whenever the link is proven to be eating split fragments (a
// NACK naming one, or the retransmit sweep resending one) so the
// receiver's reassembly table gets room to drain before the next split
// packet starts stacking behind the stuck ones.
static void arm_split_pacer(mcp_rak_session_t* s) {
    const uint64_t now = mcp_utils_time_ms();
    const uint64_t horizon = now + session_split_interval_ms(s);
    s->split_pacer_armed = true;
    s->last_split_arm_ms = now;
    if (s->next_split_start_ms < horizon)
        s->next_split_start_ms = horizon;
}

// True when the payload cannot fit a single datagram on this session's
// negotiated MTU and will be split on the wire.
static bool session_payload_needs_split(const mcp_rak_session_t* s, size_t plen) {
    if (!s || (size_t)(s->mtu) <= (size_t)(MCP_IPV4_HEADER_BYTES + MCP_UDP_HEADER_BYTES))
        return false;
    const size_t udp_budget = (size_t)(s->mtu) - MCP_IPV4_HEADER_BYTES - MCP_UDP_HEADER_BYTES;
    const size_t max_single = udp_budget - MCP_DATAGRAM_HEADER_BYTES - MCP_ENCAP_BASE_BYTES;
    return max_single > 0 && plen > max_single;
}

// True when the payload must be deferred because it would be split on the
// wire while the session's split-start spacing has not reopened (see the
// MCP_SPLIT_START_MIN_SPACING_MS / MCP_SPLIT_START_INTERVAL_MS block in
// Session.h for why starts, not bytes, are what gets paced).
static bool session_split_gated(const mcp_rak_session_t* s, size_t plen) {
    if (!s || !session_payload_needs_split(s, plen))
        return false;
    return mcp_utils_time_ms() < s->next_split_start_ms;
}

// Records a split payload going out right now and spaces out the next
// start: the unconditional floor while the pacer is dormant, the widened
// interval (scaled with the measured RTT) while loss has been observed.
static void session_split_note_start(mcp_rak_session_t* s, size_t plen) {
    if (!s || !session_payload_needs_split(s, plen))
        return;
    const uint32_t spacing =
        s->split_pacer_armed ? session_split_interval_ms(s) : MCP_SPLIT_START_MIN_SPACING_MS;
    s->next_split_start_ms = mcp_utils_time_ms() + spacing;
}

// Publishes the close to the upper layer and marks the session for the
// next-tick teardown — the same sequence the CLIENT_DISCONNECT handler
// runs. Used by the reliable-send wall for ordered payloads: their
// channel can never recover a dropped message, so a session that cannot
// drain far enough to accept one is closed cleanly instead of left with
// a silently corrupted stream.
static void session_close_now(mcp_rak_session_manager_t* sm, mcp_rak_session_t* s,
                              const char* reason) {
    if (!sm || !s)
        return;
    if (mcp_debug_enabled())
        fprintf(stderr, "[NET] closing %u.%u.%u.%u:%u: %s\n", s->ip[0], s->ip[1], s->ip[2],
                s->ip[3], s->port, reason);
    if (sm->instance && sm->instance->on_close_session) {
        char ipStr[24];
        snprintf(ipStr, sizeof(ipStr), "%u.%u.%u.%u", s->ip[0], s->ip[1], s->ip[2], s->ip[3]);
        sm->instance->on_close_session(sm->instance->impl, ipStr, s->port, reason);
    }
    s->is_disconnecting = true; // session teardown is deferred to the next tick
}

// ---- Congestion backlog (see the long comment on `backlog` in
// Session.h). Push/flush run only on the RakLib thread.
static bool session_backlog_push(mcp_rak_session_t* s, const uint8_t* payload, size_t plen,
                                 uint8_t reliability, uint8_t order_channel) {
    if (!s || !payload || plen == 0)
        return false;
    if (s->backlog_count >= MCP_BACKLOG_MAX_ENTRIES)
        return false;
    if (s->backlog_bytes + plen > MCP_BACKLOG_MAX_BYTES)
        return false;
    uint8_t* copy = (uint8_t*)malloc(plen);
    if (!copy)
        return false;
    memcpy(copy, payload, plen);
    uint32_t idx = s->backlog_tail;
    s->backlog[idx].data = copy;
    s->backlog[idx].len = plen;
    s->backlog[idx].reliability = reliability;
    s->backlog[idx].order_channel = order_channel;
    s->backlog_tail = (idx + 1) % MCP_BACKLOG_MAX_ENTRIES;
    s->backlog_count++;
    s->backlog_bytes += plen;
    s->diag_backlog_queued++;
    if (s->backlog_count > s->diag_backlog_peak)
        s->diag_backlog_peak = s->backlog_count;
    if (s->backlog_bytes > s->diag_backlog_bytes_peak)
        s->diag_backlog_bytes_peak = s->backlog_bytes;
    return true;
}

// Replays queued payloads (oldest first) while the session has recovered
// enough capacity. Called after ACK handling and once per RakLib tick.
static void session_backlog_flush(mcp_rak_session_manager_t* sm, mcp_rak_session_t* s) {
    if (!sm || !s || s->backlog_count == 0)
        return;
    if (s->state < MCP_SESSION_STATE_CONNECTING_2)
        return;
    while (s->backlog_count > 0 &&
           s->diag_recovery_occupied < MCP_BACKLOG_FLUSH_WATERMARK) {
        uint32_t idx = s->backlog_head;
        // The head entry leaves first (strict session FIFO), so when it
        // is a split payload that the split-start pacer still holds,
        // nothing flushes this pass — later entries must not overtake it
        // on the wire.
        if (session_split_gated(s, s->backlog[idx].len))
            break;
        uint8_t* data = s->backlog[idx].data;
        size_t len = s->backlog[idx].len;
        uint8_t reliability = s->backlog[idx].reliability;
        uint8_t channel = s->backlog[idx].order_channel;
        s->backlog[idx].data = NULL;
        s->backlog_head = (idx + 1) % MCP_BACKLOG_MAX_ENTRIES;
        s->backlog_count--;
        s->backlog_bytes -= len;
        if (data) {
            // Replay through the normal send path so the payload is
            // fragmented, message-indexed and recovery-tracked exactly
            // like a fresh send (a false return matched a direct send's
            // UDP failure: dropped). A split payload leaving the queue
            // counts as its interval's one start, so the next one waits
            // for a fresh interval.
            session_split_note_start(s, len);
            if (mcp_rak_session_send_payload(s, sm, data, len, reliability, channel))
                s->diag_backlog_flushed++;
            free(data);
        }
    }
}

bool mcp_rak_session_manager_send_encapsulated(mcp_rak_session_manager_t* sm, const uint8_t ip[4],
                                               uint16_t port, const uint8_t* payload, size_t plen,
                                               uint8_t reliability, uint8_t order_channel) {
    if (!sm || !ip || !payload || plen == 0)
        return false;
    mcp_rak_session_t* s = mcp_rak_session_manager_find(sm, ip, port);
    if (!s || s->state < MCP_SESSION_STATE_CONNECTING_2)
        return false;
    // ---- Session FIFO + flow control ----
    // A payload joins the backlog when ANY of these holds:
    //   * something already waits there — a direct send would overtake
    //     the queued payloads on the wire and the client would deliver
    //     later-queued traffic first (tile NBT ahead of its chunk is
    //     the wire-visible break);
    //   * it must split and the split-start pacer holds (see
    //     MCP_SPLIT_START_INTERVAL_MS — starting new split packets while
    //     old ones are stuck is what overflows the receiver's small
    //     reassembly table);
    //   * the un-ACKed datagram ceiling is reached (crashed/saturated
    //     client — the stalled-session protection).
    // Flow control never drops a payload silently by itself: a healthy
    // but slow client only gets DELAYED. When the backlog itself is full
    // the session is genuinely not draining, and the outcome splits by
    // reliability:
    //   * RELIABLE_ORDERED (any channel — the login stream on channel 0
    //     and the terrain stream on channel 2 alike): the MCPE client's
    //     RakNet ReliabilityLayer stores every ordered message whose
    //     orderingIndex runs ahead of the per-channel read index in a
    //     per-channel heap and releases it only after every preceding
    //     index has arrived; that heap has no timeout and is freed only
    //     at disconnect. A payload dropped here would therefore freeze
    //     its channel for the rest of the session — on channel 2 every
    //     chunk sent after the gap would never render, with no signal
    //     the client could use to recover. The only recoverable outcome
    //     is a clean close: the client reconnects and re-streams the
    //     whole view from scratch.
    //   * Unordered reliable traffic has no orderIndex, and RakNet
    //     retransmits its datagrams individually, so refusing one
    //     payload loses a single movement/sound-class message the game
    //     layer tolerates; those keep the drop-and-count behavior.
    if (s->backlog_count > 0 || session_split_gated(s, plen) ||
        s->diag_recovery_occupied >= MCP_MAX_INFLIGHT_RELIABLE) {
        if (session_backlog_push(s, payload, plen, reliability, order_channel))
            return true; // accepted, deferred in order
        if (reliability == MCP_RELIABILITY_RELIABLE_ORDERED ||
            reliability == MCP_RELIABILITY_RELIABLE_ORDERED_WITH_ACK_RECEIPT) {
            // Counted before the close so the disconnect log correlates
            // the drop with the session's end.
            s->diag_ordered_dropped++;
            session_close_now(sm, s,
                              "reliable ordered queue overflow (client not draining)");
            return false;
        }
        s->diag_backpressure_drops++;
        if (mcp_debug_enabled() && !s->diag_backpressure_logged) {
            s->diag_backpressure_logged = true;
            fprintf(stderr,
                    "[NET] %u.%u.%u.%u:%u is not acknowledging: %u reliable "
                    "datagrams still un-ACKed (cap %u) — refusing new reliable "
                    "data for this session (drops=%u)\n",
                    s->ip[0], s->ip[1], s->ip[2], s->ip[3], s->port, s->diag_recovery_occupied,
                    (unsigned)MCP_MAX_INFLIGHT_RELIABLE, s->diag_backpressure_drops);
        }
        return false;
    }
    // The session timeout is a RECEIVE clock: last_activity_ms is only
    // stamped by datagrams/ACKs/NACKs arriving FROM the client (and by
    // the handshake), never by our own sends. The server keeps
    // broadcasting world updates (other players' movement, block sync,
    // entity events) to a half-dead session, and stamping the clock on
    // those outbound sends would keep it alive past the 30s sweep — a
    // player frozen, not moving, still taking damage, still visible to
    // the others. last_packet_sent_ms stays send-stamped because it
    // drives the keepalive PING cadence and the health line.
    // A split payload leaving directly counts as this interval's one
    // start while the pacer is armed (same rule the backlog replay
    // applies, so no path can burst around the pacer).
    session_split_note_start(s, plen);
    s->last_packet_sent_ms = mcp_utils_time_ms();
    s->diag_sent_packets++;
    return mcp_rak_session_send_payload(s, sm, payload, plen, reliability, order_channel);
}

// =========================================================================
// Every handshake-phase reply (UNCONNECTED_PONG, OPEN_CONNECTION_REPLY_1/2)
// goes through this wrapper instead of a raw socket send, so
// diag_sent_packets and last_packet_sent_ms also cover sessions that die
// during the handshake. A handshake-phase reply sent straight to the raw
// socket would print the misleading "sent_packets=0
// since_last_packet_sent_ms=<full session>" — even though replies HAD gone
// out — making it impossible to tell "the server never replied" (code bug)
// from "the server replied, the network lost it" (hosting panel / firewall /
// lossy mobile-CGNAT path). The wrapper counts successful sends, stamps the
// sent clock, and logs the FIRST send failure per session, so a host whose
// outbound UDP is blocked shows one explicit WARNING in the console instead
// of silently looking like a client that vanished into thin air.
// `s` may be NULL for pre-session traffic (server-list pings) — such sends
// are not counted (no session to count on) and never spam failure logs.
// =========================================================================
static ssize_t sm_send_reply(mcp_rak_session_manager_t* sm, mcp_rak_session_t* s,
                             const uint8_t* data, size_t len, const uint8_t ip[4], uint16_t port) {
    if (!sm || !data || !ip || len == 0)
        return -1;
    ssize_t r = mcp_rak_session_manager_send(sm, data, len, ip, port);
    if (r > 0) {
        if (s) {
            s->diag_sent_packets++;
            s->last_packet_sent_ms = mcp_utils_time_ms();
        }
    } else if (r < 0 && s && !s->diag_send_fail_logged) {
        fprintf(stderr,
                "[NET] WARNING: UDP send to %u.%u.%u.%u:%u FAILED (result=%zd). "
                "Outbound UDP may be blocked by the host firewall/panel — "
                "clients will time out during the handshake.\n",
                ip[0], ip[1], ip[2], ip[3], port, (ssize_t)r);
        s->diag_send_fail_logged = true;
    }
    return r;
}

// =========================================================================
// RakNet binary helpers (inline)
// =========================================================================
static void write_u8(uint8_t* b, size_t* oi, uint8_t v) {
    b[(*oi)++] = v;
}
static void write_u16_be(uint8_t* b, size_t* oi, uint16_t v) {
    b[(*oi)++] = (uint8_t)(v >> 8);
    b[(*oi)++] = (uint8_t)(v & 0xFF);
}
static void write_u24_le(uint8_t* b, size_t* oi, uint32_t v) {
    b[(*oi)++] = (uint8_t)(v & 0xFF);
    b[(*oi)++] = (uint8_t)((v >> 8) & 0xFF);
    b[(*oi)++] = (uint8_t)((v >> 16) & 0xFF);
}
static void write_u64_be(uint8_t* b, size_t* oi, uint64_t v) {
    for (int s = 56; s >= 0; s -= 8)
        b[(*oi)++] = (uint8_t)(v >> s);
}
static void write_u64_le(uint8_t* b, size_t* oi, uint64_t v) {
    for (int k = 0; k < 8; ++k)
        b[(*oi)++] = (uint8_t)(v >> (k * 8));
}
static void write_i64_be(uint8_t* b, size_t* oi, int64_t v) {
    write_u64_be(b, oi, (uint64_t)v);
}
static void write_bytes(uint8_t* b, size_t* oi, const void* src, size_t len) {
    memcpy(b + *oi, src, len);
    *oi += len;
}
static void write_magic(uint8_t* b, size_t* oi) {
    write_bytes(b, oi, RAKLIB_MAGIC_BYTES, 16);
}
// RakNet address format: [version=4][ip0][ip1][ip2][ip3][port BE]
static void write_address(uint8_t* b, size_t* oi, const uint8_t ip[4], uint16_t port) {
    write_u8(b, oi, 4); // IPv4
    write_bytes(b, oi, ip, 4);
    write_u16_be(b, oi, port);
}
// RakLib-style string: [u16_be length][bytes]
static void write_rakstring(uint8_t* b, size_t* oi, const char* str) {
    uint16_t len = str ? (uint16_t)strlen(str) : 0;
    write_u16_be(b, oi, len);
    if (len)
        write_bytes(b, oi, str, len);
}

// Read helpers
static uint8_t rb_u8(const uint8_t* b, size_t len, size_t* i) {
    if (*i >= len)
        return 0;
    return b[(*i)++];
}
static uint16_t rb_u16_be(const uint8_t* b, size_t len, size_t* i) {
    if (*i + 2 > len)
        return 0;
    uint16_t v = ((uint16_t)b[*i] << 8) | b[*i + 1];
    *i += 2;
    return v;
}
static uint32_t rb_u24_le(const uint8_t* b, size_t len, size_t* i) {
    if (*i + 3 > len)
        return 0;
    uint32_t v = b[*i] | ((uint32_t)b[*i + 1] << 8) | ((uint32_t)b[*i + 2] << 16);
    *i += 3;
    return v;
}

// =========================================================================
// Wrap-safe comparison for RakNet's 24-bit index spaces (datagram
// sequence number, reliable message index, and ordering index all share
// this format — 0x000000..0xFFFFFF, wrapping back to 0).
//
// Plain (int32_t) subtraction/relational comparison is correct as long
// as values stay far from the 24-bit boundary, but breaks exactly at the
// wrap: e.g. new=0x000001 arriving right after last=0xFFFFFE are three
// CONSECUTIVE values in the real 24-bit circular space, but
// (int32_t)1 - (int32_t)0xFFFFFE computes as a huge negative number —
// such a comparison treats the very next expected value as "wildly out
// of order / stale" and (depending on which of the three systems hit
// it) either silently stops advancing its own bookkeeping or silently
// rejects the legitimate next packet. A session that stays connected
// long enough / busy enough to advance 16.7 million indices would hit
// this and go silent with no prior warning.
//
// These treat the 24-bit space as circular: "greater than" means "reached
// by counting forward fewer than half the space away", exactly like TCP
// sequence number comparison (RFC 1323) adapted to 24 bits instead of 32.
// NOTE: MCP_SEQ24_MASK itself lives in Session.h — Session.c's send
// path needs it too (see the comment there), so there is a single
// definition instead of two independent, easily-desynced copies of the
// same protocol constant.
// =========================================================================
#define MCP_SEQ24_HALF 0x00800000u

// True if `a` is strictly after `b` in the circular 24-bit space.
static inline bool seq24_greater(uint32_t a, uint32_t b) {
    uint32_t d = (a - b) & MCP_SEQ24_MASK;
    return d != 0 && d < MCP_SEQ24_HALF;
}
static inline bool seq24_less(uint32_t a, uint32_t b) {
    return seq24_greater(b, a);
}
// Forward circular distance from `b` to `a` (how many steps to count up
// from b to reach a). Only meaningful/reliable when that distance is
// less than half the space — by construction here it always is, because
// every caller below already rejected anything further than
// MCP_SESSION_WINDOW_SIZE / MCP_RELIABLE_WINDOW_SIZE away (both far
// smaller than the half-space threshold) before computing a distance.
static inline int32_t seq24_diff(uint32_t a, uint32_t b) {
    uint32_t d = (a - b) & MCP_SEQ24_MASK;
    if (d >= MCP_SEQ24_HALF)
        d -= (MCP_SEQ24_MASK + 1);
    return (int32_t)d;
}

static uint64_t rb_u64_be(const uint8_t* b, size_t len, size_t* i) {
    if (*i + 8 > len)
        return 0;
    uint64_t v = 0;
    for (int s = 56; s >= 0; s -= 8)
        v |= ((uint64_t)b[(*i)++] << s);
    return v;
}
static uint64_t rb_u64_le(const uint8_t* b, size_t len, size_t* i) {
    if (*i + 8 > len)
        return 0;
    uint64_t v = 0;
    for (int k = 0; k < 8; ++k)
        v |= (uint64_t)b[(*i)++] << (k * 8);
    return v;
}
static int64_t rb_i64_be(const uint8_t* b, size_t len, size_t* i) {
    return (int64_t)rb_u64_be(b, len, i);
}

// =========================================================================
// Build ACK packet (0xc0):
//   [0xc0] [u16_be record_count] { [single=0x01/range=0x00] [min 3LE] ([max 3LE]) }
// =========================================================================
static size_t build_ack_pkt(uint8_t* out, size_t cap, const uint32_t* mins, const uint32_t* maxs,
                            size_t n, bool is_nack) {
    size_t oi = 0;
    if (oi + 3 + n * 7 > cap)
        return 0;
    out[oi++] = is_nack ? 0xa0 : 0xc0;
    out[oi++] = (uint8_t)(n >> 8);
    out[oi++] = (uint8_t)(n & 0xFF);
    for (size_t k = 0; k < n; ++k) {
        if (mins[k] == maxs[k]) {
            out[oi++] = 0x01; // single-seq record
            write_u24_le(out, &oi, mins[k]);
        } else {
            out[oi++] = 0x00; // range record
            write_u24_le(out, &oi, mins[k]);
            write_u24_le(out, &oi, maxs[k]);
        }
    }
    return oi;
}

// =========================================================================
// Build UNCONNECTED_PONG (0x1c)
// Format: [0x1c][time u64 BE][serverID u64 BE][magic 16][name rakstring]
// MCPE 1.1.x clients read the echoed ping time as a big-endian long, so
// both time fields on this packet are BE.
// =========================================================================
static size_t build_unconnected_pong(uint8_t* out, size_t cap, uint64_t ping_time,
                                     int64_t server_id, const char* name) {
    size_t oi = 0;
    out[oi++] = 0x1c;
    write_u64_be(out, &oi, ping_time);
    write_u64_be(out, &oi, (uint64_t)server_id);
    write_magic(out, &oi);
    write_rakstring(out, &oi, name);
    (void)cap;
    return oi;
}

// =========================================================================
// Build OPEN_CONNECTION_REPLY_1 (0x06)
// Format: [0x06][magic 16][serverID u64][security=0][mtu u16 BE]
// =========================================================================
static size_t build_ocr1_reply(uint8_t* out, size_t cap, int64_t server_id, uint16_t mtu) {
    size_t oi = 0;
    out[oi++] = 0x06;
    write_magic(out, &oi);
    write_u64_be(out, &oi, (uint64_t)server_id);
    out[oi++] = 0x00; // security = false
    write_u16_be(out, &oi, mtu);
    (void)cap;
    return oi;
}

// =========================================================================
// Build OPEN_CONNECTION_REPLY_2 (0x08)
// Format: [0x08][magic 16][serverID u64][clientIP][mtu u16 BE][security=0]
// =========================================================================
static size_t build_ocr2_reply(uint8_t* out, size_t cap, int64_t server_id,
                               const uint8_t client_ip[4], uint16_t client_port, uint16_t mtu) {
    size_t oi = 0;
    out[oi++] = 0x08;
    write_magic(out, &oi);
    write_u64_be(out, &oi, (uint64_t)server_id);
    write_address(out, &oi, client_ip, client_port);
    write_u16_be(out, &oi, mtu);
    out[oi++] = 0x00; // security = false
    (void)cap;
    return oi;
}

// =========================================================================
// Build SERVER_HANDSHAKE_DataPacket (0x10) — sent encapsulated
// Format: [0x10][clientIP][short=0][20 x sysaddr][sendPing i64][sendPong i64]
// =========================================================================
static size_t build_server_handshake(uint8_t* out, size_t cap, const uint8_t client_ip[4],
                                     uint16_t client_port, int64_t send_ping) {
    static const uint8_t null_ip[4] = {0, 0, 0, 0};
    size_t oi = 0;
    out[oi++] = 0x10;
    write_address(out, &oi, client_ip, client_port);
    write_u16_be(out, &oi, 0); // short = 0 (unknown field, the reference server writes 0)
    // MCPE 1.1.x clients expect 20 system addresses (127.0.0.1:0 + 19x 0.0.0.0:0)
    static const uint8_t loopback[4] = {127, 0, 0, 1};
    write_address(out, &oi, loopback, 0);
    for (int i = 1; i < 20; ++i)
        write_address(out, &oi, null_ip, 0);
    write_i64_be(out, &oi, send_ping);
    write_i64_be(out, &oi, send_ping + 1000); // sendPong = sendPing + 1ms
    (void)cap;
    return oi;
}

// =========================================================================
// Decode OPEN_CONNECTION_REQUEST_1 (0x05)
// Layout: [id][magic 16][protocol u8][padding MTU bytes]
// MTU = total packet size (including UDP+IP headers which we don't see)
// Standard MCPE estimate: payload_size + 28 (20 IP + 8 UDP)
// =========================================================================
// Log a handshake-stage packet that was refused or could not be parsed.
//
// Handshake packets (OCR1/OCR2/CLIENT_CONNECT/CLIENT_HANDSHAKE) arrive a
// handful of times per connection, so logging them unconditionally is
// safe. Without this, a client whose handshake the server could not
// parse would produce a completely EMPTY log — the server never creates
// a session and never says why. Data packets are NOT logged here (far
// too many).
static void note_handshake_drop(const uint8_t* data, size_t len, const uint8_t ip[4], uint16_t port,
                                const char* why) {
    char hex[80];
    size_t cap = len < 16 ? len : 16;
    size_t o = 0;
    hex[0] = '\0';
    for (size_t i = 0; i < cap && o + 4 < sizeof(hex); ++i)
        o += (size_t)snprintf(hex + o, sizeof(hex) - o, "%02x ", data[i]);
    if (mcp_debug_enabled()) {
    fprintf(stderr,
            "[NET] DROPPED 0x%02x packet from %u.%u.%u.%u:%u (%zu bytes)"
            " -- %s | first bytes: %s\n",
            data[0], ip[0], ip[1], ip[2], ip[3], port, len, why, hex);
    }
}

static bool decode_ocr1(const uint8_t* data, size_t len, uint8_t* out_protocol, uint16_t* out_mtu) {
    if (len < 18)
        return false; // 1(id) + 16(magic) + 1(protocol) min
    // skip id(1) + magic(16)
    *out_protocol = data[17];
    // Remaining bytes after protocol are padding to probe MTU
    // MTU = len + 28 (IP header + UDP header not in payload)
    *out_mtu = (uint16_t)(len + 28);
    if (*out_mtu > RAKLIB_MAX_MTU)
        *out_mtu = RAKLIB_MAX_MTU;
    return true;
}

// =========================================================================
// Decode OPEN_CONNECTION_REQUEST_2 (0x07)
// Layout: [id][magic 16][serverAddress][mtu u16 BE][clientID i64]
// =========================================================================
static bool decode_ocr2(const uint8_t* data, size_t len, uint16_t* out_mtu, int64_t* out_client_id,
                        uint16_t* out_server_port) {
    // Layout: [id][magic 16][serverAddress][mtu u16 BE][clientID i64]
    //
    // RakNet's serverAddress is 7 bytes: [version u8][ip 4][port 2],
    // making a conforming packet 34 bytes. Several clients in the wild
    // (e.g. the LegacyBot stress tester) omit the version byte and write
    // only 6, so the whole packet arrives 33 bytes long; a `len >= 34`
    // gate would drop those SILENTLY and such a client would never
    // receive OPEN_CONNECTION_REPLY_2, just sitting there timing out.
    // Accept both forms: 7-byte address whenever the packet is long
    // enough for the canonical layout, 6-byte otherwise. Every read is
    // bounds-checked, and the trailing clientID is optional (older
    // clients omit it) rather than a hard failure.
    if (len < 1 + 16 + 6 + 2)
        return false;
    size_t i = 1 + 16; // skip id + magic
    size_t addr = (len >= 1 + 16 + 7 + 2 + 8) ? 7 : 6;
    if (len < i + addr + 2)
        return false;
    i += addr - 2; // land on the port field
    *out_server_port = (uint16_t)((data[i] << 8) | data[i + 1]);
    i += 2;
    *out_mtu = (uint16_t)((data[i] << 8) | data[i + 1]);
    i += 2;
    if (*out_mtu > RAKLIB_MAX_MTU)
        *out_mtu = RAKLIB_MAX_MTU;
    *out_client_id = 0;
    if (i + 8 <= len)
        *out_client_id = rb_i64_be(data, len, &i);
    return true;
}

// =========================================================================
// Decode RakNet DATA_PACKET (0x80..0x8F) header
// Returns payload offset, fills seq.
// =========================================================================
static bool decode_data_header(const uint8_t* data, size_t len, uint32_t* out_seq,
                               size_t* out_payload_off) {
    if (len < 4)
        return false;
    // skip type byte (data[0])
    *out_seq = (uint32_t)data[1] | ((uint32_t)data[2] << 8) | ((uint32_t)data[3] << 16);
    *out_payload_off = 4;
    return true;
}

// =========================================================================
// Parse one encapsulated record from a DataPacket payload.
// Returns bytes consumed, fills payload ptr + len.
// Sets *out_done = true when no more records remain.
// If the packet is a split fragment, fills split info for reassembly.
// =========================================================================
static size_t parse_encap_record(const uint8_t* buf, size_t buf_len, const uint8_t** out_payload,
                                 size_t* out_plen, bool* out_done, bool* out_has_split,
                                 uint32_t* out_split_count, uint16_t* out_split_id,
                                 uint32_t* out_split_index, uint8_t* out_reliability,
                                 bool* out_is_reliable, uint32_t* out_message_index,
                                 bool* out_is_ordered, uint32_t* out_order_index,
                                 uint8_t* out_order_channel) {
    *out_done = true;
    *out_payload = NULL;
    *out_plen = 0;
    *out_has_split = false;
    *out_split_count = 0;
    *out_split_id = 0;
    *out_split_index = 0;
    *out_reliability = 0;
    *out_is_reliable = false;
    *out_message_index = 0;
    *out_is_ordered = false;
    *out_order_index = 0;
    *out_order_channel = 0;
    if (buf_len < 3)
        return 0;

    size_t i = 0;
    uint8_t flags = buf[i++];
    uint8_t reliability = (flags >> 5) & 0x07;
    bool has_split = (flags & 0x10) != 0;
    *out_reliability = reliability;

    // bit-length of payload (u16 BE)
    uint16_t bit_len = (uint16_t)((buf[i] << 8) | buf[i + 1]);
    i += 2;
    size_t plen = (bit_len + 7) / 8;

    // Define reliable/ordered/sequenced explicitly against all 8
    // PacketReliability values instead of only recognizing a subset —
    // encoder (build_datagram) and decoder must agree on exactly which
    // values carry which fields, or a reliability this server hasn't
    // wired through consistently would desync the two sides silently.
    //   0 UNRELIABLE                      — none of the below
    //   1 UNRELIABLE_SEQUENCED            — sequenceIndex only
    //   2 RELIABLE                        — messageIndex only
    //   3 RELIABLE_ORDERED                — messageIndex + orderIndex/chan
    //   4 RELIABLE_SEQUENCED              — messageIndex + sequenceIndex
    //   5 UNRELIABLE_WITH_ACK_RECEIPT     — none (ack receipt is local-only)
    //   6 RELIABLE_WITH_ACK_RECEIPT       — messageIndex only
    //   7 RELIABLE_ORDERED_WITH_ACK_RECEIPT — messageIndex + orderIndex/chan
    bool is_reliable = (reliability == MCP_RELIABILITY_RELIABLE ||
                        reliability == MCP_RELIABILITY_RELIABLE_ORDERED ||
                        reliability == MCP_RELIABILITY_RELIABLE_SEQUENCED ||
                        reliability == MCP_RELIABILITY_RELIABLE_WITH_ACK_RECEIPT ||
                        reliability == MCP_RELIABILITY_RELIABLE_ORDERED_WITH_ACK_RECEIPT);
    bool is_ordered = (reliability == MCP_RELIABILITY_RELIABLE_ORDERED ||
                       reliability == MCP_RELIABILITY_RELIABLE_ORDERED_WITH_ACK_RECEIPT);
    bool is_sequenced = (reliability == MCP_RELIABILITY_UNRELIABLE_SEQUENCED ||
                         reliability == MCP_RELIABILITY_RELIABLE_SEQUENCED);
    *out_is_reliable = is_reliable;

    // messageIndex (3-byte LE) — present for every is_reliable value above.
    if (is_reliable) {
        if (i + 3 > buf_len)
            return 0;
        // The reliable MESSAGE index — distinct from both the datagram
        // sequence number and the ordering index. It gives reliable
        // messages their own duplicate/staleness window, independent of
        // which physical datagram (and possibly which retransmit)
        // carried them.
        uint32_t mi = (uint32_t)buf[i] | ((uint32_t)buf[i + 1] << 8) | ((uint32_t)buf[i + 2] << 16);
        i += 3;
        *out_message_index = mi;
    }

    // sequenceIndex (3-byte LE) for SEQUENCED
    if (is_sequenced) {
        if (i + 3 > buf_len)
            return 0;
        i += 3;
    }

    // orderIndex (3-byte LE) + orderChannel (1-byte) for ORDERED
    if (is_ordered) {
        if (i + 4 > buf_len)
            return 0;
        // Needed by the caller to know a packet must wait for earlier
        // packets on its channel.
        uint32_t oi = (uint32_t)buf[i] | ((uint32_t)buf[i + 1] << 8) | ((uint32_t)buf[i + 2] << 16);
        i += 3;
        uint8_t chan = buf[i++] & 0x1F;
        *out_is_ordered = true;
        *out_order_index = oi;
        *out_order_channel = chan;
    }

    // split info
    if (has_split) {
        if (i + 10 > buf_len)
            return 0;
        *out_has_split = true;
        *out_split_count = ((uint32_t)buf[i] << 24) | ((uint32_t)buf[i + 1] << 16) |
                           ((uint32_t)buf[i + 2] << 8) | buf[i + 3];
        i += 4;
        *out_split_id = ((uint16_t)buf[i] << 8) | buf[i + 1];
        i += 2;
        *out_split_index = ((uint32_t)buf[i] << 24) | ((uint32_t)buf[i + 1] << 16) |
                           ((uint32_t)buf[i + 2] << 8) | buf[i + 3];
        i += 4;
    }

    if (i + plen > buf_len)
        return 0;
    *out_payload = buf + i;
    *out_plen = plen;
    *out_done = false;
    return i + plen;
}

// =========================================================================
// Reliable message-index receive window.
//
// This is intentionally separate from recv_window (which tracks RakNet
// transport datagram sequence numbers). The reliable message index
// identifies a reliable MESSAGE, independent of which datagram (original
// send or retransmit) carried it — a retransmit gets a brand new sequence
// number but keeps the SAME message index. Without this check, a
// retransmitted reliable message has no way to be recognized as "already
// delivered" if it arrives after the original (which the transport-level
// window would already have accepted as a new datagram).
//
// Returns true if the message should be processed, false if it's a
// duplicate or too far outside the window to be trusted.
//
// `payload`/`plen` are the bytes of the message being delivered. They are
// used ONLY to tell a true retransmit (same index, same bytes -> drop)
// apart from a client that reuses one index for several distinct messages
// (same index, different bytes -> accept). See reliable_seen[] in
// Session.h for why that distinction matters.
// =========================================================================
static uint32_t reliable_payload_hash(const uint8_t* p, size_t n) {
    // FNV-1a, 32-bit.
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; ++i) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

static void reliable_remember(mcp_rak_session_t* s, uint32_t message_index, const uint8_t* payload,
                              size_t plen) {
    // Direct-mapped by the SAME modulus reliable_recv_window uses, so the
    // two structures describe exactly the same index space and can never
    // disagree about whether a given index is still "in the window".
    uint32_t slot = message_index % MCP_RELIABLE_WINDOW_SIZE;
    s->reliable_seen[slot].index = message_index;
    s->reliable_seen[slot].hash = reliable_payload_hash(payload, plen);
    s->reliable_seen[slot].len = (uint32_t)plen;
    s->reliable_seen[slot].used = true;
}

// True when this exact (index, bytes) pair was already delivered.
static bool reliable_already_delivered(mcp_rak_session_t* s, uint32_t message_index,
                                       const uint8_t* payload, size_t plen) {
    if (!payload)
        return false;
    // O(1) direct lookup — the entry for this index can only ever live at
    // message_index % MCP_RELIABLE_WINDOW_SIZE, so there is no ring to scan
    // and no 256-entry blind spot (see the struct's comment in Session.h).
    uint32_t slot = message_index % MCP_RELIABLE_WINDOW_SIZE;
    if (!s->reliable_seen[slot].used)
        return false;
    if (s->reliable_seen[slot].index != message_index)
        return false;
    if (s->reliable_seen[slot].len != (uint32_t)plen)
        return false;
    return s->reliable_seen[slot].hash == reliable_payload_hash(payload, plen);
}

static bool reliable_index_accept(mcp_rak_session_t* s, uint32_t message_index,
                                  const uint8_t* payload, size_t plen) {
    if (s->last_reliable_index < 0) {
        // First reliable message this session has ever seen — center the
        // window on WHATEVER index it actually is, not unconditionally
        // 0. A message_index doesn't have to start at 0 (mirrors the same
        // "first datagram sequence number needn't be 0" case for the
        // transport-level window above); starting reliable_window_start
        // at 0 while the real first index is, say, 500000, would make the
        // very first message compute as astronomically far outside its
        // own window.
        s->last_reliable_index = (int32_t)message_index;
        s->reliable_window_start = message_index;
    }

    // Wrap-safe circular check instead of plain subtraction —
    // message_index is a 24-bit wire value with the same wrap-around
    // hazard as the datagram sequence number (see seq24_* above). A
    // plain `message_index - reliable_window_start` computed near the
    // 24-bit boundary could wrap to a small-looking value and be
    // wrongly accepted as "inside the window" when it's actually a
    // stale index from before the wrap.
    if (!seq24_less(message_index, s->reliable_window_start) &&
        seq24_diff(message_index, s->reliable_window_start) < MCP_RELIABLE_WINDOW_SIZE) {
        uint32_t slot = message_index % MCP_RELIABLE_WINDOW_SIZE;
        if (s->reliable_recv_window[slot]) {
            // Index already used. Only treat it as a duplicate when these
            // are the very same bytes (a retransmit). A client that reuses
            // one index for DIFFERENT messages is non-conforming, but
            // dropping its traffic silently strands the session before it
            // ever logs in, so let it through instead.
            if (reliable_already_delivered(s, message_index, payload, plen)) {
                // A genuine retransmit (same index AND same bytes) — the
                // game layer already saw this message, so dropping it is
                // correct. Log the FIRST one only; a lossy link can
                // retransmit constantly and one stderr line per duplicate
                // would drown the console. The running total is surfaced in
                // the disconnect dump instead.
                s->diag_duplicate_dropped++;
                if (mcp_debug_enabled() && !s->diag_duplicate_logged) {
                    s->diag_duplicate_logged = true;
                    fprintf(stderr,
                            "[NET] Duplicate reliable message dropped "
                            "(index=%u, %zu bytes) from %u.%u.%u.%u:%u "
                            "(suppressing further such lines this session)\n",
                            message_index, plen, s->ip[0], s->ip[1], s->ip[2], s->ip[3], s->port);
                }
                return false;
            }
            reliable_remember(s, message_index, payload, plen);
            return true;
        }
        s->reliable_recv_window[slot] = true;
        reliable_remember(s, message_index, payload, plen);
        if (seq24_greater(message_index, (uint32_t)s->last_reliable_index)) {
            s->last_reliable_index = (int32_t)message_index;
        }
        // Slide the window forward if we've accepted enough of the front
        // half — mirrors the same slide strategy already used for the
        // transport-level recv_window below.
        // Circular comparison — a plain >= here has the same wrap hazard
        // as everywhere else message_index is compared.
        if (seq24_diff(message_index, s->reliable_window_start) >=
            (int32_t)(MCP_RELIABLE_WINDOW_SIZE / 2)) {
            uint32_t new_start = (message_index - MCP_RELIABLE_WINDOW_SIZE / 2) & MCP_SEQ24_MASK;
            // Walk the cleared range in wrap-safe steps instead of a
            // plain `for (m = old_start; m < new_start; ++m)`, which
            // silently does nothing (or the wrong thing) if new_start
            // wrapped below old_start numerically while still being
            // "ahead" in the circular space.
            uint32_t m = s->reliable_window_start;
            while (m != new_start) {
                s->reliable_recv_window[m % MCP_RELIABLE_WINDOW_SIZE] = false;
                m = (m + 1) & MCP_SEQ24_MASK;
            }
            s->reliable_window_start = new_start;
        }
        return true;
    }

    // Outside the window: either far in the past (a stale retransmit of
    // something already delivered and long since slid out) or
    // implausibly far in the future (protocol error / corrupt index).
    // Either way, don't hand it to the game layer.
    return false;
}

// Forward declaration — used inside handle_encapsulated() (CLIENT_DISCONNECT
// handling) before its full definition later in this file.
static void log_session_diagnostics(const mcp_rak_session_t* s, const char* reason);

// Forward declaration — deliver_ordered() below calls this once a packet
// is confirmed to be next-in-order (or doesn't need ordering at all).
static void handle_encapsulated(mcp_rak_session_manager_t* sm, mcp_rak_session_t* s,
                                const uint8_t* payload, size_t plen);

// =========================================================================
// RELIABLE_ORDERED delivery gate.
//
// RakNet's contract for an ordered channel: packets are handed to the
// application in the exact sequence they were SENT (by order_index),
// never in raw arrival order — plain UDP does not guarantee ordering
// even without any packet loss.
//
// This holds back a packet that arrives ahead of the channel's expected
// index, and replays the held queue in order as soon as the gap closes
// (either the missing packet arrives, or — for datagrams that were
// never ordered/reliable — there's nothing to wait for).
// =========================================================================
// True when this exact (channel, order_index, bytes) was already delivered.
static bool order_already_delivered(mcp_rak_session_t* s, uint8_t chan, uint32_t order_index,
                                    const uint8_t* payload, size_t plen) {
    if (!payload)
        return false;
    uint32_t h = reliable_payload_hash(payload, plen);
    for (uint32_t i = 0; i < MCP_ORDER_DELIVERED_SLOTS; ++i) {
        if (!s->order_delivered[i].used)
            continue;
        if (s->order_delivered[i].chan != chan)
            continue;
        if (s->order_delivered[i].index != order_index)
            continue;
        if (s->order_delivered[i].hash == h && s->order_delivered[i].len == plen)
            return true;
    }
    return false;
}

static void order_remember_delivered(mcp_rak_session_t* s, uint8_t chan, uint32_t order_index,
                                     const uint8_t* payload, size_t plen) {
    uint32_t i = s->order_delivered_next % MCP_ORDER_DELIVERED_SLOTS;
    s->order_delivered[i].chan = chan;
    s->order_delivered[i].index = order_index;
    s->order_delivered[i].hash = payload ? reliable_payload_hash(payload, plen) : 0;
    s->order_delivered[i].len = (uint32_t)plen;
    s->order_delivered[i].used = true;
    s->order_delivered_next = i + 1;
}

static void deliver_ordered(mcp_rak_session_manager_t* sm, mcp_rak_session_t* s, bool is_ordered,
                            uint32_t order_index, uint8_t order_channel, const uint8_t* payload,
                            size_t plen) {
    if (!is_ordered) {
        // UNRELIABLE / RELIABLE (unordered) — deliver immediately. Only
        // RELIABLE_ORDERED needs the gate.
        handle_encapsulated(sm, s, payload, plen);
        return;
    }

    uint8_t chan = order_channel & 0x1F;

    if (order_index != s->recv_order_index[chan]) {
        // Arrived ahead of what we're expecting on this channel — hold it
        // instead of delivering out of sequence.
        // order_index is also a 24-bit wire value — use the same wrap-safe
        // comparison as sequence number and reliable message index instead
        // of plain `<`, which breaks exactly at the 24-bit boundary the
        // same way documented in seq24_* above.
        if (seq24_less(order_index, s->recv_order_index[chan])) {
            // Normally a stale index = retransmit of something already
            // delivered, so drop it. Compare the bytes before believing
            // that: a client that keeps reusing ONE order index for every
            // packet (some stress testers do) would otherwise have all of
            // its traffic after the first packet discarded here, leaving
            // the session half-open with an empty log. Identical bytes =
            // real retransmit; different bytes = a new message wearing an
            // old index, so deliver it.
            if (order_already_delivered(s, chan, order_index, payload, plen)) {
                s->diag_order_duplicate++;
                return;
            }
            if (mcp_debug_enabled() && !s->diag_order_index_reuse_logged) {
                s->diag_order_index_reuse_logged = true;
                fprintf(stderr,
                        "[NET] WARNING: %u.%u.%u.%u:%u reuses ordered-channel "
                        "order indexes (got %u, expected %u). Delivering it "
                        "anyway; packet reordering protection is degraded for "
                        "this session.\n",
                        s->ip[0], s->ip[1], s->ip[2], s->ip[3], s->port, order_index,
                        s->recv_order_index[chan]);
            }
            s->diag_order_index_reuse++;
            order_remember_delivered(s, chan, order_index, payload, plen);
            // Re-anchor the channel on this index so the next packet is
            // compared against what we just accepted.
            s->recv_order_index[chan] = (order_index + 1) & MCP_SEQ24_MASK;
            s->recv_order_advanced_ms[chan] = mcp_utils_time_ms();
            handle_encapsulated(sm, s, payload, plen);
            return;
        }
        // Reject if this exact order_index is already sitting in the hold
        // buffer. A retransmit of a still-pending ordered packet must not
        // claim a SECOND slot for the same index — that wastes capacity
        // and, when the gap finally closes, delivers that payload to the
        // game layer twice. Same bytes = genuine duplicate; different
        // bytes = a new message reusing the index, which replaces the
        // held one.
        int hold_replace = -1;
        for (int k = 0; k < MCP_ORDER_HOLD_CAP; ++k) {
            if (!s->order_hold[chan][k].used)
                continue;
            if (s->order_hold[chan][k].order_index != order_index)
                continue;
            if (s->order_hold[chan][k].len == plen &&
                memcmp(s->order_hold[chan][k].data, payload, plen) == 0)
                return; // already holding these exact bytes
            hold_replace = k;
            break;
        }
        if (hold_replace >= 0) {
            uint8_t* copy = (uint8_t*)malloc(plen);
            if (copy) {
                memcpy(copy, payload, plen);
                free(s->order_hold[chan][hold_replace].data);
                s->order_hold[chan][hold_replace].data = copy;
                s->order_hold[chan][hold_replace].len = plen;
                s->order_hold[chan][hold_replace].stored_ms = mcp_utils_time_ms();
            }
            return;
        }
        bool stored = false;
        for (int k = 0; k < MCP_ORDER_HOLD_CAP; ++k) {
            if (!s->order_hold[chan][k].used) {
                uint8_t* copy = (uint8_t*)malloc(plen);
                if (!copy) {
                    // malloc failed — do NOT mark the slot used: a slot
                    // with used=true but data=NULL could never match on
                    // delivery (held_data would always be NULL) yet would
                    // never free up either, permanently wasting the slot.
                    // Simply drop this packet; its own retransmit will
                    // give us another chance to hold it once memory
                    // pressure clears.
                    break;
                }
                memcpy(copy, payload, plen);
                s->order_hold[chan][k].used = true;
                s->order_hold[chan][k].order_index = order_index;
                s->order_hold[chan][k].data = copy;
                s->order_hold[chan][k].len = plen;
                s->order_hold[chan][k].stored_ms = mcp_utils_time_ms();
                stored = true;
                // Diagnostics: track how full this ever gets.
                uint32_t used_now = 0;
                for (int kk = 0; kk < MCP_ORDER_HOLD_CAP; ++kk)
                    if (s->order_hold[chan][kk].used)
                        used_now++;
                if (used_now > s->diag_order_hold_peak)
                    s->diag_order_hold_peak = used_now;
                break;
            }
        }
        if (!stored) {
            // Buffer full (or malloc failed on the last free slot) — the
            // packet is counted but otherwise dropped. A disconnect log
            // can show whether ordered-channel backlog was a factor.
            s->diag_order_hold_full++;
        }
        return;
    }

    // This is exactly the packet the channel is waiting for — deliver it,
    // then drain any held packets that are now next in line.
    s->recv_order_index[chan] = (s->recv_order_index[chan] + 1) & MCP_SEQ24_MASK;
    s->recv_order_advanced_ms[chan] = mcp_utils_time_ms();
    order_remember_delivered(s, chan, order_index, payload, plen);
    handle_encapsulated(sm, s, payload, plen);

    bool advanced = true;
    while (advanced) {
        advanced = false;
        for (int k = 0; k < MCP_ORDER_HOLD_CAP; ++k) {
            if (s->order_hold[chan][k].used &&
                s->order_hold[chan][k].order_index == s->recv_order_index[chan]) {
                uint8_t* held_data = s->order_hold[chan][k].data;
                size_t held_len = s->order_hold[chan][k].len;
                // Record the HELD packet's own index, not the index of the
                // packet that just closed the gap.
                uint32_t held_index = s->order_hold[chan][k].order_index;
                s->order_hold[chan][k].used = false;
                s->order_hold[chan][k].data = NULL;
                s->recv_order_index[chan] = (s->recv_order_index[chan] + 1) & MCP_SEQ24_MASK;
                s->recv_order_advanced_ms[chan] = mcp_utils_time_ms();
                if (held_data) {
                    order_remember_delivered(s, chan, held_index, held_data, held_len);
                    handle_encapsulated(sm, s, held_data, held_len);
                    free(held_data);
                }
                advanced = true;
                break; // restart the scan — recv_order_index moved
            }
        }
    }
}

// =========================================================================
// Evict order_hold entries that have been waiting too long for their gap
// to close. Called from the per-session tick sweep alongside the
// split-slot timeout eviction. A held packet only ever gets stuck this
// way if the specific missing packet it's waiting on (and every one of
// ITS retransmits) never arrives — at that point the channel is
// permanently stalled unless something forces it to skip ahead, which
// this does by dropping the held backlog and re-syncing
// recv_order_index to resume from the next lowest still-held index (or
// leaving it as-is if nothing is held at all).
// =========================================================================
static void expire_order_holds(mcp_rak_session_t* s, uint64_t now) {
    for (int chan = 0; chan < 32; ++chan) {
        bool any_expired = false;
        for (int k = 0; k < MCP_ORDER_HOLD_CAP; ++k) {
            if (s->order_hold[chan][k].used && (now - s->order_hold[chan][k].stored_ms) > 10000) {
                any_expired = true;
                break;
            }
        }
        if (!any_expired)
            continue;

        // Something in this channel has been stuck long enough to give
        // up on. Free every expired slot. If the CHANNEL's own next
        // expected index (recv_order_index) is one of the ones just
        // freed, step forward exactly one — the same "drain" logic
        // deliver_ordered() already uses when a real packet arrives —
        // so any packet already waiting right behind it gets delivered
        // immediately instead of waiting out its own separate timeout.
        // This only ever unblocks the specific index that was actually
        // abandoned; anything the channel is waiting on that hasn't
        // reached 10s yet is left completely untouched.
        bool expected_was_freed = false;
        for (int k = 0; k < MCP_ORDER_HOLD_CAP; ++k) {
            if (s->order_hold[chan][k].used && (now - s->order_hold[chan][k].stored_ms) > 10000) {
                if (s->order_hold[chan][k].order_index == s->recv_order_index[chan]) {
                    // This shouldn't normally happen (a slot holding
                    // exactly the currently-expected index would have
                    // been delivered already by deliver_ordered's drain
                    // loop), but handle it defensively rather than assume.
                    expected_was_freed = true;
                }
                if (s->order_hold[chan][k].data)
                    free(s->order_hold[chan][k].data);
                s->order_hold[chan][k].used = false;
                s->order_hold[chan][k].data = NULL;
            }
        }
        if (expected_was_freed) {
            s->recv_order_index[chan] = (s->recv_order_index[chan] + 1) & MCP_SEQ24_MASK;
            s->recv_order_advanced_ms[chan] = mcp_utils_time_ms();
        }

        // The case expected_was_freed does NOT cover — a gap where the
        // missing packet (and every retransmit of it) was lost outright,
        // so nothing is even sitting in order_hold waiting for it. That's
        // invisible to the loop above (there's no slot to expire), but
        // it's exactly as capable of stalling this channel forever as the
        // case that loop does handle. Detect it directly: if this channel
        // hasn't advanced in over 10s AND there's at least one packet
        // held further ahead (proof something DID get sent after the gap
        // — the client isn't simply idle), the packet occupying
        // recv_order_index itself must be considered lost. Skip past it
        // so the channel can resume from whatever's next, rather than
        // waiting on an index that will never arrive.
        if ((now - s->recv_order_advanced_ms[chan]) > 10000) {
            bool something_waiting_ahead = false;
            for (int k = 0; k < MCP_ORDER_HOLD_CAP; ++k) {
                if (s->order_hold[chan][k].used) {
                    something_waiting_ahead = true;
                    break;
                }
            }
            if (something_waiting_ahead) {
                s->recv_order_index[chan] = (s->recv_order_index[chan] + 1) & MCP_SEQ24_MASK;
                s->recv_order_advanced_ms[chan] = now;
                s->diag_order_forced_skip++;
            }
        }
        // NOTE: if NOTHING is held ahead either, this channel simply has
        // no traffic right now — there's nothing to skip ahead TO, so
        // recv_order_index is correctly left exactly where it is. This
        // is not a stall; it's an idle ordered channel, which is normal
        // whenever the client isn't sending anything on it.
        // NOTE: the channel's expectation intentionally does NOT jump
        // past a gap left by a MISSING packet that was never held at
        // all (the common case — nothing arrived out of order because
        // nothing later has arrived yet either). There is nothing to
        // safely skip in that case: the missing packet's own retransmit
        // is still the correct way to eventually fill it, and skipping
        // ahead speculatively risks delivering a later packet before an
        // earlier one that's simply still in transit.
    }
}

// =========================================================================
// Handle an encapsulated application-layer packet from an established
// or connecting session. Called after the DATA_PACKET header is stripped.
// =========================================================================
static void handle_encapsulated(mcp_rak_session_manager_t* sm, mcp_rak_session_t* s,
                                const uint8_t* payload, size_t plen) {
    if (plen < 1)
        return;
    uint8_t pid = payload[0];
    uint8_t dgram[RAKLIB_MAX_MTU + 128];
    size_t dgram_len = 0;
    char ipStr[20];

    if (s->state == MCP_SESSION_STATE_CONNECTING_2) {
        // ---- CLIENT_CONNECT (0x09) ----
        if (pid == 0x09 && plen >= 17) {
            size_t i = 1;
            int64_t client_id = rb_i64_be(payload, plen, &i);
            int64_t send_ping = (int64_t)rb_u64_be(payload, plen, &i);
            s->client_id = client_id;

            // Reply: SERVER_HANDSHAKE (0x10).
            //
            // Real RakNet sends ConnectionRequestAccepted as
            // RELIABLE_ORDERED on channel 0, and this reply must go out
            // the same way. Unreliable means the client never ACKs it, so
            // ONE lost datagram is gone forever: the client sits waiting
            // for the handshake, gives up after ~10s of silence, and the
            // server keeps the half-open session until the 30s sweep
            // prints a recv_packets=1 / sent_packets=0 / TIMEOUT dump.
            // Wired, low-loss paths (and clean relays such as the
            // playit.gg tunnel, a clean server-to-server hop) rarely lose
            // it, which is why the failure only shows up on lossy links
            // (mobile CGNAT, WiFi, shared hosting panels). The
            // RELIABLE_ORDERED path means the client ACKs or NACKs it, the
            // NACK path resends from the recovery queue, and the
            // stale-retransmit sweep covers outright loss. Going through
            // the standard encapsulated send path ALSO feeds
            // diag_sent_packets/last_packet_sent_ms, so the disconnect
            // dump doesn't lie about the handshake phase.
            dgram_len = build_server_handshake(dgram, sizeof(dgram), s->ip, s->port, send_ping);
            if (dgram_len == 0 ||
                !mcp_rak_session_manager_send_encapsulated(sm, s->ip, s->port, dgram, dgram_len,
                                                           MCP_RELIABILITY_RELIABLE_ORDERED, 0)) {
                fprintf(stderr,
                        "[NET] WARNING: SERVER_HANDSHAKE for %u.%u.%u.%u:%u could "
                        "not be sent (build failed or socket send failed) — the "
                        "client will time out.\n",
                        s->ip[0], s->ip[1], s->ip[2], s->ip[3], s->port);
            }
            return;
        }

        // DIAGNOSTIC: anything else received while still in CONNECTING_2
        // is dropped with no log, no response, nothing. If the client is
        // retrying CLIENT_CONNECT with a slightly different payload shape
        // (e.g. an extra trailing byte some client builds add) it fails
        // the `plen >= 17` + pid check above and lands here instead,
        // which would show as recv_packets climbing while the server
        // stays completely silent — every retry silently missing the
        // 0x09 branch above.
        if (mcp_debug_enabled() && pid != 0x13) {
            fprintf(stderr,
                    "[RakLib][diag] Unhandled packet in CONNECTING_2: pid=0x%02x "
                    "plen=%zu from %u.%u.%u.%u:%u\n",
                    pid, plen, s->ip[0], s->ip[1], s->ip[2], s->ip[3], s->port);
        }

        // ---- CLIENT_HANDSHAKE (0x13) ----
        if (pid == 0x13) {
            size_t i = 1;
            // clientAddress: [ver][ip 4][port 2]
            uint8_t ver = rb_u8(payload, plen, &i);
            (void)ver;
            i += 4; // ip
            uint16_t srv_port = rb_u16_be(payload, plen, &i);
            (void)srv_port;

            // portChecking: srv_port must match bind_port (or disabled)
            // The reference server default: portChecking enabled
            if (srv_port == sm->bind_port || true /* portChecking off for MCPE */) {
                s->state = MCP_SESSION_STATE_CONNECTED;
                // Notify upper layer
                if (sm->instance && sm->instance->on_open_session) {
                    snprintf(ipStr, sizeof(ipStr), "%u.%u.%u.%u", s->ip[0], s->ip[1], s->ip[2],
                             s->ip[3]);
                    sm->instance->on_open_session(sm->instance->impl, ipStr, s->port, s->client_id);
                }
            }
            return;
        }

        // ---- CLIENT_DISCONNECT (0x15) ----
        // Handled on the RAW datagram path only: RakNet never encapsulates
        // it, and the game packet RemoveBlockPacket shares the id. During
        // the handshake a stray encapsulated 0x15 carries no game meaning
        // and is dropped with the other unhandled shapes below.
    }

    if (s->state == MCP_SESSION_STATE_CONNECTED) {
        // PING (0x00) is a RakNet-level keepalive. It does NOT mean the
        // client is actively playing — but it DOES mean the connection is
        // still alive.
        //
        // last_activity_ms is the CONNECTION-alive clock (what the timeout
        // sweep checks), and every datagram touches it — PINGs included —
        // exactly like RakLib's Connection::lastUpdate. An idle player
        // (AFK: no input, just keepalives) has a perfectly healthy
        // connection and must NOT be force-disconnected by the 30s sweep.
        //
        // Whether the client is actually still at the controls is tracked
        // separately by last_game_packet_received_ms (purely diagnostic),
        // so a zombie background session is still visible in the
        // disconnect log without ever kicking a live idle player.
        bool is_ping = (pid == 0x00);

        s->last_activity_ms = mcp_utils_time_ms();
        s->diag_datagrams_received++;
        s->is_active = true;
        if (!is_ping) {
            s->last_game_packet_received_ms = s->last_activity_ms;
        } else {
            s->last_ping_received_ms = s->last_activity_ms;
        }

        // ---- PING (0x00) — internal keep-alive ----
        if (is_ping && plen >= 9) {
            size_t i = 1;
            int64_t ping_id = (int64_t)rb_u64_be(payload, plen, &i);
            // Reply: PONG (0x03)
            size_t oi = 0;
            dgram[oi++] = 0x03;
            write_i64_be(dgram, &oi, ping_id);
            dgram_len = oi;
            uint8_t dp[64];
            size_t dp_len = mcp_rak_session_build_datagram(
                s, dp, sizeof(dp), dgram, dgram_len, MCP_RELIABILITY_UNRELIABLE, 0, false, 0, 0, 0);
            // Count this send (see sm_send_reply) so the disconnect dump
            // reflects keepalive traffic instead of always showing
            // sent_packets frozen at 0.
            if (dp_len > 0)
                sm_send_reply(sm, s, dp, dp_len, s->ip, s->port);
            return;
        }

        // ---- CLIENT_DISCONNECT (0x15) ----
        // Handled on the RAW datagram path only: RakNet never encapsulates
        // it, and the game packet RemoveBlockPacket shares the id, so an
        // encapsulated 0x15 from a connected session is a block removal,
        // not a teardown request.

        // ---- PONG (0x03): reply to OUR keepalive ping ----
        // Only the RTT matters. Previously this fell through to the game
        // layer as if it were a game packet, so a server keepalive reply
        // was handed to the packet decoder on every single idle ping.
        if (pid == 0x03 && plen >= 9) {
            size_t pi = 1;
            const int64_t id = (int64_t)rb_u64_be(payload, plen, &pi);
            const uint64_t pong_now = mcp_utils_time_ms();
            if (s->keepalive_ping_id != 0 && id == s->keepalive_ping_id &&
                pong_now >= s->keepalive_ping_sent_ms) {
                s->rtt_ms = (uint32_t)(pong_now - s->keepalive_ping_sent_ms);
                s->diag_keepalive_pongs++;
                s->keepalive_ping_id = 0;
                // Publish the fresh RTT to the main thread: rtt_ms itself
                // is RakLib-thread-owned, so this callback is the only
                // race-free channel a plugin-facing reader can rely on.
                if (sm->instance && sm->instance->on_ping_update) {
                    snprintf(ipStr, sizeof(ipStr), "%u.%u.%u.%u", s->ip[0], s->ip[1],
                             s->ip[2], s->ip[3]);
                    sm->instance->on_ping_update(sm->instance->impl, ipStr, s->port,
                                                 s->rtt_ms);
                }
            }
            return;
        }

        // ---- Any other packet → forward to game layer ----
        if (sm->instance && sm->instance->on_packet_receive) {
            sm->diag_game_fwd++;
            snprintf(ipStr, sizeof(ipStr), "%u.%u.%u.%u", s->ip[0], s->ip[1], s->ip[2], s->ip[3]);
            sm->instance->on_packet_receive(sm->instance->impl, ipStr, s->port, payload, plen);
        }
    }
}

// =========================================================================
// Handle a received DATA_PACKET (0x80..0x8F)
// =========================================================================
static void handle_data_packet(mcp_rak_session_manager_t* sm, mcp_rak_session_t* s,
                               const uint8_t* data, size_t len) {
    uint32_t seq;
    size_t payload_off;
    if (!decode_data_header(data, len, &seq, &payload_off))
        return;

    // Sequence-number / window logic (mirrors the reference server Session).
    // Wrap-safe circular comparison instead of plain int32_t relational
    // operators — see seq24_* above for why plain comparisons break
    // exactly at the 24-bit wrap boundary.
    if (s->last_recv_seq < 0) {
        // First datagram this session ever receives — its sequence number
        // need not be 0; different sessions/clients can start their
        // sequence counters anywhere. Accept whatever the first value is
        // and center the window on it, generating no NACKs for "missing"
        // numbers before it — there's nothing to recover, they were
        // simply never part of this session.
        s->last_recv_seq = (int32_t)seq; // stored only as a bit pattern now
        s->window_start = seq;           // will be re-centered below via diff==0 path
        // window_end must be centered too: leaving it at its init value
        // (MCP_SESSION_WINDOW_SIZE) while window_start jumps to the
        // client's actual first sequence number leaves a lopsided window
        // [seq, 2048) whenever the first seq is large. Center it the same
        // way every later slide does.
        s->window_end = (seq + MCP_SESSION_WINDOW_SIZE / 2) & MCP_SEQ24_MASK;
    } else {
        uint32_t last = (uint32_t)s->last_recv_seq & MCP_SEQ24_MASK;
        if (seq24_less(seq, s->window_start) || !seq24_less(seq, s->window_end)) {
            sm->diag_seq_drop++; // out of window — drop
            return;
        }
        (void)last;
    }
    uint32_t slot = seq % MCP_SESSION_WINDOW_SIZE;
    if (s->recv_window[slot]) {
        sm->diag_dup_drop++; // duplicate
        return;
    }

    uint32_t lastu = (uint32_t)s->last_recv_seq & MCP_SEQ24_MASK;
    int32_t diff = (s->last_recv_seq < 0) ? 1 : seq24_diff(seq, lastu);
    mcp_rak_session_queue_ack(s, seq);
    s->recv_window[slot] = true;

    if (diff != 1) {
        // Gap: queue NACKs for missing sequences.
        // Cap the gap span. A legitimate gap from real packet loss is at
        // most a handful of sequence numbers; a gap anywhere near
        // MCP_SESSION_WINDOW_SIZE would already have been rejected by the
        // window check above in normal operation, but guarding here too
        // means a single bad datagram can never force this loop to spin
        // for an unbounded number of iterations.
        if (diff > 0 && diff <= (int32_t)MCP_SESSION_WINDOW_SIZE) {
            // Walk the gap in 24-bit-wrap-safe steps instead of a plain
            // int32_t range — a gap that straddles the wrap boundary
            // (e.g. last=0xFFFFF0, seq=0x000005) must still generate
            // NACKs for 0xFFFFF1..0xFFFFFF, 0x000000..0x000004, which a
            // naive `for (m = last+1; m < seq; ++m)` over mismatched-sign
            // int32_t values would not visit correctly.
            uint32_t m = (lastu + 1) & MCP_SEQ24_MASK;
            for (int32_t step = 0; step < diff - 1; ++step) {
                uint32_t wslot = m % MCP_SESSION_WINDOW_SIZE;
                if (!s->recv_window[wslot])
                    mcp_rak_session_queue_nack(s, m);
                m = (m + 1) & MCP_SEQ24_MASK;
            }
        }
    }
    if (diff >= 1) {
        // The transport receive window clears the slots it slides over;
        // a slot only stays marked while its sequence number is inside
        // [window_start, window_end). Otherwise the first datagram whose
        // sequence number wraps back to an already-used slot (seq 2048,
        // the session's 2049th datagram, with MCP_SESSION_WINDOW_SIZE=2048
        // and `seq % 2048` picking the slot) collides with the stale mark
        // left by the session's first packet and is rejected as a
        // duplicate; every datagram after it collides the same way, and
        // since that rejection happens before diag_recv_packets++ /
        // last_packet_received_ms are updated, the session goes read-side
        // silent (no ACKs, no NACKs, no recovery pressure) until the
        // 30 s timeout reaps it.
        //
        // So the slots that just fell OUT of the window are cleared as it
        // slides forward — mirroring what reliable_index_accept() does
        // for its own window. A slot only stays legitimately "true"
        // while its sequence number is still inside
        // [window_start, window_end); anything that falls behind
        // window_start as the window advances must be reset so a later
        // datagram that happens to hash to the same slot isn't mistaken
        // for the old one.
        uint32_t old_start = s->window_start;
        uint32_t new_start = (seq - MCP_SESSION_WINDOW_SIZE / 2) & MCP_SEQ24_MASK;
        // The clear-ahead walk below is bounded. On a session's first
        // advance, old_start is still the init value 0 while new_start is
        // seq-1024 — numerically ~16.7 million slots away in the circular
        // 24-bit space — so an unbounded walk would spin ~16.7M times on
        // that one datagram (a hard multi-ms stall on the network path,
        // right in the middle of the handshake). The loop only ever needs
        // to clear the slots the window slides OVER (at most
        // MCP_SESSION_WINDOW_SIZE of them); anything farther is covered by
        // clearing the whole array.
        uint32_t fwd = (new_start - old_start) & MCP_SEQ24_MASK;
        if (fwd >= MCP_SESSION_WINDOW_SIZE) {
            memset(s->recv_window, 0, sizeof(s->recv_window));
        } else {
            uint32_t m = old_start;
            while (m != new_start) {
                s->recv_window[m % MCP_SESSION_WINDOW_SIZE] = false;
                m = (m + 1) & MCP_SEQ24_MASK;
            }
        }
        s->last_recv_seq = (int32_t)seq;
        s->window_start = new_start;
        s->window_end = (seq + MCP_SESSION_WINDOW_SIZE / 2) & MCP_SEQ24_MASK;
    }
    // Any datagram received refreshes the session's alive clock (RakNet
    // Connection::lastUpdate semantics). A client that only sends ACKs
    // and keepalives still proves its connection is up, so it must NOT
    // be reaped by the timeout sweep.
    s->last_activity_ms = mcp_utils_time_ms();
    s->is_active = true;
    s->diag_recv_packets++;
    s->last_packet_received_ms = mcp_utils_time_ms();
    const uint8_t* ptr = data + payload_off;
    size_t rem = len - payload_off;
    while (rem > 0) {
        const uint8_t* epayload;
        size_t eplen;
        bool done;
        bool has_split = false;
        uint32_t split_count = 0, split_index = 0;
        uint16_t split_id = 0;
        uint8_t reliability = 0;
        bool is_reliable = false;
        uint32_t message_index = 0;
        bool is_ordered = false;
        uint32_t order_index = 0;
        uint8_t order_channel = 0;

        size_t consumed = parse_encap_record(
            ptr, rem, &epayload, &eplen, &done, &has_split, &split_count, &split_id, &split_index,
            &reliability, &is_reliable, &message_index, &is_ordered, &order_index, &order_channel);
        if (consumed == 0 || done)
            break;

        // A fragmented message gets exactly ONE reliableMessageNumber for
        // the whole logical message — every physical fragment on the wire
        // carries that SAME index (fixed once, before splitting, in
        // RakNet's ReliabilityLayer::Send). So reliable_index_accept()'s
        // duplicate check must NOT run per fragment, before reassembly:
        // every fragment after the first shares the same message_index
        // and would be silently rejected as a duplicate — the split_slot
        // would sit forever short of slot->count, never complete, and be
        // evicted by the 10s stale-split sweep with the payload simply
        // gone (no error, no log — indistinguishable from network
        // silence). The check runs ONCE on the reassembled payload
        // instead (see the split-completion branch below), the point at
        // which "duplicate of an already-delivered message" is actually
        // the right question to ask.
        if (is_reliable && !has_split &&
            !reliable_index_accept(s, message_index, epayload, eplen)) {
            ptr += consumed;
            rem -= consumed;
            continue;
        }

        if (has_split && split_count > 0 && split_count <= MCP_MAX_SPLIT_SEGMENTS) {
            // Find the slot already tracking this split_id, or claim a
            // free one, or — if every slot is occupied by a DIFFERENT
            // split_id — evict only the least-recently-touched one. A new
            // split_id must never discard an unrelated split.
            mcp_split_store_t* slot = NULL;
            for (int si = 0; si < MCP_MAX_CONCURRENT_SPLITS; ++si) {
                if (s->split_slots[si].in_use && s->split_slots[si].split_id == split_id) {
                    slot = &s->split_slots[si];
                    break;
                }
            }
            if (!slot) {
                for (int si = 0; si < MCP_MAX_CONCURRENT_SPLITS; ++si) {
                    if (!s->split_slots[si].in_use) {
                        slot = &s->split_slots[si];
                        break;
                    }
                }
            }
            if (!slot) {
                // All slots occupied by distinct, still-incomplete splits —
                // evict the one that hasn't seen a fragment in the longest
                // time (almost certainly the stalest / most likely dead).
                int oldest = 0;
                for (int si = 1; si < MCP_MAX_CONCURRENT_SPLITS; ++si) {
                    if (s->split_slots[si].last_fragment_ms <
                        s->split_slots[oldest].last_fragment_ms)
                        oldest = si;
                }
                for (uint32_t k = 0; k < s->split_slots[oldest].count && k < MCP_MAX_SPLIT_SEGMENTS;
                     ++k) {
                    if (s->split_slots[oldest].segments[k]) {
                        free(s->split_slots[oldest].segments[k]);
                        s->split_slots[oldest].segments[k] = NULL;
                    }
                }
                s->diag_split_evicted++;
                slot = &s->split_slots[oldest];
                memset(slot, 0, sizeof(*slot));
            }

            // A fragment whose declared split_count disagrees with the count
            // the slot was created with would let segments land at indexes
            // past the bound every free path walks (all of them stop at
            // slot->count). Drop the fragment instead.
            if (slot->in_use && slot->count != split_count) {
                ptr += consumed;
                rem -= consumed;
                continue;
            }

            if (!slot->in_use) {
                // Freshly claimed slot — initialize for this split_id.
                memset(slot, 0, sizeof(*slot));
                slot->split_id = split_id;
                slot->count = split_count;
                slot->in_use = true;
                // Ordering info comes from the first fragment seen — every
                // fragment of one split packet shares the same
                // order_index/order_channel (the sender only allocates
                // one), so capturing it once here is correct.
                slot->is_ordered = is_ordered;
                slot->order_index = order_index;
                slot->order_channel = order_channel;
                // Same reasoning applies to reliability/message_index —
                // see the comment on these fields in Session.h.
                slot->is_reliable = is_reliable;
                slot->message_index = message_index;
                slot->started_ms = mcp_utils_time_ms();
                s->diag_split_active++;
            }
            slot->last_fragment_ms = mcp_utils_time_ms();

            // Store this fragment
            if (split_index < split_count && !slot->segments[split_index]) {
                slot->segments[split_index] = (uint8_t*)malloc(eplen);
                if (slot->segments[split_index]) {
                    memcpy(slot->segments[split_index], epayload, eplen);
                    slot->seg_sizes[split_index] = eplen;
                    slot->received++;
                }
            }

            // Check if all fragments received
            if (slot->received >= slot->count) {
                // This is the ONE correct place to apply the
                // reliable-message duplicate/staleness check for a
                // fragmented message — on the reassembled whole, exactly
                // once, matching RakNet's real semantics (one
                // reliableMessageNumber per logical message, assigned
                // before fragmentation). Skipping it above (via has_split)
                // and only checking here means a genuine retransmit of an
                // entire already-delivered split message is still
                // correctly recognized and dropped — the duplicate check
                // isn't lost, just moved to where the message it actually
                // describes exists as a whole.
                // Calculate total size
                size_t total = 0;
                for (uint32_t k = 0; k < slot->count; ++k) {
                    total += slot->seg_sizes[k];
                }

                // Concatenate all fragments FIRST, so the duplicate check
                // below can compare real bytes. Running it BEFORE
                // reassembly would pass a NULL payload, and
                // reliable_already_delivered() bails out on NULL — the
                // check would be effectively disabled and a retransmitted
                // split message handed to the game layer twice.
                uint8_t* reassembled = (total > 0) ? (uint8_t*)malloc(total) : NULL;
                if (total == 0) {
                    // Nothing to deliver (every segment empty) — just retire
                    // the slot below.
                } else if (reassembled) {
                    size_t off = 0;
                    for (uint32_t k = 0; k < slot->count; ++k) {
                        if (slot->segments[k]) {
                            memcpy(reassembled + off, slot->segments[k], slot->seg_sizes[k]);
                            off += slot->seg_sizes[k];
                        }
                    }
                    // The reliable-message duplicate/staleness check belongs
                    // here and only here for a fragmented message: see the
                    // long comment in reliable_index_accept(). Now that the
                    // whole message exists, the real bytes are available and
                    // a genuine retransmit of an already-delivered split is
                    // correctly recognized and dropped.
                    bool duplicate =
                        slot->is_reliable &&
                        !reliable_index_accept(s, slot->message_index, reassembled, total);
                    if (!duplicate) {
                        // Process the complete reassembled packet — through
                        // the same ordering gate as non-fragmented packets,
                        // using the ordering info captured from the first
                        // fragment.
                        deliver_ordered(sm, s, slot->is_ordered, slot->order_index,
                                        slot->order_channel, reassembled, total);
                    }
                    free(reassembled);
                }
                s->diag_split_completed++;

                // Clean up this slot only — every other in-flight split_id
                // for this session is untouched. The array bound guards the
                // walk in case slot->count ever disagrees with the stored
                // segment indexes.
                for (uint32_t k = 0; k < slot->count && k < MCP_MAX_SPLIT_SEGMENTS; ++k) {
                    if (slot->segments[k]) {
                        free(slot->segments[k]);
                        slot->segments[k] = NULL;
                    }
                }
                memset(slot, 0, sizeof(*slot));
            }
        } else {
            // Non-fragmented packet — process through the ordering gate.
            deliver_ordered(sm, s, is_ordered, order_index, order_channel, epayload, eplen);
        }

        ptr += consumed;
        rem -= consumed;
    }
}

// =========================================================================
// Detailed disconnect log. A bare "session closed" tells us nothing
// about what the reliability layer was actually doing at the moment of
// the kick. This surfaces every counter tracked above so a timeout can
// be correlated with, e.g., a recovery queue that was clearly saturated,
// an ordered channel stuck waiting on a gap, or a split reassembly that
// kept getting evicted — instead of guessing.
// =========================================================================
static void log_session_diagnostics(const mcp_rak_session_t* s, const char* reason) {
    // Reliability-layer statistics are forensics data, not console chatter:
    // they ride the debug-mode switch (settings.debug-mode in cursestone.yml)
    // like every other [NET] trace. Normal disconnects print nothing here.
    if (!mcp_debug_enabled())
        return;
    uint64_t now = mcp_utils_time_ms();
    uint32_t split_active_now = 0;
    for (int i = 0; i < MCP_MAX_CONCURRENT_SPLITS; ++i) {
        if (s->split_slots[i].in_use)
            split_active_now++;
    }
    uint32_t order_hold_active_now = 0;
    for (int c = 0; c < 32; ++c) {
        for (int k = 0; k < MCP_ORDER_HOLD_CAP; ++k) {
            if (s->order_hold[c][k].used)
                order_hold_active_now++;
        }
    }
    fprintf(
        stderr,
        "[NET] Session closed\n"
        "  ip=%u.%u.%u.%u:%u\n"
        "  reason=%s\n"
        "  elapsed_ms=%llu\n"
        "  since_last_packet_recv_ms=%llu\n"
        "  since_last_game_packet_recv_ms=%llu\n"
        "  since_last_ping_recv_ms=%llu\n"
        "  since_last_packet_sent_ms=%llu\n"
        "  recv_packets=%llu sent_packets=%llu\n"
        "  ack_received=%llu nack_received=%llu retransmits=%llu\n"
        "  datagrams_received=%llu since_last_ack_ms=%llu bytes_sent=%llu\n"
        "  recovery_occupied=%u recovery_peak=%u recovery_overwrites=%u (cap=%u)\n"
        "  inflight_peak=%u backpressure_drops=%u (cap=%u)\n"
        "  keepalive_pings=%u keepalive_pongs=%u rtt_ms=%u\n"
        "  split_active_now=%u split_completed=%llu split_expired=%u split_evicted=%u\n"
        "  split_refused=%u\n"
        "  order_hold_active_now=%u order_hold_peak=%u order_hold_full=%u order_duplicate=%u order_forced_skip=%u\n"
        "  order_index_reuse=%u duplicate_reliable_dropped=%u\n",
        s->ip[0], s->ip[1], s->ip[2], s->ip[3], s->port, reason,
        (unsigned long long)(now - s->start_time_ms),
        (unsigned long long)(now - s->last_packet_received_ms),
        (unsigned long long)(now - s->last_game_packet_received_ms),
        s->last_ping_received_ms ? (unsigned long long)(now - s->last_ping_received_ms) : 0ULL,
        (unsigned long long)(now - s->last_packet_sent_ms),
        (unsigned long long)s->diag_recv_packets, (unsigned long long)s->diag_sent_packets,
        (unsigned long long)s->diag_ack_received, (unsigned long long)s->diag_nack_received,
        (unsigned long long)s->diag_retransmits, (unsigned long long)s->diag_datagrams_received,
        (unsigned long long)(now - s->last_ack_received_ms), (unsigned long long)s->diag_bytes_sent,
        s->diag_recovery_occupied, s->diag_recovery_peak, s->diag_recovery_overwrites,
        (unsigned)MCP_RECOVERY_CAP, s->diag_inflight_peak, s->diag_backpressure_drops,
        (unsigned)MCP_MAX_INFLIGHT_RELIABLE, s->diag_keepalive_pings, s->diag_keepalive_pongs,
        s->rtt_ms, split_active_now, (unsigned long long)s->diag_split_completed,
        s->diag_split_expired, s->diag_split_evicted, s->diag_split_refused,
        order_hold_active_now,
        s->diag_order_hold_peak, s->diag_order_hold_full, s->diag_order_duplicate,
        s->diag_order_forced_skip, s->diag_order_index_reuse, s->diag_duplicate_dropped);
}

// =========================================================================
// Handle ACK (0xc0): remove from recovery queue
// =========================================================================
static void handle_ack(mcp_rak_session_t* s, const uint8_t* data, size_t len) {
    if (len < 3)
        return;
    s->diag_ack_received++;
    // An ACK is proof of life: the client is still receiving and
    // answering. The rest of this file documents last_activity_ms as
    // "touched by EVERY received datagram — game packets, keepalive PINGs
    // and ACK/NACKs alike", but ACK/NACK datagrams never touched it, so a
    // client that was busy acking chunk data and not sending game packets
    // could still be reaped by the timeout sweep. Make the code match the
    // contract.
    const uint64_t now_ack = mcp_utils_time_ms();
    s->diag_datagrams_received++;
    s->last_packet_received_ms = now_ack;
    s->last_activity_ms = now_ack;
    s->last_ack_received_ms = now_ack;
    size_t i = 1;
    uint16_t count = rb_u16_be(data, len, &i);
    for (uint16_t k = 0; k < count && i < len; ++k) {
        uint8_t record_type = data[i++];
        if (i + 3 > len)
            break;
        uint32_t lo = rb_u24_le(data, len, &i);
        uint32_t hi = lo;
        if (record_type == 0x00) { // range
            if (i + 3 > len)
                break;
            hi = rb_u24_le(data, len, &i);
        }
        // SECURITY: a corrupt or malicious ACK can claim an enormous
        // range (e.g. lo=0, hi=0xFFFFFF). Without a cap, the loop below
        // can iterate billions of times, hanging the RakLib thread for
        // seconds — which then starves every session on the server,
        // looking exactly like a timeout/disconnect to players. Real
        // ACK ranges only ever cover recently-sent sequence numbers,
        // which can never span more than the recovery window.
        if (hi < lo || (hi - lo) >= MCP_RECOVERY_CAP)
            continue;
        for (uint32_t seq = lo; seq <= hi; ++seq) {
            uint32_t slot = seq % MCP_RECOVERY_CAP;
            if (s->recovery[slot].data && s->recovery[slot].seq == seq) {
                free(s->recovery[slot].data);
                s->recovery[slot].data = NULL;
                s->recovery[slot].len = 0;
                if (s->diag_recovery_occupied > 0)
                    s->diag_recovery_occupied--;
            }
        }
    }
    // ACKs refresh the alive clock too: they prove the client is still
    // on the other end (same rule as every other packet).
    s->last_activity_ms = mcp_utils_time_ms();
}
// =========================================================================
// Handle NACK (0xa0): retransmit from recovery
// =========================================================================
static void handle_nack(mcp_rak_session_manager_t* sm, mcp_rak_session_t* s, const uint8_t* data,
                        size_t len) {
    if (len < 3)
        return;
    s->diag_nack_received++;
    s->diag_datagrams_received++;
    // Any NACK is loss evidence: arm the split-start pacer right away —
    // the loss is half an RTT old by the time this arrives, so the splits
    // that share its burst must already be spaced out.
    arm_split_pacer(s);
    size_t i = 1;
    uint16_t count = rb_u16_be(data, len, &i);
    for (uint16_t k = 0; k < count && i < len; ++k) {
        uint8_t record_type = data[i++];
        if (i + 3 > len)
            break;
        uint32_t lo = rb_u24_le(data, len, &i);
        uint32_t hi = lo;
        if (record_type == 0x00) {
            if (i + 3 > len)
                break;
            hi = rb_u24_le(data, len, &i);
        }
        // SECURITY: same unbounded-range hang as handle_ack() above.
        if (hi < lo || (hi - lo) >= MCP_RECOVERY_CAP)
            continue;
        for (uint32_t seq = lo; seq <= hi; ++seq) {
            uint32_t slot = seq % MCP_RECOVERY_CAP;
            if (s->recovery[slot].data && s->recovery[slot].seq == seq) {
                mcp_rak_session_manager_send(sm, s->recovery[slot].data, s->recovery[slot].len,
                                             s->ip, s->port);
                // A named fragment is a split packet parked in the
                // receiver's reassembly table until this resend lands —
                // hold new split starts so the table drains instead of
                // overflowing (see MCP_SPLIT_START_INTERVAL_MS).
                if (s->recovery[slot].split_id != 0xFFFF)
                    arm_split_pacer(s);
            }
        }
    }
    // NACKs refresh the alive clock too — same rule as ACKs.
    s->last_packet_received_ms = mcp_utils_time_ms();
    s->last_activity_ms = mcp_utils_time_ms();
}

// =========================================================================
// Handle unconnected (offline) packets
// =========================================================================
static void handle_unconnected(mcp_rak_session_manager_t* sm, const uint8_t* data, size_t len,
                               const uint8_t ip[4], uint16_t port, uint64_t now) {
    if (len < 1)
        return;
    uint8_t pid = data[0];
    uint8_t out[512];
    size_t out_len = 0;

    // ---- UNCONNECTED_PING (0x01) / PING_OPEN_CONNECTIONS (0x02) ----
    if (pid == 0x01 || pid == 0x02) {
        // Ping budget first: the pong is pure output (a ~90-byte reply for a
        // 17-byte request), so a ping storm must never reach the reply
        // builder. Over budget the request is answered with silence.
        if (!sm_allow_ping(sm, ip, now))
            return;
        if (len < 17) {
            note_handshake_drop(data, len, ip, port, "unconnected ping shorter than 17 bytes");
            return;
        }
        size_t pi = 1;
        uint64_t ping_time = rb_u64_be(data, len, &pi);
        out_len =
            build_unconnected_pong(out, sizeof(out), ping_time, sm->server_id, sm->server_name);
        // Count this reply (see sm_send_reply) so sends are visible in
        // the disconnect dump instead of always reporting 0.
        sm_send_reply(sm, NULL, out, out_len, ip, port);
        return;
    }

    // ---- OPEN_CONNECTION_REQUEST_1 (0x05) ----
    if (pid == 0x05) {
        // Handshake budget at the branch top: a 0x05 storm costs nothing
        // until it is inside its budget (decode, session lookup, reply).
        if (!sm_allow_handshake(sm, ip, now))
            return;
        uint8_t protocol;
        uint16_t mtu;
        if (!decode_ocr1(data, len, &protocol, &mtu)) {
            note_handshake_drop(data, len, ip, port,
                                "OPEN_CONNECTION_REQUEST_1 needs at least 18 bytes");
            return;
        }

        // Protocol check: MCPE 1.1.x clients use RakNet protocol 8.
        // A mismatching client is answered with IncompatibleProtocolVersion
        // (0x19 = protocol byte + magic + BE server id) so it stops retrying.
        if (protocol != RAKLIB_PROTOCOL) {
            size_t ii = 0;
            uint8_t inc[64];
            inc[ii++] = 0x19;
            inc[ii++] = RAKLIB_PROTOCOL;
            write_magic(inc, &ii);
            write_u64_be(inc, &ii, (uint64_t)sm->server_id);
            sm_send_reply(sm, NULL, inc, ii, ip, port);
            return;
        }

        mcp_rak_session_t* s = mcp_rak_session_manager_find(sm, ip, port);
        if (s && s->state > MCP_SESSION_STATE_CONNECTING_1) {
            // State downgrade guard: a duplicate/late OCR1 must not RESET
            // a session that has already progressed (CONNECTING_2/CONNECTED).
            // Resetting it on a lossy path — the client losing REPLY_2 and
            // restarting its handshake — silently tears down progress the
            // session has already made; its very next CLIENT_CONNECT /
            // CLIENT_HANDSHAKE then arrives at a session in the wrong
            // state and is silently ignored. A still-alive session instead
            // just gets a fresh REPLY_1 so the client can continue WITHOUT
            // losing state; only a dead session (silent >10s) is reset for
            // a new handshake attempt.
            uint64_t now = mcp_utils_time_ms();
            uint64_t last_seen = s->last_activity_ms > s->last_packet_received_ms
                                     ? s->last_activity_ms
                                     : s->last_packet_received_ms;
            if ((now - last_seen) <= 10000) {
                out_len = build_ocr1_reply(out, sizeof(out), sm->server_id, mtu);
                sm_send_reply(sm, s, out, out_len, ip, port);
                return;
            }
        }
        if (!s) {
            // Fresh session: per-IP new-session budget + concurrent-sessions
            // per IP first — session structs are the biggest allocation the
            // handshake path can trigger, so this is the gate that matters.
            if (!sm_allow_new_session(sm, ip, now)) {
                note_handshake_drop(data, len, ip, port,
                                    "session budget exhausted for OPEN_CONNECTION_REQUEST_1");
                return;
            }
            s = mcp_rak_session_manager_get_or_create(sm, ip, port);
            if (!s) {
                note_handshake_drop(data, len, ip, port,
                                    "no free session slot for OPEN_CONNECTION_REQUEST_1");
                return;
            }
        }
        // Cap by the SERVER's configured MTU as well as the global max.
        // The client probes with whatever it is willing to accept (usually
        // the full 1492), but the server may be sitting behind a path with a
        // smaller MTU — a VPS bridge, a VXLAN/overlay tunnel, WSL2 (1350).
        // Those send with the don't-fragment bit set, so a 1492-byte IP
        // packet is DROPPED rather than fragmented and no split ever
        // completes. Taking min(client, sm->mtu) is what makes the server
        // work on both a plain LAN and a hosted Linux box.
        if (sm->mtu && mtu > sm->mtu)
            mtu = sm->mtu;

        s->mtu = mtu;
        s->state = MCP_SESSION_STATE_CONNECTING_1;
        s->last_activity_ms = mcp_utils_time_ms();

        out_len = build_ocr1_reply(out, sizeof(out), sm->server_id, mtu);
        sm_send_reply(sm, s, out, out_len, ip, port);
        return;
    }

    // ---- OPEN_CONNECTION_REQUEST_2 (0x07) ----
    if (pid == 0x07) {
        if (!sm_allow_handshake(sm, ip, now))
            return;
        mcp_rak_session_t* s = mcp_rak_session_manager_find(sm, ip, port);
        uint16_t mtu;
        int64_t client_id;
        uint16_t srv_port;
        // Decode BEFORE creating anything: a malformed request must not
        // leave a ~hundreds-of-KB session behind (they are only reaped by
        // the 30 s timeout sweep).
        if (!decode_ocr2(data, len, &mtu, &client_id, &srv_port)) {
            note_handshake_drop(data, len, ip, port,
                                "OPEN_CONNECTION_REQUEST_2 too short to parse");
            return;
        }
        if (!s) {
            // Can create fresh if state was lost — same budget gates as 0x05.
            if (!sm_allow_new_session(sm, ip, now)) {
                note_handshake_drop(data, len, ip, port,
                                    "session budget exhausted for OPEN_CONNECTION_REQUEST_2");
                return;
            }
            s = mcp_rak_session_manager_get_or_create(sm, ip, port);
            if (!s) {
                note_handshake_drop(data, len, ip, port,
                                    "no free session slot for OPEN_CONNECTION_REQUEST_2");
                return;
            }
        }

        // Clamp MTU like the reference server, then cap it by the server's own configured
        // MTU (see the OCR1 handler for why): the client asking for 1492
        // does not make 1492 safe on every path.
        if (mtu > RAKLIB_MAX_MTU)
            mtu = RAKLIB_MAX_MTU;
        if (sm->mtu && mtu > sm->mtu)
            mtu = sm->mtu;
        if (mtu < RAKLIB_MIN_MTU)
            mtu = RAKLIB_MIN_MTU;

        // State downgrade guard: same as the OCR1 handler — a
        // duplicate/retransmitted OCR2 must not reset a session that is
        // already in CONNECTING_2 or CONNECTED (an unconditional
        // state=CONNECTING_2 assignment would clobber a live session).
        // Reply so the client can proceed, keep the state.
        if (s->state != MCP_SESSION_STATE_UNCONNECTED &&
            s->state != MCP_SESSION_STATE_CONNECTING_1) {
            uint64_t now = mcp_utils_time_ms();
            uint64_t last_seen = s->last_activity_ms > s->last_packet_received_ms
                                     ? s->last_activity_ms
                                     : s->last_packet_received_ms;
            if ((now - last_seen) <= 10000) {
                out_len = build_ocr2_reply(out, sizeof(out), sm->server_id, ip, port, mtu);
                sm_send_reply(sm, s, out, out_len, ip, port);
                return;
            }
        }

        s->mtu = mtu;
        s->client_id = client_id;
        s->state = MCP_SESSION_STATE_CONNECTING_2;
        s->last_activity_ms = mcp_utils_time_ms();

        out_len = build_ocr2_reply(out, sizeof(out), sm->server_id, ip, port, mtu);
        sm_send_reply(sm, s, out, out_len, ip, port);
        return;
    }

    // ---- Everything else → raw packet callback ----
    if (sm->instance && sm->instance->on_raw_packet) {
        char ipStr[20];
        snprintf(ipStr, sizeof(ipStr), "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
        sm->instance->on_raw_packet(sm->instance->impl, ipStr, port, data, len);
    }
}

// =========================================================================
// Flush per-session ACK + NACK
// =========================================================================
static void flush_ack_nack(mcp_rak_session_manager_t* sm, mcp_rak_session_t* s) {
    uint32_t mins[64], maxs[64];

    size_t na = mcp_rak_session_drain_ack_queue(s, mins, maxs, 64);
    if (na > 0) {
        uint8_t ackBuf[512];
        size_t alen = build_ack_pkt(ackBuf, sizeof(ackBuf), mins, maxs, na, false);
        if (alen > 0)
            mcp_rak_session_manager_send(sm, ackBuf, alen, s->ip, s->port);
    }

    size_t nn = mcp_rak_session_drain_nack_queue(s, mins, maxs, 64);
    if (nn > 0) {
        uint8_t nackBuf[512];
        size_t nlen = build_ack_pkt(nackBuf, sizeof(nackBuf), mins, maxs, nn, true);
        if (nlen > 0)
            mcp_rak_session_manager_send(sm, nackBuf, nlen, s->ip, s->port);
    }
}

// =========================================================================
// Retransmit recovery entries that have been silent for too long
//
// Three properties, all aimed at the same failure — ONE stalled client
// soaking the single network thread that every player shares:
//
//  * a session with nothing in flight skips the 4096-slot scan entirely
//    (82k useless iterations/tick at 20 idle players otherwise);
//  * each entry backs off exponentially (5s, 10s, 20s, 40s) instead of
//    being retried at the same rate forever;
//  * the budget is GLOBAL for the whole tick (MCP_RETRANSMIT_MAX_PER_TICK)
//    and per session on top of that (MCP_RETRANSMIT_MAX_PER_SESSION), so a
//    session that never acknowledges can never starve the others.
// =========================================================================
static void retransmit_stale(mcp_rak_session_manager_t* sm, mcp_rak_session_t* s,
                             size_t* global_budget) {
    if (s->diag_recovery_occupied == 0)
        return;
    if (!global_budget || *global_budget == 0)
        return;

    uint64_t now = mcp_utils_time_ms();
    size_t sent_this_session = 0;
    for (size_t k = 0; k < MCP_RECOVERY_CAP; ++k) {
        if (*global_budget == 0)
            break;
        if (sent_this_session >= MCP_RETRANSMIT_MAX_PER_SESSION)
            break;
        mcp_send_slot_t* slot = &s->recovery[k];
        if (!slot->data)
            continue;

        uint64_t interval = MCP_RETRANSMIT_BASE_MS;
        for (uint8_t i = 0; i < slot->retries && interval < MCP_RETRANSMIT_MAX_MS; ++i)
            interval *= 2;
        if (interval > MCP_RETRANSMIT_MAX_MS)
            interval = MCP_RETRANSMIT_MAX_MS;
        if ((now - slot->send_time_ms) <= interval)
            continue;

        mcp_rak_session_manager_send(sm, slot->data, slot->len, s->ip, s->port);
        slot->send_time_ms = now;
        if (slot->retries < 255)
            slot->retries++;
        s->diag_retransmits++;
        // The timer path means the loss was never NACKed (the NACK itself
        // was lost, or the client only noticed the gap late) — the split
        // packet this fragment belongs to has been stuck in the receiver's
        // table the whole time, so hold new split starts while it clears.
        if (slot->split_id != 0xFFFF)
            arm_split_pacer(s);
        ++sent_this_session;
        --(*global_budget);
    }
}

// =========================================================================
// Main tick
// =========================================================================
void mcp_rak_session_manager_tick(mcp_rak_session_manager_t* sm) {
    if (!sm || sm->socket.fd < 0)
        return;

    uint8_t buf[RAKLIB_MAX_MTU + 8];
    uint8_t ip[4];
    uint16_t port;

    sm->tick_id++;

    // Drain datagrams until the socket runs dry. The cap only bounds the
    // pathological case: past the pacing gate a dropped datagram costs one
    // recv syscall (~1.5 us), so 16384 is at most ~25 ms of one tick UNDER
    // sustained flood and costs nothing otherwise (the loop breaks on
    // EAGAIN the moment the queue is empty). The cap must sit IN FRONT of
    // the flood, not behind it: the 4 MB rcvbuf absorbs tens of thousands
    // of queued flood datagrams, and a cap of 512 per tick would leave the
    // honest player's keepalives sitting behind them for whole seconds —
    // long enough for the timeout sweep to reap live players while the
    // gate never even saw their packets.
#define MCP_SM_DRAIN_MAX 16384
    uint32_t drain_count = 0;
    for (int n = 0; n < MCP_SM_DRAIN_MAX; ++n) {
        ssize_t r = mcp_udp_socket_recv(&sm->socket, buf, sizeof(buf), ip, &port);
        if (r <= 0)
            break;
        ++drain_count;
        if (r < 1)
            continue;

        const uint64_t now = mcp_utils_time_ms();

        // Per-endpoint pacing gate: paced sources and sources over their
        // sweep budget are dropped before ANY parsing or dispatch. See the
        // traffic pacing block comment in SessionManager.h.
        if (!sm_ep_gate(sm, ip, port, now))
            continue;

        uint8_t pid = buf[0];

        if (pid >= 0x80 && pid <= 0x8F) {
            sm->diag_data_pkts++;
            // DATA_PACKETs are looked up with find(), never get_or_create():
            // a connected DATA_PACKET should only arrive for a session that
            // already completed the handshake. get_or_create would recreate
            // zombie sessions for in-flight retransmits arriving after a
            // client disconnect.
            mcp_rak_session_t* s = mcp_rak_session_manager_find(sm, ip, port);
            if (s)
                handle_data_packet(sm, s, buf, (size_t)r);
            // else: stale packet from a dead session — ignore silently
        } else if (pid == 0xc0 || pid == 0xc1 || pid == 0xc2 || pid == 0xc3) {
            // ACK
            mcp_rak_session_t* s = mcp_rak_session_manager_find(sm, ip, port);
            if (s) {
                handle_ack(s, buf, (size_t)r);
                // ACKs freed recovery slots — replay anything the
                // inflight ceiling deferred.
                session_backlog_flush(sm, s);
            }
        } else if (pid == 0xa0 || pid == 0xa1 || pid == 0xa2 || pid == 0xa3) {
            // NACK
            mcp_rak_session_t* s = mcp_rak_session_manager_find(sm, ip, port);
            if (s)
                handle_nack(sm, s, buf, (size_t)r);
        } else if (pid == 0x15) {
            // RakNet CLIENT_DISCONNECT is a BARE datagram — it never rides
            // a DATA_PACKET. The game packet RemoveBlockPacket shares the
            // 0x15 id, so anything arriving inside a DATA_PACKET is a block
            // removal and must reach the game layer through the normal
            // encapsulated path; only this raw shape ends a session.
            mcp_rak_session_t* s = mcp_rak_session_manager_find(sm, ip, port);
            if (s) {
                if (sm->instance && sm->instance->on_close_session) {
                    char ipStr[20];
                    snprintf(ipStr, sizeof(ipStr), "%u.%u.%u.%u", s->ip[0], s->ip[1],
                             s->ip[2], s->ip[3]);
                    sm->instance->on_close_session(sm->instance->impl, ipStr, s->port,
                                                   "client disconnect");
                }
                s->is_disconnecting = true;
            }
        } else {
            // Offline / unconnected packets
            sm->diag_unconn_pkts++;
            handle_unconnected(sm, buf, (size_t)r, ip, port, now);
        }
    }

    // Per-session post-tick: ACK/NACK flush + retransmit + timeout sweep
    uint64_t now = mcp_utils_time_ms();
    sm->last_drain_count = drain_count;

    // Traffic pacing second sweep: evict idle table entries, decay quiet
    // strikes, reclaim the eviction headroom a rotating-port scan consumed.
    if (sm->traffic.enabled && (sm->tick_id % MCP_TRAFFIC_SWEEP_TICKS) == 0)
        traffic_sweep(sm, now);

    // One pacing health line per second in debug mode: how much traffic the
    // sweep saw and where the gate spent its drops. This is how an operator
    // confirms the budgets are doing the work (and how this file's own
    // flood drill was tuned).
    if (mcp_debug_enabled() && sm->traffic.enabled &&
        (sm->tick_id % MCP_TRAFFIC_SWEEP_TICKS) == 0) {
        fprintf(stderr,
                "[NET] pacing-diag drained=%u data=%llu unconn=%llu "
                "paced=%llu budget=%llu untracked=%llu seqdrop=%llu dupdrop=%llu "
                "gamefwd=%llu tick=%uus pause=%uus sessions=%zu\n",
                sm->last_drain_count, (unsigned long long)sm->diag_data_pkts,
                (unsigned long long)sm->diag_unconn_pkts,
                (unsigned long long)sm->diag_gate_paced,
                (unsigned long long)sm->diag_gate_budget,
                (unsigned long long)sm->diag_untracked,
                (unsigned long long)sm->diag_seq_drop,
                (unsigned long long)sm->diag_dup_drop,
                (unsigned long long)sm->diag_game_fwd,
                sm->diag_tick_us, sm->diag_pause_us, sm->session_count);
    }

    // ONE retransmit budget for the whole tick, shared by every session.
    size_t retransmit_budget = MCP_RETRANSMIT_MAX_PER_TICK;
    for (size_t i = 0; i < sm->session_count;) {
        mcp_rak_session_t* s = sm->sessions[i];

        flush_ack_nack(sm, s);
        retransmit_stale(sm, s, &retransmit_budget);
        // Safety-net replay: covers capacity freed outside the ACK branch
        // (e.g. retransmit-path bookkeeping) and sessions whose ACKs are
        // coalesced into datagrams processed before this sweep.
        session_backlog_flush(sm, s);

        // Publish the link's drain state so the chunk feed can stop
        // pushing at a saturated link (a client that is not draining —
        // high RTT, phone on a bad Wi-Fi hop — would otherwise queue
        // every chunk in the backlog until the memory wall). Congested
        // means: payloads are deferred in the backlog, or the un-ACKed
        // datagram count sits at the replay watermark.
        {
            const bool congested =
                s->backlog_count > 0 ||
                s->diag_recovery_occupied >= MCP_BACKLOG_FLUSH_WATERMARK;
            if (congested != s->link_congested) {
                s->link_congested = congested;
                if (sm->instance && sm->instance->on_link_congestion) {
                    char ipStr[24];
                    snprintf(ipStr, sizeof(ipStr), "%u.%u.%u.%u", s->ip[0], s->ip[1], s->ip[2],
                             s->ip[3]);
                    sm->instance->on_link_congestion(sm->instance->impl, ipStr, s->port,
                                                     congested);
                }
            }
        }

        // Publish the ordered-loss counter the same on-change way: a
        // dropped ordered payload is never re-requested by the client,
        // so the player layer re-streams the view when this counter
        // moves. Firing only on change keeps the callback silent during
        // normal streaming.
        if (s->diag_ordered_dropped != s->last_ordered_dropped_published) {
            s->last_ordered_dropped_published = s->diag_ordered_dropped;
            if (sm->instance && sm->instance->on_ordered_drops) {
                char ipStr[24];
                snprintf(ipStr, sizeof(ipStr), "%u.%u.%u.%u", s->ip[0], s->ip[1], s->ip[2],
                         s->ip[3]);
                sm->instance->on_ordered_drops(sm->instance->impl, ipStr, s->port,
                                               s->diag_ordered_dropped);
            }
        }

        // Split-start pacer recovery: once the link has gone
        // MCP_SPLIT_PACER_QUIET_MS without a fresh loss signal (NACK
        // naming a split fragment, split retransmit), the stream returns
        // to full speed.
        if (s->split_pacer_armed && now - s->last_split_arm_ms > MCP_SPLIT_PACER_QUIET_MS)
            s->split_pacer_armed = false;

        // Split-packet reassembly buffers that have waited more than 10s
        // for a missing fragment are evicted: a permanently-lost fragment
        // (the retransmit itself lost, or the sender gone) would otherwise
        // leave `in_use` set forever, holding every fragment received so
        // far in memory — this doesn't cause a disconnect by itself, but
        // it's unbounded per-session state that should never persist
        // longer than a couple of RTTs. Order-hold entries stuck waiting
        // for a gap that will never close are evicted as well
        // (expire_order_holds).
        expire_order_holds(s, now);

        // Evict any incomplete split-packet reassembly slot that has been
        // waiting more than 10s for a missing fragment: a permanently-lost
        // fragment (the retransmit itself lost, or the sender gone) would
        // otherwise leave a slot occupied forever, holding every fragment
        // received so far in memory for no reason. Only the slot(s) that
        // actually timed out are evicted — every other in-flight split_id
        // for this session is left untouched.
        for (int si = 0; si < MCP_MAX_CONCURRENT_SPLITS; ++si) {
            if (s->split_slots[si].in_use && (now - s->split_slots[si].started_ms) > 10000) {
                for (uint32_t k = 0; k < s->split_slots[si].count && k < MCP_MAX_SPLIT_SEGMENTS;
                     ++k) {
                    if (s->split_slots[si].segments[k]) {
                        free(s->split_slots[si].segments[k]);
                        s->split_slots[si].segments[k] = NULL;
                    }
                }
                memset(&s->split_slots[si], 0, sizeof(s->split_slots[si]));
                s->diag_split_expired++;
            }
        }

        s->is_active = false;

        // Timeout (5s — MCP_SESSION_TIMEOUT_MS).
        // last_activity_ms is refreshed by EVERY received datagram — game
        // packets, keepalive PINGs and ACK/NACKs alike — so the sweep only
        // removes sessions whose connection is genuinely dead (no datagram
        // at all for the whole window). The 2s keepalive ping keys off the
        // client's receive-silence, so an AFK player answering pongs
        // refreshes last_activity_ms twice per window and is never kicked;
        // a dead client answers nothing and is reaped at 5s.
        bool should_remove =
            s->is_disconnecting || mcp_rak_session_is_timed_out(s, now, MCP_SESSION_TIMEOUT_MS);

        // ---- Server keepalive + liveness instrumentation ---------------
        // A session that has had nothing to say for MCP_KEEPALIVE_PING_MS
        // gets a PING and, when the PONG comes back, a real RTT. That is
        // the only thing that separates "the client died" from "the client
        // is alive but its uplink is drowning in our chunk data". The
        // health line prints while it is happening, not 30 seconds later
        // in a disconnect dump.
        if (s->state == MCP_SESSION_STATE_CONNECTED &&
            (now - s->last_activity_ms) >= MCP_KEEPALIVE_PING_MS &&
            (now - s->keepalive_ping_sent_ms) >= MCP_KEEPALIVE_PING_MS) {
            const int64_t ping_id =
                (int64_t)now ^ ((int64_t)s->port << 32) ^ (int64_t)MCP_KEEPALIVE_PING_ID_BASE;
            uint8_t dgram[32];
            size_t oi = 0;
            dgram[oi++] = 0x00; // PING
            write_i64_be(dgram, &oi, ping_id);
            uint8_t dp[64];
            size_t dp_len = mcp_rak_session_build_datagram(
                s, dp, sizeof(dp), dgram, oi, MCP_RELIABILITY_UNRELIABLE, 0, false, 0, 0, 0);
            if (dp_len > 0 &&
                sm_send_reply(sm, s, dp, dp_len, s->ip, s->port) > 0) {
                s->diag_keepalive_pings++;
                s->keepalive_ping_sent_ms = now;
                s->keepalive_ping_id = ping_id;
            }
        }
        if (!should_remove && (now - s->last_health_log_ms) >= MCP_KEEPALIVE_PING_MS) {
            s->last_health_log_ms = now;
            // Only flag what is actually wrong: data we sent is still not
            // acknowledged, or the client has gone completely silent.
            // "No ACK for 5s" on its own is normal for an idle player
            // (it has nothing reliable in flight to acknowledge), so it
            // is printed, not treated as a fault.
            if ((s->diag_recovery_occupied > 0 ||
                 (now - s->last_activity_ms) > MCP_KEEPALIVE_PING_MS) &&
                mcp_debug_enabled()) {
                fprintf(stderr,
                        "[NET] health %u.%u.%u.%u:%u inflight=%u/%u "
                        "backlog=%u congested=%d pacer=%d nextsplit=%llums "
                        "backpressure_drops=%u since_last_datagram=%llums "
                        "since_last_ack=%llums rtt=%ums retransmits=%llu "
                        "keepalive=%u/%u\n",
                        s->ip[0], s->ip[1], s->ip[2], s->ip[3], s->port, s->diag_recovery_occupied,
                        (unsigned)MCP_MAX_INFLIGHT_RELIABLE, s->backlog_count,
                        (int)s->link_congested, (int)s->split_pacer_armed,
                        (unsigned long long)s->next_split_start_ms, s->diag_backpressure_drops,
                        (unsigned long long)(now - s->last_packet_received_ms),
                        (unsigned long long)(now - s->last_ack_received_ms), s->rtt_ms,
                        (unsigned long long)s->diag_retransmits, s->diag_keepalive_pongs,
                        s->diag_keepalive_pings);
            }
        }
        if (should_remove) {
            // Only call on_close_session for timeout — NOT for disconnect
            // (the disconnect handler already called it when 0x15 arrived).
            if (!s->is_disconnecting && sm->instance && sm->instance->on_close_session) {
                log_session_diagnostics(s, "TIMEOUT");
                char ipStr[20];
                snprintf(ipStr, sizeof(ipStr), "%u.%u.%u.%u", s->ip[0], s->ip[1], s->ip[2],
                         s->ip[3]);
                sm->instance->on_close_session(sm->instance->impl, ipStr, s->port, "timeout");
            }
            sm_teardown_at(sm, i);
        } else {
            ++i;
        }
    }
}
