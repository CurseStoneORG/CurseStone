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
// PlayerSaveTask — AsyncTask that gzips one serialized player NBT file
// and writes it to disk on a worker thread, so the periodic autosave
// never puts the deflate pass or the file I/O on the game thread.
#pragma once
#include "cursestone/CsExport.h"
#include "Task.h"
#include <string>
#include <vector>
#include <cstdint>
namespace cursestone::scheduler {
class CS_API PlayerSaveTask : public AsyncTask {
  public:
    // @p bytes is the already-serialized NBT body of one player file;
    // the gzip pass and the write both run inside onRun().
    PlayerSaveTask(std::string path, std::vector<uint8_t> bytes)
        : path_(std::move(path)), bytes_(std::move(bytes)) {
    }
    void onRun() override;

  private:
    std::string path_;
    std::vector<uint8_t> bytes_;
};
} // namespace
