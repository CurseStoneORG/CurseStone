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

// SdkPlugin — implementation of the class-based plugin backend.
#include "plugin/backends/sdk/SdkPlugin.h"
#include "plugin/backends/sdk/CApiServer.h"
#include "cursestone/CsExport.h" // CS_CRT_FLAGS banner (W3 descriptor gate)
#include "cursestone/cursestone_api.h" // CsPluginInfo — the C API metadata
#include "plugin/core/PluginRegistries.h"
#include "event/EventManager.h"
#include "plugin/backends/lua/LuaBindings.h" // apiCompatible() + CURSESTONE_API
#include "plugin/support/PathSafe.h"
#include "Server.h"
#include "diagnostics/DiagnosticEngine.h"
#include "utils/MainLogger.hpp"
#include <cstddef>
#include <filesystem>
#include <string_view>
#include <vector>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace cursestone::plugin {

namespace {

namespace fs = std::filesystem;

utils::MainLogger& log() {
    return utils::MainLogger::get();
}

// Entry symbol names. kDescEntry/kCreateEntry are stamped by the
// CS_PLUGIN macro; kCEntry/kCInfo are the pure C API pair from
// cursestone_api.h. Kept as constants here (not in the public headers)
// so plugin authors always go through the macros or the documented C
// entry point and never spell them by hand.
#if defined(_WIN32)
const char* const kDescEntry = "cursestone_plugin_desc";
const char* const kCreateEntry = "cursestone_plugin_create";
const char* const kCEntry = "cursestone_plugin_entry";
const char* const kCInfo = "cursestone_plugin_info";
#else
constexpr const char* kDescEntry = "cursestone_plugin_desc";
constexpr const char* kCreateEntry = "cursestone_plugin_create";
constexpr const char* kCEntry = "cursestone_plugin_entry";
constexpr const char* kCInfo = "cursestone_plugin_info";
#endif

} // namespace

SdkPlugin::SdkPlugin(std::string libPath, std::string dataRoot)
    : libPath_(std::move(libPath)), dataRoot_(std::move(dataRoot)) {
    fs::path p(libPath_);
    stem_ = p.stem().string();
    name_ = stem_; // display name until the descriptor overrides it
    pluginsDir_ = p.parent_path().string();
    dataDir_ = (fs::path(dataRoot_) / stem_).string();
}

SdkPlugin::~SdkPlugin() {
    if (enabled_)
        disable();
    instance_.reset();
    cctx_.reset();
    config_.reset();
    logger_.reset();
    if (lib_) {
#if defined(_WIN32)
        FreeLibrary((HMODULE)lib_);
#else
        dlclose(lib_);
#endif
        lib_ = nullptr;
    }
}

