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
// Sha256 — SHA-256 message digest (FIPS 180-4).
//
// Streaming interface for large inputs (resource pack archives are
// hashed once at load time) plus one-shot file hashing.
#pragma once
#include "cursestone/CsExport.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace cursestone::utils {

class CS_API Sha256 {
  public:
    static constexpr size_t DIGEST_BYTES = 32;

    Sha256();

    void update(const uint8_t* data, size_t len);
    // Writes the DIGEST_BYTES raw digest into @p out and resets the
    // context so the instance can be reused.
    void finish(uint8_t* out);

    // Whole-buffer digest as raw bytes.
    static std::string digest(const uint8_t* data, size_t len);
    // Whole-file digest as raw bytes; false when the file cannot be
    // opened or read to the end.
    static bool digestFile(const std::string& path, std::string& out);

  private:
    void reset();
    void compressBlock(const uint8_t* block);

    uint32_t state_[8];
    uint64_t total_bytes_;
    uint8_t buffer_[64];
    size_t buffer_len_;
};

} // namespace cursestone::utils
