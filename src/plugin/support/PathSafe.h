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
// PathSafe — relative-path normalization used by the WHOLE plugin
// system (plugin.include(), data.*). Lives in an inline header so
// LuaPlugin and the data bindings share EXACTLY the same rules:
//
//   - Rejects empty strings.
//   - Rejects absolute paths (they start with '/').
//   - Rejects backslashes (non-portable separator; on Windows it would
//     confuse the ".." check — banned outright).
//   - Rejects any ".." component: there is NO way to escape the
//     base folder (data_pl/<plugin> or the plugin's folder).
//   - Normalizes "./src//x.lua" -> "src/x.lua" (collapses '/' and '.').
#pragma once
#include <string>

namespace cursestone::plugin {

inline bool sanitizeRelPath(const std::string& in, std::string& out) {
    if (in.empty() || in[0] == '/' || in.find('\\') != std::string::npos)
        return false;
    std::string clean;
    size_t i = 0;
    while (i <= in.size()) {
        size_t j = in.find('/', i);
        if (j == std::string::npos)
            j = in.size();
        std::string part = in.substr(i, j - i);
        if (!part.empty() && part != ".") {
            if (part == "..")
                return false; // must NOT escape the base folder
            if (!clean.empty())
                clean += '/';
            clean += part;
        }
        i = j + 1;
    }
    if (clean.empty())
        return false;
    out = clean;
    return true;
}

} // namespace cursestone::plugin
