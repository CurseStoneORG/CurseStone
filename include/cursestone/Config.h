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

// Config — a plugin's flat config.yml, created on demand inside the
// plugin's data folder (data_pl/<plugin>/config.yml).
//
// Flat "key: value" documents only: keys are plain strings (no nesting,
// no lists — plugins that need structure keep their own files inside
// getDataFolder()). Values are stored verbatim; the typed getters parse
// per call, so a value written by hand ("true", "1", "on") is readable
// with any of the typed getters.
#pragma once

#include "CsExport.h"

#include <string>
#include <unordered_map>

namespace cs {

class CS_API Config {
  public:
    /** @brief Backed by @p path (dataFolder/config.yml); loads if present.
     *  @note Not constructed by plugins: the core hands the instance out
     *  through Plugin::getConfig(). Public only so the core can build it. */
    explicit Config(std::string path);
    /** @brief String value of @p key, or @p def when absent. */
    std::string get(const std::string& key, const std::string& def = "") const;
    /** @brief Integer value; @p def when absent or not parseable. */
    int getInt(const std::string& key, int def) const;
    /** @brief Boolean value (true/1/on/yes, case-insensitive); @p def otherwise. */
    bool getBool(const std::string& key, bool def) const;
    /** @brief Floating-point value; @p def when absent or not parseable. */
    double getDouble(const std::string& key, double def) const;

    /** @brief Sets a string value; persists only after save(). */
    void set(const std::string& key, const std::string& value);
    /** @brief Sets an integer value (decimal). */
    void setInt(const std::string& key, int value);
    /** @brief Sets a boolean value (true/false). */
    void setBool(const std::string& key, bool value);
    /** @brief Sets a floating-point value. */
    void setDouble(const std::string& key, double value);

    /** @brief True when @p key has a stored value. */
    bool has(const std::string& key) const;
    /** @brief Removes @p key; persists only after save(). */
    void remove(const std::string& key);

    /** @brief Writes the current values to config.yml (sorted keys). */
    bool save() const;
    /** @brief Re-reads config.yml, discarding unsaved changes. */
    bool reload();

  private:
    std::string path_;
    std::unordered_map<std::string, std::string> values_;
};

} // namespace cs
