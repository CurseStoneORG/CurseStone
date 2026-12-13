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
// ResourcePackManager.cpp — folder bootstrapping and pack stack loading.
#include "ResourcePackManager.h"

#include "utils/Config.h"
#include "utils/MainLogger.hpp"
#include "utils/PlatformCompat.h"

#include <cctype>
#include <cstring>
#include <filesystem>
#include <fstream>

namespace cursestone::resourcepacks {

namespace {

const char* const kDefaultPacksYml =
    "#This configuration file controls the resource packs served to clients.\n"
    "\n"
    "#Choose whether players must use your chosen resource packs to join the server.\n"
    "#NOTE: This will do nothing if there are no resource packs in the stack below.\n"
    "force_resources: false\n"
    "resource_stack:\n"
    "  #Resource packs here are applied from bottom to top. This means that resources\n"
    "  #in higher packs will override those in lower packs.\n"
    "  #Entries here must indicate the filename of the pack archive (zip or mcpack)\n"
    "  #placed in this folder.\n"
    "  #Example\n"
    "  # - natural.zip\n"
    "  # - vanilla.zip\n";

std::string lowered(std::string s) {
    for (char& c : s)
        c = (char)std::tolower((unsigned char)c);
    return s;
}

} // namespace

ResourcePackManager::ResourcePackManager(const std::string& dataPath) {
    path_ = dataPath + "/resource_packs";
    ensureLayout();
    loadPackStack();
}

void ResourcePackManager::ensureLayout() {
    auto& log = utils::MainLogger::get();

    if (!std::filesystem::exists(path_)) {
        ::mkdir(path_.c_str(), 0755);
        if (std::filesystem::is_directory(path_)) {
            log.debug("Created resource packs folder " + path_);
        } else {
            // Stack stays empty; every join keeps the no-pack handshake.
            log.error("Could not create the resource packs folder " + path_);
            return;
        }
    } else if (!std::filesystem::is_directory(path_)) {
        log.error(path_ + " is not a folder; resource packs stay disabled");
        return;
    }

    const std::string ymlPath = path_ + "/packs.yml";
    if (!std::filesystem::exists(ymlPath)) {
        std::ofstream out(ymlPath, std::ios::binary | std::ios::trunc);
        if (out) {
            out.write(kDefaultPacksYml,
                      (std::streamsize)std::strlen(kDefaultPacksYml));
            log.debug("Created default " + ymlPath);
        } else {
            log.error("Could not create default " + ymlPath);
        }
    }
}

void ResourcePackManager::loadPackStack() {
    auto& log = utils::MainLogger::get();

    if (!std::filesystem::is_directory(path_))
        return;

    utils::Config cfg;
    if (!cfg.loadYaml(path_ + "/packs.yml")) {
        log.error("Could not read " + path_ + "/packs.yml; resource packs stay disabled");
        return;
    }

    force_resources_ = cfg.getBool("force_resources", false);

    for (const auto& entry : cfg.getStringList("resource_stack", {})) {
        if (entry.empty())
            continue;
        const std::string packPath = path_ + "/" + entry;

        std::error_code ec;
        if (!std::filesystem::exists(packPath, ec) ||
            std::filesystem::is_directory(packPath, ec)) {
            log.critical("Could not load resource pack \"" + entry +
                         "\": file or directory not found");
            continue;
        }
        // Only archive packs can be streamed to clients; a directory pack
        // would need on-the-fly rezipping.
        std::string ext = std::filesystem::path(packPath).extension().string();
        for (char& c : ext)
            c = (char)std::tolower((unsigned char)c);
        if (ext != ".zip" && ext != ".mcpack") {
            log.critical("Could not load resource pack \"" + entry +
                         "\": format not recognized");
            continue;
        }

        std::string err;
        auto pack = ResourcePack::load(packPath, err);
        if (!pack) {
            log.critical("Could not load resource pack \"" + entry + "\": " + err);
            continue;
        }

        log.info("Loaded resource pack \"" + pack->name() + "\" v" + pack->version() +
                 " (" + std::to_string(pack->sizeBytes()) + " bytes)");
        packs_by_uuid_[lowered(pack->packId())] = pack;
        packs_.push_back(std::move(pack));
    }

    log.debug("Loaded " + std::to_string(packs_.size()) + " resource pack" +
              (packs_.size() == 1 ? "" : "s"));
}

std::shared_ptr<ResourcePack> ResourcePackManager::getPackById(
    const std::string& uuid) const {
    auto it = packs_by_uuid_.find(lowered(uuid));

    return it == packs_by_uuid_.end() ? nullptr : it->second;
}

} // namespace cursestone::resourcepacks
