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
// PhpPlugin — implementation. See the class header for the container
// shapes and lifecycle contract.
#include "plugin/backends/php/PhpPlugin.h"
#include "plugin/PluginManager.h"
#include "plugin/backends/php/PhpBindings.h"
#include "plugin/backends/php/PhpRuntime.h"
#include "plugin/backends/lua/LuaBindings.h" // apiCompatible()
#include "plugin/core/PluginRegistries.h"
#include "plugin/support/MiniYaml.h"
#include "plugin/support/PathSafe.h"
#include "command/CommandMap.h"
#include "diagnostics/DiagnosticEngine.h"
#include "event/EventManager.h"
#include "scheduler/CallbackTask.h"
#include "scheduler/ServerScheduler.h"
#include "Server.h"
#include "utils/MainLogger.hpp"
#include "plugin/backends/php/PhpEngine.h"
#include <Zend/zend_API.h>
#include <Zend/zend_exceptions.h>
#include <Zend/zend_compile.h>
#include <sapi/embed/php_embed.h>
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>

namespace cursestone::plugin {

namespace {

utils::MainLogger& log() {
    return utils::MainLogger::get();
}

// Compiler-style diagnostic block for every PHP discard path (the same
// shape the Lua backend renders).
void emitPhpDiag(int code, const std::string& title, const std::string& file,
                 const std::vector<std::string>& notes,
                 const std::vector<std::string>& help) {
    diagnostics::Diagnostic d;
    d.code = code;
    d.severity = diagnostics::DiagSeverity::Error;
    d.title = title;
    d.file = file;
    d.notes = notes;
    d.help = help;
    diagnostics::DiagEngine::emit(d);
}

// Temp-state manifest read (the same internal YAML parser the Lua
// loader and the PluginManager discovery use — never a Lua execution).
bool parseManifest(const std::string& text, std::string& name, std::string& version,
                   std::string& author, std::string& api, std::string& main) {
    lua_State* L = luaL_newstate();
    if (!L)
        return false;
    std::string err;
    bool ok = false;
    if (yaml::parseToLua(L, text, err) && lua_istable(L, -1)) {
        auto field = [&](const char* key) -> std::string {
            lua_getfield(L, -1, key);
            std::string v = lua_isstring(L, -1) ? lua_tostring(L, -1) : "";
            lua_pop(L, 1);
            return v;
        };
        name = field("name");
        version = field("version");
        author = field("author");
        api = field("api");
        main = field("main");
        ok = true;
    }
    lua_pop(L, lua_gettop(L));
    lua_close(L);
    return ok;
}

std::string classEntryPath(const std::string& mainClass) {
    // Author\Plugin\Main -> src/Author/Plugin/Main.php
    std::string rel = "src/";
    for (char c : mainClass)
        rel.push_back(c == '\\' ? '/' : c);
    rel += ".php";
    return rel;
}

// Reads the message property of the exception currently pending (the
// silent read walks zend_ce_exception's scope).
std::string pendingExceptionMessage() {
    if (!EG(exception))
        return {};
    zval rv;
    zval* msg = zend_read_property_ex(zend_ce_exception, EG(exception),
                                      ZSTR_KNOWN(ZEND_STR_MESSAGE), 1, &rv);
    if (msg && Z_TYPE_P(msg) == IS_STRING)
        return std::string(Z_STRVAL_P(msg), Z_STRLEN_P(msg));
    return "unknown PHP error";
}

} // namespace

PhpPlugin::PhpPlugin(std::string path, std::string dataRoot)
    : path_(std::move(path)), dataRoot_(std::move(dataRoot)) {
    namespace fs = std::filesystem;
    isPhar_ = path_.size() > 5 && path_.compare(path_.size() - 5, 5, ".phar") == 0;
    folderKey_ = isPhar_ ? fs::path(path_).stem().string()
                         : fs::path(path_).filename().string();
    dataDir_ = dataRoot_ + "/" + folderKey_;
    resourcesDir_ = isPhar_ ? "phar://" + fs::absolute(path_).string() + "/resources"
                            : path_ + "/resources";
}

PhpPlugin::~PhpPlugin() {
    if (enabled_)
        disable();
    dropCallbacks();
    if (!Z_ISUNDEF(mainObject_))
        zval_ptr_dtor(&mainObject_);
    if (engineAcquired_)
        PhpRuntime::get().release();
}

bool PhpPlugin::ensureDataDir() {
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::create_directories(dataDir_, ec);
    if (ec) {
        log().error("[" + name_ + "] could not create data folder '" + dataDir_ +
                    "': " + ec.message());
        return false;
    }
    return true;
}

bool PhpPlugin::loadManifest() {
    using diagnostics::DiagEngine;
    using diagnostics::DiagSeverity;
    namespace fs = std::filesystem;
    const std::string title = "Failed to load plugin '" + folderKey_ + "'";

    std::string text;
    if (!isPhar_) {
        std::ifstream in(path_ + "/plugin.yml", std::ios::binary);
        if (!in) {
            emitPhpDiag(1011, title, path_ + "/plugin.yml",
                        {"expected a manifest at " + path_ + "/plugin.yml"}, {});
            return false;
        }
        text.assign((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    } else {
        std::string err;
        if (!phar_.open(path_, err)) {
            emitPhpDiag(1011, title, path_, {"cannot read the phar archive: " + err},
                        {"Rebuild the .phar with a PHP 8 CLI (php -d phar.readonly=0)."});
            return false;
        }
        if (const std::string* m = phar_.entry("plugin.yml"))
            text = *m;
        if (text.empty()) {
            emitPhpDiag(1011, title, path_,
                        {"the archive carries no plugin.yml at its root"}, {});
            return false;
        }
    }

    std::string name, version, author, api, main;
    if (!parseManifest(text, name, version, author, api, main)) {
        emitPhpDiag(1011, title, path_ + "/plugin.yml", {"plugin.yml is not a valid YAML map"}, {});
        return false;
    }
    name_ = !name.empty() ? name : folderKey_;
    if (!version.empty())
        version_ = version;
    author_ = author;
    api_ = !api.empty() ? api : std::string(CURSESTONE_API);
    mainClass_ = main;

    // API gate: same rule the Lua backend applies (major must match, the
    // plugin's minor must not exceed the server's).
    bool exact = false;
    if (!apiCompatible(api_, &exact)) {
        emitPhpDiag(1012, title, path_ + "/plugin.yml",
                    {"declares API " + api_ + " but this server provides " + CURSESTONE_API},
                    {"Update the plugin (or the server) so the API major matches and the "
                     "plugin minor is not newer."});
        return false;
    }

    if (mainClass_.empty()) {
        emitPhpDiag(1012, title, path_ + "/plugin.yml",
                    {"plugin.yml has no 'main' — the entry class name is required for PHP "
                     "plugins"},
                    {"Set main to the entry class, e.g. main: MyPlugin\\Main"});
        return false;
    }
    // A path-style main belongs to the Lua backend; PHP plugins carry a
    // class name (PMMP convention).
    if (mainClass_.rfind(".php") == mainClass_.size() - 4 ||
        mainClass_.rfind(".lua") == mainClass_.size() - 4) {
        emitPhpDiag(1012, title, path_ + "/plugin.yml",
                    {"'main' must be a PHP entry class name, not a file path"},
                    {"Set main to the entry class, e.g. main: MyPlugin\\Main"});
        return false;
    }

    // The entry file must exist where the loader will run it from.
    const std::string rel = classEntryPath(mainClass_);
    std::string relSan;
    if (!sanitizeRelPath(rel, relSan)) {
        emitPhpDiag(1012, title, path_ + "/plugin.yml",
                    {"the 'main' class name resolves outside the plugin"}, {});
        return false;
    }
    if (isPhar_) {
        if (!phar_.entry(relSan)) {
            emitPhpDiag(1012, title, path_,
                        {"the archive has no entry file at " + relSan}, {});
            return false;
        }
    } else {
        std::error_code ec;
        if (!fs::exists(path_ + "/" + relSan, ec)) {
            emitPhpDiag(1012, title, path_ + "/" + relSan,
                        {"the entry file does not exist"}, {});
            return false;
        }
    }
    return true;
}

bool PhpPlugin::executeMain() {
    namespace fs = std::filesystem;
    const std::string title = "Failed to load plugin '" + name_ + "'";
    const std::string rel = classEntryPath(mainClass_);

    std::string entryAbs;
    if (isPhar_) {
        entryAbs = "phar://" + fs::absolute(path_).string() + "/" + rel;
    } else {
        entryAbs = path_ + "/" + rel;
    }

    PhpRuntime::get().setCurrent(this);
    zend_file_handle fh;
    zend_stream_init_filename(&fh, entryAbs.c_str());
    const bool ran = php_execute_script(&fh);
    zend_destroy_file_handle(&fh);
    if (!ran || EG(exception)) {
        std::string detail = ran ? pendingExceptionMessage() : "the entry file failed";
        if (EG(exception))
            detail += ": " + pendingExceptionMessage();
        emitPhpDiag(1013, title, entryAbs, {detail}, {});
        return false;
    }

    zend_string* cls = zend_string_init(mainClass_.c_str(), mainClass_.size(), 0);
    zend_class_entry* ce = zend_lookup_class(cls);
    zend_string_release(cls);
    if (!ce) {
        emitPhpDiag(1013, title, entryAbs,
                    {"class '" + mainClass_ + "' was not declared by the entry file"}, {});
        return false;
    }
    zend_class_entry* base = PhpBindings::pluginBaseCe();
    if (!base || !instanceof_function(ce, base)) {
        emitPhpDiag(1013, title, entryAbs,
                    {"class '" + mainClass_ + "' must extend CurseStone\\PluginBase"}, {});
        return false;
    }

    zval obj;
    object_init_ex(&obj, ce);
    // The glue constructor stamps the manifest metadata; a main class
    // may override __construct (call it when present, PMMP-style).
    zend_object* zobj = Z_OBJ(obj);
    if (zobj->ce->constructor) {
        zval ctorResult;
        ZVAL_UNDEF(&ctorResult);
        bool ctorBailedOut = false;
        // A fatal error in the constructor must not jump past the
        // process (the same bailout guard the callback paths use).
        zend_try {
            zend_call_known_instance_method_with_0_params(
                zobj->ce->constructor, zobj, &ctorResult);
        } zend_catch {
            ctorBailedOut = true;
        } zend_end_try();
        if (!Z_ISUNDEF(ctorResult))
            zval_ptr_dtor(&ctorResult);
        if (EG(exception) || ctorBailedOut) {
            if (EG(exception))
                zend_clear_exception();
            zval_ptr_dtor(&obj);
            emitPhpDiag(1013, title, entryAbs,
                        {ctorBailedOut ? "the main class constructor aborted by a fatal PHP error"
                                       : "the main class constructor threw"},
                        {});
            return false;
        }
    }
    mainObject_ = obj;
    return true;
}

bool PhpPlugin::load() {
    std::string err;
    if (!PhpRuntime::get().acquire(err)) {
        log().error("[PHP] " + err);
        return false;
    }
    engineAcquired_ = true;

    if (!loadManifest())
        return false;
    name_ = name_.empty() ? folderKey_ : name_;
    if (!ensureDataDir())
        return false;
    if (!executeMain())
        return false;
    consecutiveErrors_ = 0;
    breakerTripped_ = false;
    return true;
}

bool PhpPlugin::callHook(const char* method, bool reportDiag) {
    PhpRuntime::get().setCurrent(this);
    // Method-table keys are lowercased; build the lookup key that way.
    std::string lower(method);
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    zend_string* m = zend_string_init(lower.c_str(), lower.size(), 0);
    zval rv;
    ZVAL_UNDEF(&rv);
    bool ok = true;
    bool bailedOut = false;
    zend_object* zobj = Z_OBJ(mainObject_);
    zend_function* func = static_cast<zend_function*>(
        zend_hash_find_ptr(&zobj->ce->function_table, m));
    zend_string_release(m);
    if (!func || func->common.scope == PhpBindings::pluginBaseCe()) {
        // Missing hook or the untouched PluginBase default: nothing to run.
        return true;
    }
    // The same bailout guard the callback path uses: a fatal engine
    // error inside the hook must not jump past the process.
    zend_try {
        zend_call_known_instance_method_with_0_params(func, zobj, &rv);
    } zend_catch {
        bailedOut = true;
    } zend_end_try();
    if (!Z_ISUNDEF(rv))
        zval_ptr_dtor(&rv);
    if (!EG(exception) && !bailedOut)
        return true;
    std::string detail = std::string(method) + (bailedOut ? " aborted by a fatal PHP error"
                                                          : " threw");
    if (EG(exception)) {
        detail += ": " + pendingExceptionMessage();
        zend_clear_exception();
    }
    ok = false;
    if (reportDiag) {
        emitPhpDiag(1013, "Failed to load plugin '" + name_ + "'", path_, {detail}, {});
    } else {
        log().error("[" + name_ + "] error: " + detail);
    }
    return ok;
}

bool PhpPlugin::enable() {
    if (enabled_)
        return true;
    enabled_ = true;
    const bool ok = callHook("onEnable", true);
    if (!ok) {
        disable();
        return false;
    }
    log().debug("Plugin enabled: " + name_ + " v" + version_ +
                (!author_.empty() ? " by " + author_ : ""));
    return true;
}

void PhpPlugin::disable() {
    if (!enabled_)
        return;
    enabled_ = false;
    inDisable_ = true;
    callHook("onDisable", false);
    inDisable_ = false;

    // The Lua backend's teardown order: registrations out, listeners out,
    // callback refs dropped, tasks cancelled.
    registry::PluginRegistries::get().removeOwner(this);
    event::EventManager::get().unlistenAll(this);
    cancelAllTasks();
    dropCallbacks();
    log().debug("Plugin disabled: " + name_);
}

void PhpPlugin::addCallback(zval* callable) {
    zval stored;
    ZVAL_COPY(&stored, callable);
    callbacks_.push_back(stored);
}

void PhpPlugin::dropCallbacks() {
    // Cancelled tasks leave UNDEF slots behind; zval_ptr_dtor on an UNDEF
    // zval is a no-op, so a slot destroyed twice stays a single free.
    for (zval& cb : callbacks_)
        if (!Z_ISUNDEF(cb))
            zval_ptr_dtor(&cb);
    callbacks_.clear();
}

bool PhpPlugin::invokeCallable(zval* callable, uint32_t nargs, zval* params) {
    if (breakerTripped_)
        return false;
    PhpRuntime::get().setCurrent(this);
    zval rv;
    ZVAL_UNDEF(&rv);
    bool ok = false;
    bool bailedOut = false;
    // A fatal engine error inside the callback (stack exhaustion, the
    // memory limit) aborts the call with zend_bailout, a longjmp that
    // leaves the process when no bailout frame is active. The catch
    // drops the call and lets the breaker count it like any failure.
    zend_try {
        ok = call_user_function(CG(function_table), nullptr, callable, &rv, nargs,
                                params) == SUCCESS &&
             !EG(exception);
    } zend_catch {
        ok = false;
        bailedOut = true;
    } zend_end_try();
    if (!Z_ISUNDEF(rv))
        zval_ptr_dtor(&rv);
    if (ok) {
        if (!inDisable_)
            consecutiveErrors_ = 0;
        return true;
    }
    std::string detail =
        bailedOut ? "callback aborted by a fatal PHP error" : "callback threw";
    if (EG(exception)) {
        detail = pendingExceptionMessage();
        zend_clear_exception();
    }
    log().error("[" + name_ + "] error: " + detail);
    if (!inDisable_ && ++consecutiveErrors_ >= kMaxErrors) {
        breakerTripped_ = true;
        log().error("[" + name_ + "] disabled after " + std::to_string(consecutiveErrors_) +
                    " consecutive callback errors");
        // Defer the disable to the next tick: unlisting during dispatch
        // mutates the listener set the bus is walking.
        const std::string pluginName = name_;
        auto task = std::make_shared<scheduler::CallbackTask>([pluginName]() {
            auto* plugin = PluginManager::get().find(pluginName);
            if (plugin && plugin->kind()[0] == 'p' && plugin->isEnabled()) {
                plugin->disable();
            }
        });
        scheduler::ServerScheduler::get().scheduleSync(task, 0, 0);
    }
    return false;
}

bool PhpPlugin::invoke(zval* callable) {
    return invokeCallable(callable, 0, nullptr);
}

bool PhpPlugin::invokeCopy(zval* callable) {
    zval copy;
    ZVAL_COPY(&copy, callable);
    const bool ok = invokeCallable(&copy, 0, nullptr);
    zval_ptr_dtor(&copy);
    return ok;
}

void PhpPlugin::invokeSlot(size_t slot, uint32_t nargs, zval* params) {
    if (slot >= callbacks_.size())
        return;
    zval copy;
    ZVAL_COPY(&copy, &callbacks_[slot]);
    invokeCallable(&copy, nargs, params);
    zval_ptr_dtor(&copy);
}

void PhpPlugin::addTask(uint64_t id, size_t callbackSlot) {
    tasks_[id] = callbackSlot;
}

void PhpPlugin::cancelTask(uint64_t id) {
    auto it = tasks_.find(id);
    if (it == tasks_.end())
        return;
    scheduler::ServerScheduler::get().cancel(id);
    if (it->second < callbacks_.size() && !Z_ISUNDEF(callbacks_[it->second])) {
        zval_ptr_dtor(&callbacks_[it->second]);
        ZVAL_UNDEF(&callbacks_[it->second]);
    }
    tasks_.erase(it);
}

void PhpPlugin::cancelAllTasks() {
    for (const auto& [id, slot] : tasks_) {
        scheduler::ServerScheduler::get().cancel(id);
        if (slot < callbacks_.size() && !Z_ISUNDEF(callbacks_[slot])) {
            zval_ptr_dtor(&callbacks_[slot]);
            ZVAL_UNDEF(&callbacks_[slot]);
        }
    }
    tasks_.clear();
}

} // namespace cursestone::plugin
