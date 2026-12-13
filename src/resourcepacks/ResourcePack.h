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
// ResourcePack — one resource pack served to clients during the 1.1.x
// login handshake. Packs are always sent in zip archive form, so a pack
// on disk is a .zip or .mcpack archive: the manifest metadata (uuid,
// version, name) is read out of the archive at load time and the raw
// archive bytes are streamed to clients in chunks validated against the
// whole-file SHA-256 digest.
#pragma once
#include "cursestone/CsExport.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace cursestone::resourcepacks {

class CS_API ResourcePack {
  public:
    // Download slice size the DataInfo leg announces (era servers use
    // 128 KB per ResourcePackChunkDataPacket).
    static constexpr size_t STREAM_CHUNK_BYTES = 128 * 1024;

    // Loads and validates @p path. Returns null and fills @p err when the
    // file cannot be opened, is not a zip archive, or its manifest.json
    // is missing the required fields.
    static std::shared_ptr<ResourcePack> load(const std::string& path,
                                              std::string& err);

    const std::string& path() const {
        return path_;
    }
    const std::string& name() const {
        return name_;
    }
    // Manifest header uuid — the id clients address chunks by.
    const std::string& packId() const {
        return pack_id_;
    }
    // Dotted manifest version ("1.0.0").
    const std::string& version() const {
        return version_;
    }
    int64_t sizeBytes() const {
        return size_bytes_;
    }
    // Raw 32-byte SHA-256 digest over the archive bytes.
    const std::string& sha256() const {
        return sha256_;
    }
    uint32_t chunkCount() const {
        return (uint32_t)((size_bytes_ + (int64_t)STREAM_CHUNK_BYTES - 1) /
                          (int64_t)STREAM_CHUNK_BYTES);
    }

    // Reads up to @p length archive bytes at @p start; fewer only near the
    // file end. Empty when the slice lies outside the archive.
    std::vector<uint8_t> readChunk(int64_t start, size_t length) const;

  private:
    ResourcePack() = default;

    std::string path_;
    std::string name_;
    std::string pack_id_;
    std::string version_;
    int64_t size_bytes_ = 0;
    std::string sha256_;
};

} // namespace cursestone::resourcepacks
