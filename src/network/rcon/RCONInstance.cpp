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
// RCONInstance.cpp — Source RCON protocol over TCP (POSIX + Winsock2).
#include "RCONInstance.h"

#include "../../Server.h"
#include "../../command/CommandMap.h"
#include "../../command/CommandSender.h"
#include "../../scheduler/CallbackTask.h"
#include "../../scheduler/ServerScheduler.h"
#include "../../utils/MainLogger.h"
#include "../../utils/MainLogger.hpp"
#include "../../utils/ThreadPort.h"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <vector>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "ws2_32.lib")
typedef int socklen_t;
#define CLOSE_SOCKET closesocket
#define SOCK_ERRNO WSAGetLastError()
#define SOCK_AGAIN WSAEWOULDBLOCK
static int winsock_initialized = 0;
static void ensure_winsock(void) {
    if (winsock_initialized)
        return;
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
    winsock_initialized = 1;
}
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#define CLOSE_SOCKET close
#define SOCK_ERRNO errno
#define SOCK_AGAIN EAGAIN
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif
static void ensure_winsock(void) {
}
#endif

namespace cursestone {
namespace network {

namespace {

// Source RCON packet types (SERVERDATA_*).
constexpr int32_t kTypeResponseValue = 0;
constexpr int32_t kTypeAuthResponse = 2;
constexpr int32_t kTypeExecCommand = 2;
constexpr int32_t kTypeAuth = 3;

// Wire framing: [int32 length][int32 id][int32 type][payload + two NULs].
// The length field counts everything after itself (id + type + payload
// + the two NULs), so the smallest valid frame carries an empty payload.
constexpr int32_t kMinPacketLen = 10;  // id + type + the two NULs
constexpr int32_t kMaxPayload = 4096;
constexpr int32_t kMaxPacketLen = kMinPacketLen + kMaxPayload;
// Fixed packet header: length + id + type.
constexpr size_t kHeaderBytes = 12;

constexpr size_t kMaxClients = 4;         // concurrent authenticated sessions
constexpr int64_t kIdleTimeoutMs = 60000; // silent clients are dropped
constexpr int64_t kCommandWaitMs = 10000; // main-thread dispatch deadline
constexpr size_t kMaxResponseBytes = 4086; // fits one kMaxPayload frame

#ifdef _WIN32
typedef int ssize_t_sock; // Winsock recv/send answer int, not ssize_t
constexpr int kSendFlags = 0;
#else
typedef ssize_t ssize_t_sock;
constexpr int kSendFlags = MSG_NOSIGNAL;
#endif

int64_t nowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

int32_t leInt(const uint8_t* p) {
    return (int32_t)((uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
                     ((uint32_t)p[3] << 24));
}

void putLeInt(uint8_t* p, int32_t v) {
    const uint32_t u = (uint32_t)v;
    p[0] = (uint8_t)(u & 0xFFu);
    p[1] = (uint8_t)((u >> 8) & 0xFFu);
    p[2] = (uint8_t)((u >> 16) & 0xFFu);
    p[3] = (uint8_t)((u >> 24) & 0xFFu);
}

void setNonBlocking(int fd) {
#ifdef _WIN32
    u_long mode = 1;
    ioctlsocket(fd, FIONBIO, &mode);
#else
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags >= 0)
        fcntl(fd, F_SETFL, flags | O_NONBLOCK);
#endif
}

void setRecvTimeoutMs(int fd, int ms) {
#ifdef _WIN32
    DWORD t = (DWORD)ms;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, (const char*)&t, sizeof(t));
#else
    timeval tv{};
    tv.tv_sec = ms / 1000;
    tv.tv_usec = (ms % 1000) * 1000;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, (const char*)&tv, sizeof(tv));
#endif
}

void setNoDelay(int fd) {
    int yes = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, (const char*)&yes, sizeof(yes));
}

bool sendAll(int fd, const uint8_t* buf, size_t len) {
    size_t sent = 0;
    while (sent < len) {
        ssize_t_sock n = send(fd, (const char*)buf + sent, (int)(len - sent), kSendFlags);
        if (n < 0) {
#ifdef _WIN32
            if (SOCK_ERRNO == SOCK_AGAIN)
                continue;
#else
            if (SOCK_ERRNO == SOCK_AGAIN || SOCK_ERRNO == EINTR)
                continue;
#endif
            return false;
        }
        sent += (size_t)n;
    }
    return true;
}

// Writes one framed packet: id + type + body + the two NUL terminators.
bool sendPacket(int fd, int32_t id, int32_t type, const std::string& body) {
    const size_t total = 12 + body.size() + 2; // length + id + type + body + NULs
    std::vector<uint8_t> packet(total, 0);
    putLeInt(packet.data(), (int32_t)(total - 4));
    putLeInt(packet.data() + 4, id);
    putLeInt(packet.data() + 8, type);
    if (!body.empty())
        std::memcpy(packet.data() + 12, body.data(), body.size());
    return sendAll(fd, packet.data(), total);
}