SdkPlugin::Peek SdkPlugin::peek(const std::string& libPath) {
    Peek out;
#if defined(_WIN32)
    int wlen = MultiByteToWideChar(CP_UTF8, 0, libPath.c_str(), -1, nullptr, 0);
    std::wstring wpath((size_t)wlen, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, libPath.c_str(), -1, wpath.data(), wlen);
    void* lib = (void*)LoadLibraryW(wpath.c_str());
#else
    // RTLD_LAZY: peek() never calls plugin code beyond the descriptor
    // hook, so unresolved function symbols must not abort the open.
    void* lib = dlopen(libPath.c_str(), RTLD_LAZY | RTLD_LOCAL);
#endif
    if (!lib)
        return out; // dlopen error surfaces again at load() time with details

#if defined(_WIN32)
    void* descSym = (void*)GetProcAddress((HMODULE)lib, kDescEntry);
    void* entrySym = (void*)GetProcAddress((HMODULE)lib, kCEntry);
#else
    void* descSym = dlsym(lib, kDescEntry);
    void* entrySym = dlsym(lib, kCEntry);
#endif

    // One list copier for both metadata shapes (cs::PluginStringList and
    // CsStringList are POD {items, count} pairs of plugin-owned static
    // strings — pure C-ABI, see PluginDescriptor.h / cursestone_api.h).
    // Copy under a guard: the whole peek must NEVER let an exception
    // escape into the loader's discovery loop, where one malformed
    // library used to abort the boot before any diagnostic could print.
    auto copyList = [](const auto& l) {
        std::vector<std::string> v;
        v.reserve(l.count);
        for (uint32_t i = 0; i < l.count; ++i)
            v.emplace_back(l.items && l.items[i] ? l.items[i] : "");
        return v;
    };

    if (descSym) {
        using DescFn = const cs::PluginDescriptor* (*)(void);
        auto fn = reinterpret_cast<DescFn>(descSym);
        const cs::PluginDescriptor* desc = nullptr;
        try {
            desc = fn ? fn() : nullptr;
        } catch (...) {
            desc = nullptr;
        }
        if (desc) {
            out.ok = true;
            out.name = desc->name ? desc->name : "";
            try {
                out.depend = copyList(desc->depend);
                out.softdepend = copyList(desc->softdepend);
                out.loadBefore = copyList(desc->loadBefore);
            } catch (...) {
                out.ok = false;
                out.depend.clear();
                out.softdepend.clear();
                out.loadBefore.clear();
                out.name.clear();
            }
        }
    } else if (entrySym) {
        // Pure C API plugin: cursestone_plugin_info is optional and
        // versioned by its own size — a field is read only when the
        // reported size covers it.
        out.ok = true;
#if defined(_WIN32)
        void* infoSym = (void*)GetProcAddress((HMODULE)lib, kCInfo);
#else
        void* infoSym = dlsym(lib, kCInfo);
#endif
        if (infoSym) {
            using InfoFn = const CsPluginInfo* (*)(void);
            auto fn = reinterpret_cast<InfoFn>(infoSym);
            const CsPluginInfo* info = nullptr;
            try {
                info = fn();
            } catch (...) {
                info = nullptr;
            }
            if (info) {
                if (info->size >= offsetof(CsPluginInfo, name) + sizeof(const char*) &&
                    info->name && *info->name)
                    out.name = info->name;
                if (info->size >= offsetof(CsPluginInfo, depend) + sizeof(CsStringList)) {
                    try {
                        out.depend = copyList(info->depend);
                        out.softdepend = copyList(info->softdepend);
                        out.loadBefore = copyList(info->loadBefore);
                    } catch (...) {
                        out.depend.clear();
                        out.softdepend.clear();
                        out.loadBefore.clear();
                    }
                }
            }
        }
    }
    // Neither entry symbol = not a CurseStone plugin. The legacy C ABI
    // v1 was removed (its CurseStonePlugin_entry is history); load()
    // refuses the file with the actionable diagnostic (code 1008).

#if defined(_WIN32)
    FreeLibrary((HMODULE)lib);
#else
    dlclose(lib);
#endif
    return out;
}

