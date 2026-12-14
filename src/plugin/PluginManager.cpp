/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
| |   | | | | '__/ __|/ _ \`--. \ __/ _ \| '_ \ / _ \
| \__/\ |_| | |  \__ \  __/\__/ / || (_) | | | |  __/
 \____/\__,_|_|  |___/\___\____/ \__\___/|_| |_|\___|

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
// PluginManager — implementation.
#include "plugin/PluginManager.h"
#include "plugin/backends/lua/LuaBindings.h" // CURSESTONE_API
#include "plugin/backends/lua/LuaPlugin.h"
#include "plugin/backends/php/PhpPlugin.h"
#include "plugin/support/MiniYaml.h"    // reads the `name` field of plugin.yml
#include "plugin/support/PharFile.h"
#include "plugin/backends/sdk/SdkPlugin.h"
#include "event/EventManager.h"
#include "event/plugin/PluginEnableEvent.h"
#include "event/plugin/PluginDisableEvent.h"
#include "Server.h"      // getCommandMap() for /plugins reload
#include "command/CommandMap.h"
#include "diagnostics/DiagnosticEngine.h"
#include "utils/MainLogger.hpp"
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <queue>
#include <set>
#include <system_error>

namespace cursestone::plugin {

namespace {

utils::MainLogger& log() {
    return utils::MainLogger::get();
}

std::string toLowerAscii(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    return s;
}

// Reads the plugin.yml fields of a folder using a temporary
// lua_State: parses the YAML (the binary's internal parser) but does
// not execute anything of the plugin. `name`/`main` stay "" when unreadable;
// the dependency lists stay empty.
struct ManifestFields {
    std::string name;
    std::string main;
    std::vector<std::string> depend;
    std::vector<std::string> softdepend;
    std::vector<std::string> loadBefore;
};

// Reads a plugin.yml field that may be a single string or a list of
// strings; anything else stays empty.
std::vector<std::string> manifestStringList(lua_State* L, int tableIdx, const char* key) {
    std::vector<std::string> out;
    lua_getfield(L, tableIdx, key);
    if (lua_istable(L, -1)) {
        lua_pushnil(L);
        while (lua_next(L, -2)) {
            if (lua_isstring(L, -1))
                out.emplace_back(lua_tostring(L, -1));
            lua_pop(L, 1);
        }
    } else if (lua_isstring(L, -1)) {
        out.emplace_back(lua_tostring(L, -1));
    }
    lua_pop(L, 1);
    return out;
}

ManifestFields manifestFields(const std::string& dir) {
    namespace fs = std::filesystem;
    ManifestFields out;
    std::error_code ec;
    if (!fs::exists(dir + "/plugin.yml", ec))
        return out;
    std::ifstream in(dir + "/plugin.yml", std::ios::binary);
    if (!in)
        return out;
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());

