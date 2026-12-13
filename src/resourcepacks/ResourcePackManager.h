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
// ResourcePackManager — owns the resource_packs/ folder at the server
// root. First run creates the folder and a default packs.yml; every boot
// then loads the configured stack in order (.zip or .mcpack archives)
// and answers the case-insensitive uuid lookups the 1.1.x login
// handshake performs.
#pragma once
#include "cursestone/CsExport.h"

#include "ResourcePack.h"

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace cursestone::resourcepacks {

class CS_API ResourcePackManager {
  public:
    explicit ResourcePackManager(const std::string& dataPath);

    // force_resources in packs.yml: clients must accept the announced
    // stack to join.
    bool resourcePacksRequired() const {
        return force_resources_;
    }
    // The loaded stack in packs.yml order.
    const std::vector<std::shared_ptr<ResourcePack>>& getResourceStack() const {
        return packs_;
    }
    // Manifest-uuid lookup, case-insensitive: the client echoes back the
    // announced id verbatim.
    std::shared_ptr<ResourcePack> getPackById(const std::string& uuid) const;

  private:
    // Creates the folder and the default packs.yml when missing.
    void ensureLayout();
    // Reads packs.yml and loads the listed archives; failures are logged
    // and skipped, the boot never aborts on a bad pack.
    void loadPackStack();

    std::string path_;
    bool force_resources_ = false;
    std::vector<std::shared_ptr<ResourcePack>> packs_;
    std::unordered_map<std::string, std::shared_ptr<ResourcePack>> packs_by_uuid_;
};

} // namespace cursestone::resourcepacks