bool SdkPlugin::load() {
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::create_directories(dataDir_, ec);
    if (ec) {
        log().error("[" + name_ + "] could not create data folder '" + dataDir_ + "': " +
                    ec.message());
        return false;
    }

#if defined(_WIN32)
    int wlen = MultiByteToWideChar(CP_UTF8, 0, libPath_.c_str(), -1, nullptr, 0);
    std::wstring wpath((size_t)wlen, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, libPath_.c_str(), -1, wpath.data(), wlen);
    lib_ = (void*)LoadLibraryW(wpath.c_str());
    if (!lib_) {
        log().error("[" + name_ + "] LoadLibrary failed for '" + libPath_ + "' (error " +
                    std::to_string(GetLastError()) + ")");
        return false;
    }
    void* descSym = (void*)GetProcAddress((HMODULE)lib_, kDescEntry);
    void* createSym = (void*)GetProcAddress((HMODULE)lib_, kCreateEntry);
#else
    lib_ = dlopen(libPath_.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!lib_) {
        const char* dlerr = dlerror();
        diagnostics::Diagnostic d;
        d.code = 1008;
        d.severity = diagnostics::DiagSeverity::Error;
        d.title = "Failed to load native plugin '" + stem_ + "'";
        d.file = libPath_;
        d.notes.push_back(std::string("dlopen failed: ") + (dlerr ? dlerr : "unknown error"));
        diagnostics::DiagEngine::emit(d);
        return false;
    }
    void* descSym = dlsym(lib_, kDescEntry);
    void* createSym = dlsym(lib_, kCreateEntry);
#endif

    // The pure C API entry wins over the descriptor pair: a plugin
    // exporting both runs on the C path.
    {
#if defined(_WIN32)
        void* entrySym = (void*)GetProcAddress((HMODULE)lib_, kCEntry);
#else
        void* entrySym = dlsym(lib_, kCEntry);
#endif
        if (entrySym)
            return loadCPlugin(entrySym);
    }

    if (!descSym || !createSym) {
        diagnostics::Diagnostic d;
        d.code = 1008;
        d.severity = diagnostics::DiagSeverity::Error;
        d.title = "Failed to load native plugin '" + stem_ + "'";
        d.file = libPath_;
        d.notes.push_back(std::string("this .so is not a CurseStone plugin: neither the C API "
                                      "entry ") +
                          kCEntry + " nor the SDK entry symbols " + kDescEntry + " / " +
                          kCreateEntry + " are present");
        d.notes.push_back("A library that only exports the old legacy C ABI "
                          "entry (CurseStonePlugin_entry) is no longer loadable: "
                          "the legacy C ABI v1 was removed.");
        d.help.push_back("This .so is not a plugin of the CurseStone SDK: "
                         "rebuild it against cursestone::sdk (link cursestone::sdk "
                         "and add the CS_PLUGIN(Class, ...) macro to the plugin's "
                         "translation unit), or implement cursestone_plugin_entry "
                         "from cursestone/cursestone_api.h.");
        diagnostics::DiagEngine::emit(d);
        return false;
    }

    using DescFn = const cs::PluginDescriptor* (*)(void);
    using CreateFn = cs::Plugin* (*)(void);
    auto descFn = reinterpret_cast<DescFn>(descSym);
    auto createFn = reinterpret_cast<CreateFn>(createSym);

    try {
        desc_ = descFn();
    } catch (const std::exception& e) {
        log().error("[" + name_ + "] descriptor hook threw an exception: " + e.what());
        return false;
    } catch (...) {
        log().error("[" + name_ + "] descriptor hook threw an unknown exception");
        return false;
    }
    if (!desc_) {
        log().error("[" + name_ + "] " + stem_ + ": cursestone_plugin_desc() returned null");
        return false;
    }

    if (desc_->name && *desc_->name)
        name_ = desc_->name;
    else
        log().warn("[" + name_ + "] descriptor carries no name — using the file stem '" +
                   stem_ + "'");
    if (desc_->version && *desc_->version)
        version_ = desc_->version;
    if (desc_->author && *desc_->author)
        author_ = desc_->author;

    // Same api-claim rule as the legacy backend: "" = built against this
    // SDK; an incompatible claim refuses the load with a clear message.
    const char* apiClaim = desc_->api && *desc_->api ? desc_->api : "";
    if (*apiClaim) {
        bool exact = false;
        if (!apiCompatible(apiClaim, &exact)) {
            diagnostics::Diagnostic d;
            d.code = 1002;
            d.severity = diagnostics::DiagSeverity::Error;
            d.title = "Failed to load native plugin '" + name_ + "'";
            d.file = libPath_;
            d.notes.push_back("built for plugin API " + std::string(apiClaim) +
                              ", but this server provides API " + CURSESTONE_API);
            d.help.push_back("Rebuild the plugin against API " +
                             std::string(CURSESTONE_API) + ".");
            diagnostics::DiagEngine::emit(d);
            return false;
        }
        if (!exact)
            log().debug("[" + name_ + "] declares plugin API " + apiClaim +
                        " while the server provides " + CURSESTONE_API +
                        " (compatible, but not exact)");
    }

    // ABI hash validation (F8): the CS_PLUGIN macro stamps the hash of
    // the SDK headers the plugin was compiled against. An empty claim is
    // accepted (older descriptors); a mismatch refuses the load with a
    // message that names both hashes.
    {
        const char* claim = desc_->abiHash ? desc_->abiHash : "";
        const char* mine = CURSESTONE_ABI_HASH;
        if (*claim && *mine && std::string_view(claim) != std::string_view(mine)) {
            diagnostics::Diagnostic d;
            d.code = 1010;
            d.severity = diagnostics::DiagSeverity::Error;
            d.title = "Failed to load native plugin '" + name_ + "'";
            d.file = libPath_;
            d.notes.push_back(std::string("ABI hash mismatch: the plugin was built against "
                                          "SDK headers with hash ") +
                              claim + ", but this server's SDK hash is " + mine);
            d.help.push_back("Rebuild the plugin against THIS server's SDK headers "
                             "(the installed cursestone::sdk package) - with the same "
                             "compiler, version and CRT model as the server build.");
            diagnostics::DiagEngine::emit(d);
            return false;
        }
    }

    // W3 — CRT configuration match (Windows). The banner field only
    // exists in descriptors stamped by THIS header set: every other case
    // is already resolved above (no claim = older, shorter descriptor
    // that must not be read past its end; stale claim = refused by the
    // hash gate). A Debug-built plugin inside a Release server — or the
    // reverse — flips the MSVC STL layout via _ITERATOR_DEBUG_LEVEL and
    // corrupts everything the two sides share; refuse BEFORE any plugin
    // code runs (createFn never happens on this path).
    {
        const char* mine = CS_CRT_FLAGS;
        const char* claim = desc_->abiHash ? desc_->abiHash : "";
        const char* theirs = desc_->crtFlags ? desc_->crtFlags : "";
        if (*mine && *theirs && *claim &&
            std::string_view(theirs) != std::string_view(mine)) {
            diagnostics::Diagnostic d;
            d.code = 1011;
            d.severity = diagnostics::DiagSeverity::Error;
            d.title = "Failed to load native plugin '" + name_ + "'";
            d.file = libPath_;
            d.notes.push_back(std::string("CRT mismatch: the plugin was built with the ") +
                              theirs + " CRT, but this server runs the " + mine +
                              " CRT (MSVC _DEBUG/_ITERATOR_DEBUG_LEVEL flip the STL "
                              "layout shared across the DLL boundary).");
            d.help.push_back("Rebuild the plugin in Release against this server's SDK "
                             "— Windows plugins must be built in Release.");
            diagnostics::DiagEngine::emit(d);
            return false;
        }
    }

    // Build the plugin object and inject its context BEFORE onLoad so the
    // hook already sees a fully wired getServer()/getLogger()/getConfig().
    try {
        instance_.reset(createFn());
    } catch (const std::exception& e) {
        log().error("[" + name_ + "] plugin object construction threw: " + e.what());
        return false;
    } catch (...) {
        log().error("[" + name_ + "] plugin object construction threw an unknown exception");
        return false;
    }
    if (!instance_) {
        log().error("[" + name_ + "] cursestone_plugin_create() returned null");
        return false;
    }

    logger_ = std::make_unique<cs::Logger>(name_.c_str());
    config_ = std::make_unique<cs::Config>((fs::path(dataDir_) / "config.yml").string());

    // One shared facade instance for every plugin: it is a stateless
    // view over the real singleton, so sharing costs nothing.
    static cs::Server apiServer(&Server::getInstance());
    instance_->backend_ = this;
    instance_->server_ = &apiServer;
    instance_->logger_ = logger_.get();
    instance_->config_ = config_.get();
    instance_->dataFolder_ = dataDir_;
    instance_->name_ = name_;
    instance_->version_ = version_;
    instance_->author_ = author_;

    try {
        if (!instance_->onLoad()) {
            log().error("[" + name_ + "] onLoad returned false — plugin discarded");
            instance_.reset();
            return false;
        }
    } catch (const std::exception& e) {
        log().error("[" + name_ + "] onLoad threw an exception: " + e.what());
        instance_.reset();
        return false;
    } catch (...) {
        log().error("[" + name_ + "] onLoad threw an unknown exception");
        instance_.reset();
        return false;
    }
    return true;
}

