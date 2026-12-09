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
// RCON.cpp. C++.
#include "RCON.h"
#include "RCONInstance.h"
#include "../../Server.h"
#include "../../CurseStone.h"

namespace cursestone {
namespace network {

RCON::RCON(Server* server, std::string password, uint16_t port)
    : server_(server), password_(std::move(password)), port_(port) {
}

RCON::~RCON() {
    shutdown();
}

void RCON::start() {
    if (instance_)
        return;
    instance_ = std::make_unique<RCONInstance>(server_, password_, port_);
    instance_->start();
}

void RCON::shutdown() {
    if (instance_) {
        instance_->shutdown();
        instance_.reset();
    }
}

void RCON::tick() {
    if (instance_)
        instance_->tick();
}

} // namespace network
} // namespace cursestone
