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

// Logger — a plugin's logging handle ([Name] prefixed, printf-style).
//
// Every cs::Plugin gets one from getServer()/SdkPlugin: lines written
// through it are stamped with the plugin name, land on the console and
// the server log like any core line, and go through the async logger
// (safe from any thread, but plugin callbacks normally run on the main
// thread anyway).
#pragma once

#include "CsExport.h"

#include <cstdarg>
#include <string>

namespace cs {

class CS_API Logger {
  public:
    /** @brief Not constructed by plugins directly; see Plugin::getLogger(). */
    Logger(const char* prefix);
    ~Logger();

    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;

    /** @brief Informational line, "[<plugin>] " prefixed. */
    void info(const char* fmt, ...) const;
    /** @brief Warning line, "[<plugin>] " prefixed. */
    void warn(const char* fmt, ...) const;
    /** @brief Error line, "[<plugin>] " prefixed. */
    void error(const char* fmt, ...) const;
    /** @brief Debug line; visible only when settings.debug-mode is on. */
    void debug(const char* fmt, ...) const;

  private:
    friend class Plugin;

    void vlog(int level, const char* fmt, va_list ap) const;

    std::string prefix_;
};

} // namespace cs
