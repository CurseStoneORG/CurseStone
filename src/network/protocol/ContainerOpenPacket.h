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
// ContainerOpenPacket — server->client "show this container UI" packet.
//
// Wire format (MCPE 1.1.x, id 0x30):
//   [1 byte ID 0x30]
//   [Uint8        ] windowid
//   [Uint8        ] type     // container "window type" (0 = chest, 2 = furnace)
//   [BlockCoords  ] x, y, z  // block actor the UI binds to (zigzag x,
//                            // unsigned y, zigzag z)
//   [Zigzag VarI64] entityId // owning entity id, -1 = none
//
// The slot count of protocol 84 is gone — the client derives the layout
// from the window type. A type=2 open binds the furnace screen to the
// block actor at the coords, so the tile's client compound
// (BurnTime/CookTime/BurnDuration/Items) must already sit on the client
// when the record lands — see Player::openFurnaceAt for the open batch
// order.
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include <vector>
#include <cstdint>

namespace cursestone::network::protocol {

class CS_API ContainerOpenPacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return CONTAINER_OPEN_PACKET;
    }

    // Window "type" byte — the reference server's WindowTypes table. Only the ones this
    // project actually opens are named here; add more as they're needed.
    static constexpr uint8_t TYPE_CONTAINER = 0;
    static constexpr uint8_t TYPE_FURNACE = 2; // WORKBENCH=1, FURNACE=2
    // TYPE_FURNACE is the only window type that draws the actual furnace
    // screen. It binds the screen to the tile compound the chunk stream
    // delivered ahead of the open record (see Player::openFurnaceAt).

    uint8_t windowid = 0;
    uint8_t type = TYPE_CONTAINER;
    int32_t x = 0, y = 0, z = 0;
    // Entity that owns the container UI; -1 = none (block-bound window).
    int64_t entityId = -1;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