// Length-independent password comparison: the loop walks the wider
// string either way, so response timing does not reveal the secret's
// length or a shared prefix.
bool passwordMatches(const std::string& provided, const std::string& expected) {
    const size_t n = std::max(provided.size(), expected.size());
    unsigned char diff = (unsigned char)(provided.size() ^ expected.size());
    for (size_t i = 0; i < n; ++i) {
        const unsigned char a = i < provided.size() ? (unsigned char)provided[i] : 0;
        const unsigned char b = i < expected.size() ? (unsigned char)expected[i] : 0;
        diff |= (unsigned char)(a ^ b);
    }
    return diff == 0;
}

// CommandSender that buffers the command output for the RCON response.
// RCON clients hold the console password, so they carry console-level
// permissions.
class ConsoleCapture : public CommandSender {
  public:
    void sendMessage(const std::string& msg) override {
        std::lock_guard<std::mutex> lk(mtx_);
        if (out_.size() >= kMaxResponseBytes)
            return;
        out_.append(msg);
        out_.push_back('\n');
        if (out_.size() > kMaxResponseBytes)
            out_.resize(kMaxResponseBytes);
    }
    std::string getName() const override {
        return "RCON";
    }
    bool hasPermission(const std::string&) const override {
        return true;
    }
    bool isOp() const override {
        return true;
    }
    std::string drain() {
        std::lock_guard<std::mutex> lk(mtx_);
        return std::move(out_);
    }

  private:
    std::mutex mtx_;
    std::string out_;
};

} // namespace

RCONInstance::RCONInstance(Server* server, std::string password, uint16_t port)
    : server_(server), password_(std::move(password)), port_(port) {
}

RCONInstance::~RCONInstance() {
    shutdown();
}

void RCONInstance::start() {
    if (running_.exchange(true, std::memory_order_relaxed))
        return;
    listener_ = std::thread([this]() { listenLoop(); });
}

void RCONInstance::shutdown() {
    running_.store(false, std::memory_order_relaxed);
    if (listener_.joinable())
        listener_.join(); // exits within its 50 ms accept poll
    // Client threads own their sockets; the 1 s receive timeout bounds
    // every read, so each one exits and closes its own fd shortly.
    std::lock_guard<std::mutex> lk(clientsMtx_);
    for (auto& c : clients_) {
        if (c && c->thread.joinable())
            c->thread.join();
    }
    clients_.clear();
}

void RCONInstance::listenLoop() {
    ensure_winsock();
    mcp_set_thread_name("CS-RCONL");
    const std::string bindIp = server_->ip();
    int fd = (int)socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (fd < 0) {
        running_.store(false, std::memory_order_relaxed);
        utils::MainLogger::get().warn("RCON could not create its TCP socket; remote console stays off.");
        return;
    }
    int yes = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, (const char*)&yes, sizeof(yes));
    sockaddr_in addr;
    std::memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port_);
    if (bindIp.empty() || bindIp == "0.0.0.0")
        addr.sin_addr.s_addr = INADDR_ANY;
    else
        inet_pton(AF_INET, bindIp.c_str(), &addr.sin_addr);
    if (bind(fd, (const sockaddr*)&addr, sizeof(addr)) != 0 || listen(fd, 4) != 0) {
        running_.store(false, std::memory_order_relaxed);
        CLOSE_SOCKET(fd);
        utils::MainLogger::get().warn("RCON bind failed on " + bindIp + ":" +
                                      std::to_string(port_) + "; remote console stays off.");
        return;
    }
    // Non-blocking accept under a 50 ms poll: shutdown flips the flag and
    // the loop notices it without a cross-thread close racing the accept.
    setNonBlocking(fd);
    utils::MainLogger::get().info("RCON listening on " + bindIp + ":" + std::to_string(port_));
    while (running_.load(std::memory_order_relaxed)) {
        sockaddr_in peer;
        socklen_t peerLen = sizeof(peer);
        int cfd = (int)accept(fd, (sockaddr*)&peer, &peerLen);
        if (cfd < 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            reapClients();
            continue;
        }
        char ip[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &peer.sin_addr, ip, sizeof(ip));
        const std::string peerStr = std::string(ip) + ":" + std::to_string(ntohs(peer.sin_port));
        reapClients();
        bool accepted = false;
        {
            std::lock_guard<std::mutex> lk(clientsMtx_);
            if (clients_.size() < kMaxClients) {
                auto client = std::make_unique<Client>();
                client->fd = cfd;
                Client* raw = client.get();
                client->thread = std::thread([this, raw, cfd, peerStr]() {
                    clientLoop(cfd, peerStr);
                    raw->done.store(true, std::memory_order_release);
                });
                clients_.push_back(std::move(client));
                accepted = true;
            }
        }
        if (!accepted) {
            CLOSE_SOCKET(cfd);
            utils::MainLogger::get().debug("RCON client pool full; connection refused: " + peerStr);
        }
    }
    CLOSE_SOCKET(fd);
}