    lua_State* L = luaL_newstate();
    if (!L)
        return out;
    std::string err;
    if (yaml::parseToLua(L, text, err) && lua_istable(L, -1)) {
        auto field = [&](const char* key) -> std::string {
            lua_getfield(L, -1, key);
            std::string v = lua_isstring(L, -1) ? lua_tostring(L, -1) : "";
            lua_pop(L, 1);
            return v;
        };
        out.name = field("name");
        out.main = field("main");
        out.depend = manifestStringList(L, -1, "depend");
        out.softdepend = manifestStringList(L, -1, "softdepend");
        out.loadBefore = manifestStringList(L, -1, "loadBefore");
    }
    lua_pop(L, lua_gettop(L)); // stack emptied before closing the temporary state
    lua_close(L);
    return out;
}

// The plugin.yml fields of a .phar archive: the manifest travels inside
// the archive, extracted through the loader-side phar reader (the PHP
// engine is not running during discovery).
ManifestFields pharManifestFields(const std::string& archivePath) {
    ManifestFields out;
    PharFile phar;
    std::string err;
    if (!phar.open(archivePath, err))
        return out;
    const std::string* text = phar.entry("plugin.yml");
    if (!text || text->empty())
        return out;
    lua_State* L = luaL_newstate();
    if (!L)
        return out;
    std::string parseErr;
    if (yaml::parseToLua(L, *text, parseErr) && lua_istable(L, -1)) {
        auto field = [&](const char* key) -> std::string {
            lua_getfield(L, -1, key);
            std::string v = lua_isstring(L, -1) ? lua_tostring(L, -1) : "";
            lua_pop(L, 1);
            return v;
        };
        out.name = field("name");
        out.main = field("main");
        out.depend = manifestStringList(L, -1, "depend");
        out.softdepend = manifestStringList(L, -1, "softdepend");
        out.loadBefore = manifestStringList(L, -1, "loadBefore");
    }
    lua_pop(L, lua_gettop(L));
    lua_close(L);
    return out;
}

// true when a plugin.yml `main` names a shared library. Folder plugins
// are Lua-only now: a manifest pointing at a .so/.dll gets a migration
// hint instead of a native load — native plugins are BARE files in
// plugins/, with no manifest at all.
bool endsWithAny(const std::string& s, std::initializer_list<const char*> suffixes) {
    for (const char* suf : suffixes) {
        size_t n = std::strlen(suf);
        if (s.size() >= n && s.compare(s.size() - n, n, suf) == 0)
            return true;
    }
    return false;
}

bool isNativeMain(const std::string& main) {
    return endsWithAny(main, {".so", ".dll"});
}

bool isNativeFileName(const std::string& file) {
    return endsWithAny(file, {".so", ".dll"});
}

// A folder manifest routes to the PHP backend when its `main` carries a
// PMMP-style ENTRY CLASS NAME: everything that is neither the Lua path
// form (src/..., *.lua) nor empty. Empty keeps the Lua default entry.
bool isPhpFolderMain(const std::string& main) {
    if (main.empty() || endsWithAny(main, {".lua"}))
        return false;
    return main.compare(0, 4, "src/") != 0;
}

bool isPharFileName(const std::string& file) {
    return endsWithAny(file, {".phar"});
}

// The platform's own library extension and the foreign one. A bare
// MyPlugin.dll on Linux (or MyPlugin.so on Windows) is skipped with a
// hint when no platform-sibling exists — dlopen would only reject it
// with a confusing ELF/PE error.
#if defined(_WIN32)
const char* const kNativeExt = ".dll";
const char* const kNativeOtherExt = ".so";
#else
const char* const kNativeExt = ".so";
const char* const kNativeOtherExt = ".dll";
#endif

// Removes the commands a discarded plugin registered during onLoad from
// the CommandMap. The LuaCommand bridge is reload-safe
// (they re-resolve their plugin per execution), so this is map hygiene:
// a plugin that never made it into plugins_ must not leave /<cmd> behind.
void dropPluginCommands(PluginBase* p) {
    if (!p)
        return;
    if (CommandMap* map = Server::getInstance().getCommandMap())
        map->unregisterByOwner(p);
}

} // namespace

PluginManager& PluginManager::get() {
    static PluginManager inst;
    return inst;
}

