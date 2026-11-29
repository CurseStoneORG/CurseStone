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

// SdkLink — plugin_api_sdk_link test body.
//
// The consumer shape of the SDK: this TU links libcursestone-sdk and
// only ADDRESSES exported symbols (it defines none of them). Any public
// class that loses its CS_API mark turns into an undefined reference
// here, which is exactly the failure this test exists to catch. The
// addressed surface grows as the plugin-API phases export more core
// classes (EventManager, CommandMap, registries...).
#include "Server.h"

int main() {
    // Address the exported singleton; do not drive it — construction
    // side effects belong to the server process, not this test. The
    // getCommandMap() probe forces a real load of the symbol, and is
    // safe against an unbooted server (header-inline accessor, null map
    // before Server::start()).
    auto& server = cursestone::Server::getInstance();
    return server.getCommandMap() == nullptr && &server == nullptr ? 1 : 0;
}
