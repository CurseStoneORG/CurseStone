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
// DropItemPacket — cliente→servidor. El jugador suelta el item del slot
// seleccionado (Q, o arrastrar fuera del inventario con ventana abierta).
//
// Wire format (protocolo 84, mirrors the era reference DropItemPacket):
//   [Byte] type                     // 0 = drop, 1 = drop all (Q vs Ctrl+Q)
//   [Slot] item                     // id/damage/count of the dropped item
#pragma once
#include "cursestone/CsExport.h"

#include "DataPacket.h"
#include <vector>
#include <cstdint>

namespace cursestone::network::protocol {

class CS_API DropItemPacket : public DataPacket {
  public:
    uint8_t pid() const override {
        return DROP_ITEM_PACKET;
    }

    uint8_t type = 0;
    // Slot (ItemStack) — mismo formato que ContainerSetSlotPacket.
    int16_t itemId = 0;
    uint8_t itemCount = 0;
    int16_t itemDamage = 0;

    void encode(std::vector<uint8_t>& out) const override;
    bool decode(const uint8_t* data, size_t len) override;
};

} // namespace cursestone::network::protocol