bool SdkPlugin::loadCPlugin(void* entrySym) {
    // Optional metadata, versioned by its own size: a field is read only
    // when the reported CsPluginInfo::size covers it, so plugins built
    // against a truncated struct never have their metadata read past
    // the end.
#if defined(_WIN32)
    void* infoSym = (void*)GetProcAddress((HMODULE)lib_, kCInfo);
#else
    void* infoSym = dlsym(lib_, kCInfo);
#endif
    if (infoSym) {
        using InfoFn = const CsPluginInfo* (*)(void);
        const CsPluginInfo* info = nullptr;
        try {
            info = reinterpret_cast<InfoFn>(infoSym)();
        } catch (...) {
            info = nullptr;
        }
        if (info) {
            if (info->size >= offsetof(CsPluginInfo, name) + sizeof(const char*) &&
                info->name && *info->name)
                name_ = info->name;
            else
                log().warn("[" + name_ + "] plugin info carries no name — using the file stem '" +
                           stem_ + "'");
            if (info->size >= offsetof(CsPluginInfo, version) + sizeof(const char*) &&
                info->version && *info->version)
                version_ = info->version;
            if (info->size >= offsetof(CsPluginInfo, author) + sizeof(const char*) &&
                info->author && *info->author)
                author_ = info->author;
        }
    }

    cctx_ = std::make_unique<CApiContext>(this, name_);
    logger_ = std::make_unique<cs::Logger>(name_.c_str());
    config_ = std::make_unique<cs::Config>((fs::path(dataDir_) / "config.yml").string());

    const CApiEntryResult result = cctx_->invokeEntry(entrySym);
    if (result != CApiEntryResult::Accepted) {
        if (result == CApiEntryResult::MajorMismatch) {
            // The entry refused this server's API major — the same
            // refusal the descriptor api claim gets, just answered by
            // the plugin itself instead of the loader.
            diagnostics::Diagnostic d;
            d.code = 1002;
            d.severity = diagnostics::DiagSeverity::Error;
            d.title = "Failed to load native plugin '" + name_ + "'";
            d.file = libPath_;
            d.notes.push_back("the plugin rejected this server's plugin API " +
                              std::string(CURSESTONE_API) +
                              ": it was built against a different API major");
            d.help.push_back("Rebuild the plugin against API " + std::string(CURSESTONE_API) +
                             ".");
            diagnostics::DiagEngine::emit(d);
        }
        cctx_.reset();
        logger_.reset();
        config_.reset();
        return false;
    }

    if (!cctx_->runOnLoad()) {
        log().error("[" + name_ + "] onLoad returned false — plugin discarded");
        cctx_.reset();
        logger_.reset();
        config_.reset();
        return false;
    }
    return true;
}

