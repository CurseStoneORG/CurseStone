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
// FloatTag — NBT TAG_FLOAT value.
#pragma once
#include "cursestone/CsExport.h"

#include "Tag.h"

namespace cursestone::nbt {

class CS_API FloatTag : public Tag {
  public:
    explicit FloatTag(float v) : Tag(TAG_FLOAT), value(v) {}
    FloatTag(const char* name, float v) : Tag(TAG_FLOAT), value(v) {
        if (name)
            this->name = name;
    }
    float value;
    void write_payload(mcp_bstream_t* s, bool le) const override;
};

} // namespace cursestone::nbt