void PluginManager::loadAll(const std::string& pluginsDir, const std::string& dataRoot) {
    namespace fs = std::filesystem;
    std::error_code ec;

    pluginsDir_ = pluginsDir; // for /plugins reload
    dataRoot_ = dataRoot;
    log().debug("Plugin API: " + std::string(CURSESTONE_API));

    // Create the plugins/ folder if it does not exist (first run).
    fs::create_directories(pluginsDir, ec);
    ec.clear();

    // Data root lives outside plugins/. Move the legacy location once.
    const std::string legacyRoot = pluginsDir + "/data_pl";
    if (fs::exists(legacyRoot, ec) && !fs::exists(dataRoot, ec)) {
        ec.clear();
        fs::rename(legacyRoot, dataRoot, ec);
        if (ec) {
            log().warn("[Plugins] Could not move " + legacyRoot + " to " + dataRoot + ": " +
                       ec.message());
        } else {
            log().info("[Plugins] Moved " + legacyRoot + " to " + dataRoot);
        }
    }
    ec.clear();
    fs::create_directories(dataRoot, ec);
    ec.clear();

    // ---- 1. scan — three discovery paths in one alphabetically ordered
    //         candidate list:
    //           * folders carrying plugin.yml -> Lua candidates (a
    //             class-style `main` routes the folder to PHP instead);
    //           * bare .phar files -> PHP candidates (the PMMP archive
    //             form, manifest read from inside the archive);
    //           * bare .so/.dll files -> native candidates (the CS_PLUGIN
    //             descriptor or the legacy vtable inside is the manifest,
    //             nothing else).
    //         Loose main.lua folders keep their migration warning; random
    //         folders and other files are silently ignored.
    struct Cand {
        bool native;        // false: folder or phar with plugin.yml.
        std::string path;   // plugin folder, .phar file or library file.
        std::string key;    // folder/stem: the data_pl identity.
        std::string name;   // pre-load display name: manifest name or stem.
        std::string main;   // manifest main field (Lua path or PHP class).
        bool php = false;   // true: the PHP backend runs this candidate.
        // Dependency lists (manifest peek or native descriptor peek) and
        // the backend split inside the native family.
        bool peeked = false;   // native only: descriptor peek succeeded.
        std::vector<std::string> depend;
        std::vector<std::string> softdepend;
        std::vector<std::string> loadBefore;
    };
    std::vector<Cand> cands;

    // Native files grouped by lowercase stem so the two platform flavors
    // of one plugin (MyPlugin.so + MyPlugin.dll) resolve to one candidate.
    struct NativeFile {
        std::string path;
        bool platformExt; // true when the extension matches this platform.
    };
    std::map<std::string, NativeFile> nativeByStem;

    fs::directory_iterator it(pluginsDir, ec);
    if (!ec) {
        for (const auto& entry : it) {
            std::error_code e2;
            if (entry.path().filename() == "data_pl")
                continue; // data, not plugin
            if (entry.is_directory(e2)) {
                std::string dir = entry.path().string();
                std::string folder = entry.path().filename().string();

                if (fs::exists(entry.path() / "plugin.yml", e2)) {
                    ManifestFields mf = manifestFields(dir);
                    if (isNativeMain(mf.main)) {
                        diagnostics::Diagnostic d;
                        d.code = 1003;
                        d.severity = diagnostics::DiagSeverity::Error;
                        d.title = "Failed to load plugin '" + folder + "'";
                        d.file = dir + "/plugin.yml";
                        d.notes.push_back("declares a native main ('" + mf.main +
                                          "'): native plugins are bare .so/.dll files dropped "
                                          "directly into plugins/ now — no folder, no manifest");
                        d.help.push_back("Move the library out to plugins/ and delete plugin.yml.");
                        diagnostics::DiagEngine::emit(d);
                        continue;
                    }
                    cands.push_back(Cand{false, dir, folder,
                                         !mf.name.empty() ? mf.name : folder, mf.main,
                                         isPhpFolderMain(mf.main)});
                    continue;
                }
                // A folder without plugin.yml is not a plugin. Warn only when it LOOKS
                // like a plugin attempt (a loose main.lua) to keep the log clean of
                // random user folders.
                std::error_code e3;
                if (fs::exists(entry.path() / "main.lua", e3)) {
                    diagnostics::Diagnostic d;
                    d.code = 1001;
                    d.severity = diagnostics::DiagSeverity::Error;
                    d.title = "Failed to load plugin '" + folder + "'";
                    d.notes.push_back(
                        "found main.lua without plugin.yml — the manifest is the only accepted "
                        "form (api/name/author/main)");
                    diagnostics::DiagEngine::emit(d);
                }
                continue;
            }

            std::string file = entry.path().filename().string();
            if (isPharFileName(file)) {
                // .phar plugins (the PMMP/Aquamarine archive form): the
                // manifest rides inside the archive, peeked without the
                // PHP engine for the dependency graph below.
                std::string stem = entry.path().stem().string();
                ManifestFields mf = pharManifestFields(entry.path().string());
                Cand c{false, entry.path().string(), stem,
                       !mf.name.empty() ? mf.name : stem, mf.main, true};
                c.depend = std::move(mf.depend);
                c.softdepend = std::move(mf.softdepend);
                c.loadBefore = std::move(mf.loadBefore);
                cands.push_back(std::move(c));
                continue;
            }
            if (!isNativeFileName(file))
                continue; // notes, other archives — not a plugin library.
            std::string stem = entry.path().stem().string();
            std::string ext = file.substr(stem.size()); // ".so" or ".dll"
            std::string stemKey = toLowerAscii(stem);
            NativeFile nf{entry.path().string(), ext == kNativeExt};
            auto ins = nativeByStem.emplace(stemKey, nf);
            if (!ins.second && nf.platformExt && !ins.first->second.platformExt) {
                // Second flavor of the same stem: the platform extension wins.
                ins.first->second = nf;
            }
        }
    }
    for (const auto& [stemKey, f] : nativeByStem) {
        if (!f.platformExt) {
            std::string hinted = fs::path(f.path).stem().string() + kNativeExt;
            diagnostics::Diagnostic d;
            d.code = 1008;
            d.severity = diagnostics::DiagSeverity::Error;
            d.title = "Failed to load plugin '" + fs::path(f.path).filename().string() + "'";
            d.file = f.path;
            d.notes.push_back(std::string("it is a ") + kNativeOtherExt + " build, but this " +
                              "platform loads " + kNativeExt);
            d.help.push_back("Drop '" + hinted + "' here instead.");
            diagnostics::DiagEngine::emit(d);
            continue;
        }
        std::string stem = fs::path(f.path).stem().string();
        cands.push_back(Cand{true, f.path, stem, stem, ""});
    }

    std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) {
        return a.path < b.path;
    });

    // killed[i] = refused (missing dep, duplicate, cycle): shared by the
    // duplicate pass and the dependency graph below.
    std::vector<bool> killed(cands.size(), false);

    // ---- 2b. dependency graph. Native candidates are peeked (dlopen +
    //          descriptor read, closed again) to learn their backend and
    //          dependency lists; Lua candidates carry theirs from
    //          plugin.yml. Then Kahn's algorithm orders the surviving
    //          candidates: hard deps load first (a missing dep or a hard
    //          cycle refuses the plugin with a diagnostic), soft deps and
    //          loadBefore only order when the named plugin exists.
    for (auto& c : cands) {
        if (!c.native)
            continue;
        SdkPlugin::Peek p = SdkPlugin::peek(c.path);
        if (!p.ok)
            continue; // not openable / not a plugin: load() reports the reason
        c.peeked = true;
        c.depend = std::move(p.depend);
        c.softdepend = std::move(p.softdepend);
        c.loadBefore = std::move(p.loadBefore);
    }

    // lowercase name -> candidate index, from the pre-load display name.
    // (A class-based native may rename itself in its descriptor; the
    // load-time duplicate check still catches that after load.)
    std::map<std::string, std::vector<size_t>> candByName;
    for (size_t i = 0; i < cands.size(); ++i)
        candByName[toLowerAscii(cands[i].name)].push_back(i);

    // edges[dep] = candidates that must load after dep; order receives
    // the dependency-respecting load sequence (subset of candidates).
    std::vector<std::vector<size_t>> edges(cands.size());
    std::vector<size_t> order;
    order.reserve(cands.size());

    auto findCand = [&](const std::string& depName) -> long {
        auto it = candByName.find(toLowerAscii(depName));
        if (it == candByName.end() || it->second.empty())
            return -1;
        // Deterministic: same-name candidates are already killed as
        // duplicates, so at most one survivor is ever referenced here.
        for (size_t idx : it->second)
            if (!killed[idx])
                return static_cast<long>(idx);
        return -1;
    };

    // Hard edges dep -> dependent; a missing hard dep refuses the
    // candidate right away (code 1009).
    for (size_t i = 0; i < cands.size(); ++i) {
        if (killed[i])
            continue;
        for (const std::string& dep : cands[i].depend) {
            long d = findCand(dep);
            if (d < 0) {
                diagnostics::Diagnostic dgn;
                dgn.code = 1009;
                dgn.severity = diagnostics::DiagSeverity::Error;
                dgn.title = "Failed to load plugin '" + cands[i].name + "'";
                dgn.file = cands[i].path;
                dgn.notes.push_back("missing required dependency '" + dep + "'");
                dgn.help.push_back("Install the dependency, or move it to "
                                   "softdepend if it is optional.");
                diagnostics::DiagEngine::emit(dgn);
                killed[i] = true;
            } else if (static_cast<size_t>(d) != i) {
                edges[static_cast<size_t>(d)].push_back(i);
            }
        }
    }

    // Hint edges: softdepend orders only when the target exists;
    // loadBefore X creates the edge i -> X (i loads first).
    for (size_t i = 0; i < cands.size(); ++i) {
        if (killed[i])
            continue;
        for (const std::string& dep : cands[i].softdepend) {
            long d = findCand(dep);
            if (d >= 0 && static_cast<size_t>(d) != i)
                edges[static_cast<size_t>(d)].push_back(i);
        }
        for (const std::string& later : cands[i].loadBefore) {
            long l = findCand(later);
            if (l >= 0 && static_cast<size_t>(l) != i)
                edges[i].push_back(static_cast<size_t>(l));
        }
    }

    // Kahn's algorithm with an alphabetical tie-break (by path) so the
    // order is reproducible across boots.
    {
        std::vector<size_t> indeg(cands.size(), 0);
        for (size_t i = 0; i < cands.size(); ++i)
            for (size_t j : edges[i])
                ++indeg[j];
        auto cmp = [&](size_t a, size_t b) { return cands[a].path > cands[b].path; };
        std::priority_queue<size_t, std::vector<size_t>, decltype(cmp)> ready(cmp);
        for (size_t i = 0; i < cands.size(); ++i)
            if (!killed[i] && indeg[i] == 0)
                ready.push(i);
        while (!ready.empty()) {
            size_t i = ready.top();
            ready.pop();
            order.push_back(i);
            for (size_t j : edges[i])
                if (--indeg[j] == 0)
                    ready.push(j);
        }
    }

    // Whatever Kahn could not schedule is stuck in a hard-dependency
    // cycle (soft edges point at real survivors of the same graph, they
    // cannot close a cycle on their own): refuse those too.
    std::vector<bool> ordered(cands.size(), false);
    for (size_t i : order)
        ordered[i] = true;
    for (size_t i = 0; i < cands.size(); ++i) {
        if (killed[i] || ordered[i])
            continue;
        diagnostics::Diagnostic d;
        d.code = 1009;
        d.severity = diagnostics::DiagSeverity::Error;
        d.title = "Failed to load plugin '" + cands[i].name + "'";
        d.file = cands[i].path;
        d.notes.push_back("circular dependency involving this plugin");
        d.help.push_back("Break the depend cycle between the plugins listed above.");
        diagnostics::DiagEngine::emit(d);
        killed[i] = true;
    }

    // ---- 2. duplicates. Mark every involved candidate for disable (not
    //         load), with a clear warning. Two keys on the SAME
    //         namespace: a) same data identity (folder name or file stem,
    //         case-insensitive) — their data_pl folders would collide;
    //         b) same plugin name (Lua manifest name, native stem).
    std::map<std::string, std::vector<size_t>> byDataKey;
    std::map<std::string, std::vector<size_t>> byName;
    for (size_t i = 0; i < cands.size(); ++i) {
        byDataKey[toLowerAscii(cands[i].key)].push_back(i);
        byName[toLowerAscii(cands[i].name)].push_back(i);
    }
    for (const auto& [key, idxs] : byDataKey) {
        if (idxs.size() < 2)
            continue;
        diagnostics::Diagnostic d;
        d.code = 1007;
        d.severity = diagnostics::DiagSeverity::Warn;
        d.title = std::to_string(idxs.size()) + " plugins share the data identity '" + key + "'";
        for (size_t k = 0; k < idxs.size(); ++k)
            d.notes.push_back(cands[idxs[k]].path);
        d.help.push_back(
            "All of them are disabled: their data_pl folders would collide. Keep one.");
        diagnostics::DiagEngine::emit(d);
        for (size_t i : idxs)
            killed[i] = true;
    }
    for (const auto& [key, idxs] : byName) {
        if (idxs.size() < 2)
            continue;
        diagnostics::Diagnostic d;
        d.code = 1007;
        d.severity = diagnostics::DiagSeverity::Warn;
        d.title = "there are " + std::to_string(idxs.size()) + " duplicate plugins named '" + key +
                  "'";
        for (size_t k = 0; k < idxs.size(); ++k)
            d.notes.push_back(cands[idxs[k]].path);
        d.help.push_back("All of them are disabled: keep only one copy.");
        diagnostics::DiagEngine::emit(d);
        for (size_t i : idxs)
            killed[i] = true;
    }

    // ---- 3. load + enable those that remain, in dependency order.
    //         Folder candidates run on the Lua or PHP backend (the
    //         manifest's main decides); .phar files run on PHP; bare
    //         files run on the native SDK backend (the CS_PLUGIN class
    //         surface —
    //         native libraries must carry the descriptor entry; one
    //         without it is refused with the 1008 diagnostic).
    //         Plugins that fail are discarded (the log already said why).
    //         A native descriptor name colliding with an already-accepted
    //         plugin is rejected here too — the name is unknowable before
    //         the library was opened.
    std::map<std::string, std::string> takenNames; // lowercase name -> loaded from path
    for (size_t idx : order) {
        if (killed[idx])
            continue;
        const Cand& cand = cands[idx];
        std::unique_ptr<PluginBase> p;
        if (cand.native)
            p = std::make_unique<SdkPlugin>(cand.path, dataRoot);
        else if (cand.php)
            p = std::make_unique<PhpPlugin>(cand.path, dataRoot);
        else
            p = std::make_unique<LuaPlugin>(cand.path, dataRoot);
        if (!p->load() || !p->enable()) {
            dropPluginCommands(p.get());
            // The reason is already on the console as a Diagnostic Engine
            // block (what failed, where, why, how to fix). Just log the
            // discard quietly for the file.
            log().debug("Plugin discarded: " + cand.path);
            continue;
        }
        auto taken = takenNames.find(toLowerAscii(p->name()));
        if (taken != takenNames.end()) {
            dropPluginCommands(p.get());
            diagnostics::Diagnostic d;
            d.code = 1007;
            d.severity = diagnostics::DiagSeverity::Error;
            d.title = "Failed to load plugin '" + p->name() + "'";
            d.file = cand.path;
            d.notes.push_back("duplicates the plugin already loaded from " + taken->second);
            diagnostics::DiagEngine::emit(d);
            continue;
        }
        takenNames.emplace(toLowerAscii(p->name()), cand.path);
        // Lifecycle notice (F4): the plugin is live at this point.
        event::plugin::PluginEnableEvent eev(p->name(), p->version(), p->kind());
        event::EventManager::get().call(eev);
        // One line per plugin: name, version and the enabled state —
        // the enable decision is the one that matters to the operator.
        diagnostics::DiagEngine::stageItem(p->name() + " v" + p->version() + " Enabled!");
        plugins_.push_back(std::move(p));
    }
}

