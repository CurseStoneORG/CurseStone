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
// PhpGlue — the CurseStone\* PHP classes plugins program against,
// compiled into the binary and evaluated once per engine start. The
// classes are thin, typed wrappers over the cs_* primitives
// (PhpBindings.h): the glue adds the PHP object model (PluginBase
// inheritance, World/Player/Entity handle objects, Events constants),
// the primitives carry the behavior.
#pragma once
#include "cursestone/CsExport.h"

namespace cursestone::plugin {

/** @brief The embedded glue source (a single PHP script that declares
 *  the CurseStone namespace classes). */
class CS_API PhpGlue {
  public:
    static const char* source();
};

} // namespace cursestone::plugin
