/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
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
// RCONInstance — Source RCON listener over TCP. One listener thread
// accepts a small pool of clients; every client runs on its own thread
// that frames packets, authenticates once and dispatches console
// commands. Command execution is deferred to the main thread through
// the sync scheduler, so the remote console never touches game state
// off the tick thread.
#pragma once
#include "cursestone/CsExport.h"

#include "../../CurseStone.h"
#include <memory>
#include <atomic>
#include <string>
#include <thread>
#include <mutex>
#include <vector>
#include <cstdint>

namespace cursestone {
class CS_API Server;

namespace network {

class CS_API RCONInstance {
  public:
    RCONInstance(Server* server, std::string password, uint16_t port);
    ~RCONInstance();

    RCONInstance(const RCONInstance&) = delete;
    RCONInstance& operator=(const RCONInstance&) = delete;

    void start();
    void shutdown();
    // Connections are serviced by their own threads; nothing to pump
    // from the tick loop.
    void tick() {
    }

  private:
    struct Client {
        int fd = -1;
        std::atomic<bool> done{false};
        std::thread thread;
    };

    void listenLoop();
    void clientLoop(int fd, const std::string& peer);
    bool readFull(int fd, uint8_t* buf, size_t len, int64_t& lastActivity);
    bool dispatchCommand(const std::string& line, std::string* out);
    void reapClients();

    Server* server_;
    std::string password_;
    uint16_t port_;
    std::atomic<bool> running_{false};
    std::thread listener_;
    std::mutex clientsMtx_;
    std::vector<std::unique_ptr<Client>> clients_;
};

} // namespace network
} // namespace cursestone