bool RCONInstance::readFull(int fd, uint8_t* buf, size_t len, int64_t& lastActivity) {
    size_t got = 0;
    while (got < len) {
        ssize_t_sock n = recv(fd, (char*)buf + got, (int)(len - got), 0);
        if (n > 0) {
            got += (size_t)n;
            lastActivity = nowMs();
            continue;
        }
        if (n == 0)
            return false; // orderly close
#ifdef _WIN32
        if (SOCK_ERRNO == SOCK_AGAIN) {
#else
        if (SOCK_ERRNO == SOCK_AGAIN || SOCK_ERRNO == EINTR) {
#endif
            if (!running_.load(std::memory_order_relaxed))
                return false;
            if (nowMs() - lastActivity > kIdleTimeoutMs)
                return false;
            continue;
        }
        return false;
    }
    return true;
}

bool RCONInstance::dispatchCommand(const std::string& line, std::string* out) {
    auto sender = std::make_shared<ConsoleCapture>();
    auto ready = std::make_shared<bool>(false);
    auto mtx = std::make_shared<std::mutex>();
    auto cv = std::make_shared<std::condition_variable>();
    // Commands mutate players, worlds and plugin VMs, so they dispatch on
    // the main thread exactly like console lines do; this thread only
    // waits for the captured output.
    auto task = std::make_shared<scheduler::CallbackTask>([sender, ready, mtx, cv, line]() {
        CommandMap* map = Server::getInstance().getCommandMap();
        if (map)
            map->dispatch(sender.get(), line);
        else
            sender->sendMessage("Command map is not available.");
        {
            std::lock_guard<std::mutex> lk(*mtx);
            *ready = true;
        }
        cv->notify_all();
    });
    scheduler::ServerScheduler::get().scheduleSync(task);
    std::unique_lock<std::mutex> lk(*mtx);
    if (!cv->wait_for(lk, std::chrono::milliseconds(kCommandWaitMs), [&] { return *ready; }))
        return false;
    *out = sender->drain();
    return true;
}

void RCONInstance::clientLoop(int fd, const std::string& peer) {
    mcp_set_thread_name("CS-RCON");
    setNoDelay(fd);
    setRecvTimeoutMs(fd, 1000);
    auto& log = utils::MainLogger::get();
    bool authed = false;
    int64_t lastActivity = nowMs();
    while (running_.load(std::memory_order_relaxed)) {
        uint8_t header[kHeaderBytes];
        if (!readFull(fd, header, sizeof(header), lastActivity))
            break;
        const int32_t len = leInt(header);
        const int32_t id = leInt(header + 4);
        const int32_t type = leInt(header + 8);
        // Frames outside the protocol window are violations: the peer is
        // dropped instead of growing the buffer.
        if (len < kMinPacketLen || len > kMaxPacketLen)
            break;
        std::vector<uint8_t> frame((size_t)len - 8, 0);
        if (!readFull(fd, frame.data(), frame.size(), lastActivity))
            break;
        // The two NUL terminators are part of the framing; the payload is
        // everything before them.
        if (frame.size() < 2 || frame[frame.size() - 1] != 0 || frame[frame.size() - 2] != 0)
            break;
        const size_t bodyLen = frame.size() - 2;
        if (type == kTypeAuth) {
            std::string provided((const char*)frame.data(), bodyLen);
            if (!passwordMatches(provided, password_)) {
                log.warn("RCON authentication failed from " + peer);
                sendPacket(fd, -1, kTypeAuthResponse, "");
                break;
            }
            authed = true;
            log.debug("RCON client authenticated from " + peer);
            // Source servers answer a successful login with an empty
            // response value before the auth response; standard clients
            // expect that sequence.
            if (!sendPacket(fd, id, kTypeResponseValue, "") || !sendPacket(fd, id, kTypeAuthResponse, ""))
                break;
        } else if (type == kTypeExecCommand) {
            if (!authed)
                break; // commands before authentication close the session
            std::string line((const char*)frame.data(), bodyLen);
            log.info("[RCON " + peer + "] " + line);
            std::string out;
            if (!dispatchCommand(line, &out))
                out = "RCON: command dispatch timed out.";
            if (!sendPacket(fd, id, kTypeResponseValue, out))
                break;
        } else {
            break; // unknown packet type
        }
    }
    CLOSE_SOCKET(fd);
}

void RCONInstance::reapClients() {
    std::lock_guard<std::mutex> lk(clientsMtx_);
    for (auto it = clients_.begin(); it != clients_.end();) {
        if (it->get()->done.load(std::memory_order_acquire) && it->get()->thread.joinable()) {
            it->get()->thread.join();
            it = clients_.erase(it);
        } else {
            ++it;
        }
    }
}

} // namespace network
} // namespace cursestone
