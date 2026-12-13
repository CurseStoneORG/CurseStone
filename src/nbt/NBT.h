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
// NBT — top-level reader/writer.
//
// `nbt` is the public façade: parse raw bytes into a Tag tree, or
// serialize a Tag tree back into bytes. Endianness selection lets
// the same code read both Java-format chunks (big-endian) and
// MCPE-format chunks (little-endian).
#pragma once
#include "cursestone/CsExport.h"

#include <cstddef>
#include <cstdint>
#include <vector>

#include "tag/Tag.h"

namespace cursestone::nbt {

// Parse a full named root tag. Returns nullptr on EOF or parse error.
// Caller owns the result and releases it with delete (a TagGuard keeps
// that exception-safe).
CS_API Tag* read(const uint8_t* data, size_t len, bool little_endian);

// Serialize a root tag (type byte, name and payload) into `out`,
// replacing whatever the vector held.
CS_API void write(const Tag* root, bool little_endian, std::vector<uint8_t>& out);
// Parse a named root tag in the 1.1.x network flavor: unsigned-varint
// name/string lengths, signed zigzag varint TAG_Int scalars and
// TAG_ByteArray / TAG_IntArray element counts, fixed-width little-endian
// list counts and Long/Short/Float/Double payloads — the encoding block
// entities and tile spawn compounds use on the 113 wire. Returns nullptr
// on EOF or parse error.
CS_API Tag* read_network(const uint8_t* data, size_t len);
// Serialize a root tag in the 1.1.x network flavor (see read_network for
// the per-type encodings).
CS_API void write_network(const Tag* root, std::vector<uint8_t>& out);

} // namespace cursestone::nbt
