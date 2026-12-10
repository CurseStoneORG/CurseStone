/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
| \__/\ |_| | |  \__ \  __/ _ \`--. \ __/ _ \| '_ \ / _ \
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
// PlayerSaveTask.cpp — gzip the serialized body and land it on disk.
#include "PlayerSaveTask.h"
#include "../utils/MainLogger.hpp"
#include <fstream>
#include <string>
#include <zlib.h>

namespace cursestone::scheduler {

void PlayerSaveTask::onRun() {
    // The gzip container (window bits 15 | 16) matches the era reference
    // player files, which load in legacy-era servers unchanged.
    z_stream zs{};
    if (deflateInit2(&zs, Z_DEFAULT_COMPRESSION, Z_DEFLATED, 15 | 16, 8,
                     Z_DEFAULT_STRATEGY) != Z_OK) {
        utils::MainLogger::get().warn("[PlayerSaveTask] deflateInit2 failed for " + path_);
        return;
    }
    std::vector<uint8_t> gz(deflateBound(&zs, (uLong)bytes_.size()));
    zs.next_in = (Bytef*)bytes_.data();
    zs.avail_in = (uInt)bytes_.size();
    zs.next_out = (Bytef*)gz.data();
    zs.avail_out = (uInt)gz.size();
    int rc = deflate(&zs, Z_FINISH);
    const size_t written = gz.size() - zs.avail_out;
    deflateEnd(&zs);
    if (rc != Z_STREAM_END) {
        utils::MainLogger::get().warn("[PlayerSaveTask] gzip failed for " + path_);
        return;
    }
    gz.resize(written);

    std::ofstream f(path_, std::ios::binary | std::ios::trunc);
    if (!f.is_open()) {
        utils::MainLogger::get().warn("[PlayerSaveTask] Failed to open for writing: " + path_);
        return;
    }
    f.write(reinterpret_cast<const char*>(gz.data()), (std::streamsize)gz.size());
    if (!f.good()) {
        utils::MainLogger::get().warn("[PlayerSaveTask] Write failed or was incomplete: " +
                                      path_);
        return;
    }
    f.close();
    if (f.fail()) {
        utils::MainLogger::get().warn(
            "[PlayerSaveTask] Error closing file (data may not be flushed): " + path_);
    }
}

} // namespace cursestone::scheduler