bool SdkPlugin::enable() {
    if (enabled_)
        return true;
    if (!cctx_ && !instance_)
        return false;
    enabled_ = true;
    if (instance_)
        instance_->enabled_ = true; // cs::Plugin::isEnabled() follows the backend

    if (cctx_) {
        if (!cctx_->runOnEnable()) {
            log().error("[" + name_ + "] onEnable returned false — plugin discarded");
            disable();
            return false;
        }
    } else {
        try {
            if (!instance_->onEnable()) {
                log().error("[" + name_ + "] onEnable returned false — plugin discarded");
                disable();
                return false;
            }
        } catch (const std::exception& e) {
            log().error("[" + name_ + "] onEnable threw an exception: " + e.what());
            disable();
            return false;
        } catch (...) {
            log().error("[" + name_ + "] onEnable threw an unknown exception");
            disable();
            return false;
        }
    }

    std::string line = "Plugin enabled: " + name_ + " v" + version_ + " [native]";
    if (!author_.empty())
        line += " by " + author_;
    log().info(line);
    return true;
}

void SdkPlugin::disable() {
    if (!enabled_)
        return;
    enabled_ = false;
    if (cctx_) {
        // The context runs the plugin's onDisable and cancels its own
        // tasks; the listeners and commands carry the owner tags the
        // matching unlistenAll()/unregisterByOwner() calls search for.
        cctx_->runOnDisable();
        event::EventManager::get().unlistenAll(cctx_.get());
    } else if (instance_) {
        try {
            instance_->onDisable();
        } catch (const std::exception& e) {
            log().error("[" + name_ + "] onDisable threw an exception: " + e.what());
        } catch (...) {
            log().error("[" + name_ + "] onDisable threw an unknown exception");
        }
        instance_->enabled_ = false;
        // Class-based listeners register with the cs::Plugin object as
        // owner; guarded because disable() can run before load() succeeded.
        event::EventManager::get().unlistenAll(instance_.get());
        registry::PluginRegistries::get().removeOwner(instance_.get());
    }
    log().debug("Plugin disabled: " + name_);
}

} // namespace cursestone::plugin
