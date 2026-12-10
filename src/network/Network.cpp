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
// Network.cpp — top-level network manager implementation.
//
// Receives raw bytes from RakLibInterface, decodes BatchPacket,
// dispatches sub-packets to the appropriate Player.
#include "Network.h"
#include "../Server.h"
#include "../Player.h"
#include "../utils/Utils.h"
#include "../utils/MainLogger.hpp"
#include "../diagnostics/Diagnostics.h"
#include "../diagnostics/DiagnosticEngine.h"
#include "protocol/BatchPacket.h"
#include "protocol/LoginPacket.h"
#include "protocol/DataPacket.h"
#include "protocol/PacketPool.h"
#include "../event/EventManager.h"
#include "../event/player/PlayerCreationEvent.h"

#include <sstream>
#include <iostream>

namespace cursestone {
namespace network {

void Network::registerInterface(std::unique_ptr<SourceInterface> iface) {
    std::string name = iface->getName();
    nameToIndex_[name] = interfaces_.size();
    interfaces_.push_back(std::move(iface));
}

SourceInterface* Network::getInterface(const std::string& name) {
    auto it = nameToIndex_.find(name);
    if (it == nameToIndex_.end())
        return nullptr;
    return interfaces_[it->second].get();
}

AdvancedSourceInterface* Network::getInterfaceAdvanced(const std::string& name) {
    auto it = nameToIndex_.find(name);
    if (it == nameToIndex_.end())
        return nullptr;
    return dynamic_cast<AdvancedSourceInterface*>(interfaces_[it->second].get());
}

static std::string sessionKey(const std::string& ip, uint16_t port) {
    std::ostringstream o;
    o << ip << ':' << port;
    return o.str();
}

void Network::onSessionOpen(const std::string& ip, uint16_t port, int64_t clientId) {
    (void)clientId;
    if (isBlocked(ip)) {
        if (auto* raklib = getRakLib())
            raklib->closeSession(ip, port, "blocked");
        return;
    }
    // Don't create the Player yet — wait for the LoginPacket (the reference server semantics).
    // The actual session creation happens in processIncoming when we see the
    // first packet that looks like a LoginPacket (raw or wrapped in Batch).
}

void Network::onSessionClose(const std::string& ip, uint16_t port, const std::string& reason) {
    std::string key = sessionKey(ip, port);
    auto it = sessions_.find(key);
    if (it != sessions_.end()) {
        // Lock the weak_ptr to get a safe shared_ptr. If the Player was
        // already destroyed by the main thread, lock() returns nullptr
        // and we skip the close() call (it would be a use-after-free).
        auto sp = it->second.lock();
        sessions_.erase(it);
        if (sp) {
            sp->close(reason);
        }
    }
}

void Network::processIncoming(const std::string& ip, uint16_t port, const uint8_t* data,
                              size_t len) {
    if (isBlocked(ip) || !data || len == 0)
        return;

    (void)server_; // adv logging removed

    uint8_t pid = data[0];

    // Packet debug logging disabled to keep console clean.
    // Only log errors (malformed packets, etc.).

    // 1.1.x clients carry every game packet inside the 0xfe zlib batch.
    if (pid == protocol::BATCH_PACKET) {
        protocol::BatchPacket bp;
        if (!bp.decode(data + 1, len - 1)) {
            // Log first bytes of compressed data for debugging
            char hex[128] = {0};
            const uint8_t* cd = data + 1;
            size_t cdlen = len - 1;
            if (cdlen > 4) {
                for (size_t i = 0; i < cdlen && i < 32; ++i)
                    snprintf(hex + i * 3, 4, "%02x ", cd[i]);
                utils::MainLogger::get().warn("Malformed BatchPacket from " + ip +
                                              " (compressedLen=" + std::to_string(cdlen) +
                                              " firstBytes: " + hex + ")");
            } else {
                utils::MainLogger::get().warn("Malformed BatchPacket from " + ip + " (too short)");
            }
            if (auto* r = getRakLib())
                r->closeSession(ip, port, "bad batch");
            return;
        }
        const auto& payload = bp.payload();
        // BATCH debug logging disabled.
        // Sub-packets are varint length framed.
        size_t off = 0;
        while (off < payload.size()) {
            uint32_t sl = 0;
            int shift = 0;
            bool okLen = true;
            while (off < payload.size()) {
                const uint8_t b = payload[off++];
                sl |= (uint32_t)(b & 0x7f) << shift;
                if (!(b & 0x80))
                    break;
                shift += 7;
                if (shift > 28) {
                    okLen = false;
                    break;
                }
            }
            if (!okLen || off + sl > payload.size()) {
                utils::MainLogger::get().warn("Truncated sub-packet in batch from " + ip);
                break;
            }
            // Sub-packet debug logging disabled.
            dispatchSingle(ip, port, payload.data() + off, sl);
            off += sl;
        }
        return;
    }

    // Non-batched single packet (rare; mostly LoginPacket before encryption).
    dispatchSingle(ip, port, data, len);
}

void Network::dispatchSingle(const std::string& ip, uint16_t port, const uint8_t* data,
                             size_t len) {
    if (len == 0)
        return;
    uint8_t pid = data[0];

    // Lock the session's weak_ptr to get a safe shared_ptr. This keeps
    // the Player alive for the duration of this function call, even if
    // the main thread reaps it from players_ concurrently.
    std::shared_ptr<Player> player_sp;
    auto it = sessions_.find(sessionKey(ip, port));
    if (it != sessions_.end()) {
        player_sp = it->second.lock();
    }

    if (!player_sp) {
        // No session yet. Only LoginPacket may create a new session.
        if (pid != protocol::LOGIN_PACKET) {
            return;
        }
        if (!createPlayerForSession(ip, port))
            return;
        // Re-lock the newly-registered session.
        auto it2 = sessions_.find(sessionKey(ip, port));
        if (it2 == sessions_.end())
            return;
        player_sp = it2->second.lock();
        if (!player_sp)
            return;
    }

    // Decode the body (everything after the leading ID byte) via the
    // PacketPool registry and forward to the Player's dispatcher.
    auto pkt = decodePacketById(pid, data + 1, len - 1, ip + ":" + std::to_string(port));
    if (!pkt)
        return;
    // CRITICAL: skip if the player was closed between the lock() above
    // and here. connected_ is atomic; if false, the player is being
    // torn down and we must NOT call onUpdate or handle packets.
    if (!player_sp->isConnected())
        return;
    // Per-client inbound forensics: record BEFORE decode so malformed
    // frames — the interesting ones — still appear in a client-loss tail.
    player_sp->recordInboundWire(pid, len);
    // Client-debug: full per-packet wire log for the operator
    // (settings.client-debug).
    if (server_->clientDebug())
        utils::MainLogger::get().debug(
            std::string("[CLIENT-DEBUG] <- ") + ip + " " +
            protocol::packetName(pid) + " " + std::to_string(len) + " B");
    player_sp->handleDataPacket(*pkt);
}

std::unique_ptr<protocol::DataPacket> Network::decodePacketById(uint8_t pid, const uint8_t* body,
                                                                size_t bodyLen,
                                                                const std::string& who) {
    // Local helper: first N bytes in hex, for diagnostics.
    auto hexDump = [](const uint8_t* b, size_t n) {
        size_t cap = n < 40 ? n : 40;
        std::string out;
        char tmp[4];
        for (size_t i = 0; i < cap; ++i) {
            snprintf(tmp, sizeof(tmp), "%02x ", b[i]);
            out += tmp;
        }
        return out;
    };

    // Instantiate the right subclass via the PacketPool registry.
    auto pkt = protocol::PacketPool::get().create(pid);
    if (!pkt) {
        // DIAGNOSTIC (bug "tapping a creative item never reaches the
        // inventario"): antes esto se ignoraba en silencio TOTAL —
        // or a log — so if the real client sends a kind of
        // paquete que este server no tiene registrado en
        // PacketPool::create() (por ejemplo InventoryTransactionPacket
        // or CraftingEventPacket — neither exists here today), there was
        // NO way to know. Gated behind debugMode()
        // para no ensuciar el log en uso normal.
        char pidHex[4];
        snprintf(pidHex, sizeof(pidHex), "%02x", pid);
        const std::string detail =
            "len=" + std::to_string(bodyLen) + " bytes=" + hexDump(body, bodyLen);
        if (server_ && server_->debugMode()) {
            utils::MainLogger::get().warn(std::string("[PKT] ID desconocido 0x") + pidHex + " " +
                                          detail);
        }
        // Always-on (no /workbench needed): record unknown packet IDs so a
        // later crash/error report can reveal what the client sent.
        diagnostics::Diagnostics::get().report("packet",
                                               std::string("unknown packet id 0x") + pidHex, detail,
                                               /*console=*/false);
        return nullptr;
    }
    bool ok = false;
    // A decode-time allocation failure (std::bad_alloc) must not escape into
    // the tick loop: there is no try/catch up the stack, so it would reach
    // std::terminate and kill the whole server.
    try {
        ok = pkt->decode(body, bodyLen);
    } catch (const std::exception& e) {
        char pidHex[4];
        snprintf(pidHex, sizeof(pidHex), "%02x", pid);
        diagnostics::Diagnostic d;
        d.code = 5001;
        d.severity = diagnostics::DiagSeverity::Error;
        d.title = "decode() threw for packet id 0x" + std::string(pidHex) + " from " + who;
        d.notes.push_back(e.what());
        d.help.push_back("The packet was dropped; the session keeps going.");
        diagnostics::DiagEngine::emit(d);
        return nullptr;
    } catch (...) {
        char pidHex[4];
        snprintf(pidHex, sizeof(pidHex), "%02x", pid);
        diagnostics::Diagnostic d;
        d.code = 5001;
        d.severity = diagnostics::DiagSeverity::Error;
        d.title = "decode() threw for packet id 0x" + std::string(pidHex) + " from " + who;
        d.help.push_back("The packet was dropped; the session keeps going.");
        diagnostics::DiagEngine::emit(d);
        return nullptr;
    }
    if (!ok) {
        // Decode failed — record it ALWAYS (a malformed packet is exactly the
        // kind of thing that must show up in the crashdump).
        char pidHex[4];
        snprintf(pidHex, sizeof(pidHex), "%02x", pid);
        const std::string detail =
            "len=" + std::to_string(bodyLen) + " bytes=" + hexDump(body, bodyLen);
        diagnostics::Diagnostics::get().report(
            "packet", std::string("decode() failed for id 0x") + pidHex, detail);
    }
    // Extra diagnostic specific to CONTAINER_SET_SLOT_PACKET
    // (0x2c) — el sospechoso del bug de creativo. Se loguea SIEMPRE
    // whether one arrives (decode success or failure), to compare
    // los bytes reales que manda el cliente contra el formato que
    // este server asume (ver el comentario de formato en
    // ContainerSetSlotPacket.h). Gateado en debugMode().
    if (pid == protocol::CONTAINER_SET_SLOT_PACKET && server_ && server_->debugMode()) {
        utils::MainLogger::get().info(std::string("[PKT] CONTAINER_SET_SLOT_PACKET decode=") +
                                      (ok ? "OK" : "FALLO") + " len=" + std::to_string(bodyLen) +
                                      " bytes=" + hexDump(body, bodyLen));
    }
    if (!ok) {
        // A LoginPacket that cannot be decoded is the one failure that
        // leaves the operator with NO clue: no Player is ever created, so
        // no "Closing player ..." line is printed either and the only
        // thing left in the log is "Session opened" + "Session closed" —
        // exactly the "no session was created" report. Always log the
        // concrete reason (short buffer / bad outerLen / zlib stream).
        if (pid == protocol::LOGIN_PACKET) {
            auto* lp = dynamic_cast<protocol::LoginPacket*>(pkt.get());
            utils::MainLogger::get().warn(
                "LoginPacket from " + who +
                " could not be decoded (len=" + std::to_string(bodyLen) + "): " +
                (!lp || lp->decode_error.empty() ? std::string("unknown") : lp->decode_error) +
                " — no session created");
        }
        // Decode failed — silently drop (log above already covered it
        // when debugMode() is on).
        return nullptr;
    }
    return pkt;
}

bool Network::createPlayerForSession(const std::string& ip, uint16_t port) {
    PlayerConfig cfg;
    cfg.ip = ip;
    cfg.port = port;
    cfg.gamemode = server_->gamemode();
    cfg.view_distance = server_->viewDistance();
    // Allocate a fresh unique runtime entity ID for this player (the reference server uses
    // the entity counter for the same purpose). Without this, every player
    // shares EID 0 and AddPlayerPacket broadcasts confuse the client.
    cfg.runtime_eid = server_->allocateEid();

    // Let the embedding application pick the player implementation before
    // anything is constructed. The event is not cancellable: connection
    // rejection belongs to PlayerPreLoginEvent later in the handshake.
    // A factory returning null falls back to the standard Player with a
    // warning, so a session never ends up without a player object.
    event::player::PlayerCreationEvent ev(ip, port, (void*)getRakLib(),
                                          std::type_index(typeid(Player)));
    event::EventManager::get().call(ev);
    std::shared_ptr<Player> p;
    if (ev.playerFactory()) {
        PlayerConfig custom = cfg; // The factory gets its own copy.
        p = ev.playerFactory()(server_, std::move(custom));
        if (!p) {
            utils::MainLogger::get().warn(
                "PlayerCreationEvent factory produced no player for " + ip + ":" +
                std::to_string(port) + " — using the standard implementation");
        }
    }
    if (!p)
        p = std::make_shared<Player>(server_, std::move(cfg));
    if (auto* r = getRakLib())
        p->setSourceInterface(r);
    server_->addPlayer(p);
    // Store as weak_ptr so the Network doesn't keep the Player alive
    // after Server::tick() reaps it from players_.
    registerSession(ip, port, p);
    return true;
}

Player* Network::getPlayer(const std::string& ip, uint16_t port) {
    auto it = sessions_.find(sessionKey(ip, port));
    if (it == sessions_.end())
        return nullptr;
    // Lock the weak_ptr; if the Player was destroyed, return nullptr.
    auto sp = it->second.lock();
    return sp.get();
}

void Network::registerSession(const std::string& ip, uint16_t port, std::shared_ptr<Player> p) {
    sessions_[sessionKey(ip, port)] = p; // weak_ptr from shared_ptr
}

void Network::unregisterSession(Player* p) {
    if (!p)
        return;
    for (auto it = sessions_.begin(); it != sessions_.end(); ++it) {
        auto sp = it->second.lock();
        if (sp.get() == p) {
            sessions_.erase(it);
            return;
        }
    }
}

void Network::addPlayer(std::unique_ptr<Player> /*p*/) {
    // Network doesn't own the player — Server::addPlayer does.
}

void Network::removePlayer(Player* p) {
    if (!p)
        return;
    for (auto it = sessions_.begin(); it != sessions_.end(); ++it) {
        auto sp = it->second.lock();
        if (sp.get() == p) {
            sessions_.erase(it);
            return;
        }
    }
}

void Network::tick() {
    for (auto& iface : interfaces_) {
        iface->tick();
    }
}

void Network::shutdown() {
    for (auto& iface : interfaces_) {
        iface->shutdown();
    }
}

void Network::blockAddress(const std::string& ip, uint64_t timeoutMs) {
    blockedUntil_[ip] = (timeoutMs == 0) ? UINT64_MAX : mcp_utils_time_ms() + timeoutMs;
}

bool Network::isBlocked(const std::string& ip) const {
    auto it = blockedUntil_.find(ip);
    if (it == blockedUntil_.end())
        return false;
    if (it->second == UINT64_MAX)
        return true;
    return mcp_utils_time_ms() < it->second;
}

} // namespace network
} // namespace cursestone
