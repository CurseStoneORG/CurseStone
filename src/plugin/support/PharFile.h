/*
 _____                     _____ _
/  __ \                   /  ___| |
| |   | | | '__/ __|/ _ \`--. \ __/ _ \| '_ \ / _ \
| \__/\ |_| | |  \__ \  __/\__/ / || (_) | | | |  __/
 \____/\__,_|_|  |___/\___\____/ \__\___/|_| |_|\___/

 * CurseStone | Open Source server Software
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
// PharFile — read-only reader for the .phar plugin archives (the PMMP /
// Aquamarine plugin format).
//
// A phar is a PHP stub ending in __HALT_COMPILER(); followed by a
// binary manifest and the concatenated entry bodies. The plugin loader
// needs the manifest BEFORE the PHP engine starts (dependency graph,
// duplicate detection), so this reader parses it with plain C++ and
// zlib: uncompressed, per-entry gz and whole-archive gz are supported;
// bzip2 archives are rejected with a clear error.
//
// Once the engine runs, plugin code reaches archive members through the
// phar:// stream wrapper — this class exists only for the loader side.
#pragma once
#include <cstdint>
#include <map>
#include <string>

namespace cursestone::plugin {

/** @brief One decoded .phar archive: entry contents held in memory. */
class PharFile {
  public:
    PharFile() = default;

    /** @brief Parses the archive; false leaves @p err describing the
     *  problem (truncated, bad stub, unsupported compression...). */
    bool open(const std::string& path, std::string& err);

    /** @brief The raw bytes of one entry, or nullptr when absent. The
     *  string lives as long as this PharFile. */
    const std::string* entry(const std::string& name) const;

    bool ok() const {
        return ok_;
    }

  private:
    struct EntryMeta {
        uint32_t uncompressed = 0;
        uint32_t compressed = 0;
        uint32_t flags = 0;
    };

    bool ok_ = false;
    std::map<std::string, std::string> entries_;
};

} // namespace cursestone::plugin