size_t PluginManager::reloadAll() {
    // Main thread only (touches lua_States): /plugins reload reaches this
    // through ServerScheduler::scheduleSync from PluginsCommand.
    if (pluginsDir_.empty()) {
        log().error("[Plugins] Reload failed: no plugins folder has been scanned yet.");
        return plugins_.size();
    }
    log().info("[Plugins] Reloading all plugins...");
    disableAll();                    // onDisable + unlisten + cancel tasks
    unloadAll();                     // commands out of the map + lua_close
    loadAll(pluginsDir_, dataRoot_); // rescan + fresh load
    return plugins_.size();
}

void PluginManager::unloadAll() {
    // Plugin commands hold refs/callbacks into their runtime (a Lua
    // registry or a native library): remove them from the CommandMap first, or a
    // /<cmd> after the reload would touch a dead state / dlclose()d library.
    if (CommandMap* map = Server::getInstance().getCommandMap()) {
        for (auto& p : plugins_)
            map->unregisterByOwner(p.get());
    }
    // destroy each plugin (~LuaPlugin closes the state, ~SdkPlugin calls
    // onUnload + dlclose). The disable already happened (reloadAll ->
    // disableAll); if someone calls unloadAll directly, the dtors still
    // disable the plugins that remain active.
    plugins_.clear();
}

void PluginManager::disableAll() {
    for (auto& p : plugins_) {
        p->disable();
        // Lifecycle notice (F4): fired AFTER onDisable ran, observers only.
        event::plugin::PluginDisableEvent dev(p->name(), p->kind());
        event::EventManager::get().call(dev);
    }
}

std::vector<PluginManager::Info> PluginManager::list() const {
    std::vector<Info> out;
    out.reserve(plugins_.size());
    for (const auto& p : plugins_) {
        out.push_back(Info{p->name(), p->author(), p->version(), p->kind(), p->isEnabled()});
    }
    return out;
}

PluginBase* PluginManager::find(const std::string& name) const {
    for (const auto& p : plugins_) {
        if (p && p->name() == name)
            return p.get();
    }
    return nullptr;
}

}
