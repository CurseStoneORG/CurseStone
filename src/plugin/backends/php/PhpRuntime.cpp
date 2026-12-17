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
// PhpRuntime — engine startup/shutdown, entity handle registry.
#include "plugin/backends/php/PhpRuntime.h"
#include "plugin/backends/php/PhpBindings.h"
#include "plugin/backends/php/PhpGlue.h"
#include "plugin/api/BindRuntime.h" // Handles<T> — the shared generation registry
#include "plugin/backends/php/PhpPlugin.h"
#include "utils/MainLogger.hpp"
#include <cstring>

#include <sapi/embed/php_embed.h>
#include <Zend/zend_API.h>
#include <Zend/zend_exceptions.h>

namespace cursestone::plugin {

PhpRuntime& PhpRuntime::get() {
    static PhpRuntime inst;
    return inst;
}

bool PhpRuntime::startEngine(std::string& err) {
    if (php_embed_init(0, nullptr) != SUCCESS) {
        err = "php_embed_init failed";
        return false;
    }
    // The cs_* primitives first: the glue classes call them.
    zend_register_functions(nullptr, PhpBindings::functions(), nullptr, MODULE_PERSISTENT);
    // The CurseStone\* classes plugins see (PluginBase, Server, World...).
    // The glue travels as PHP source text, so the opening tag is stripped
    // for the eval; a glue failure carries the PHP error in the log.
    const char* glue = PhpGlue::source();
    const char* code = strstr(glue, "<?php");
    code = code ? code + 5 : glue;
    if (zend_eval_string(code, nullptr, "cursestone.phpglue") != SUCCESS) {
        err = "the embedded PHP API glue failed to evaluate";
        if (EG(exception)) {
            zval rv;
            zval* msg = zend_read_property_ex(zend_ce_exception, EG(exception),
                                              ZSTR_KNOWN(ZEND_STR_MESSAGE), 1, &rv);
            if (msg && Z_TYPE_P(msg) == IS_STRING)
                err += std::string(": ") + Z_STRVAL_P(msg);
            zend_clear_exception();
        }
        php_embed_shutdown();
        return false;
    }
    PhpBindings::stampGlueState();
    return true;
}

void PhpRuntime::stopEngine() {
    entities_.clear();
    nextEntityId_ = 0;
    current_ = nullptr;
    php_embed_shutdown();
}

bool PhpRuntime::acquire(std::string& err) {
    if (users_ == 0) {
        if (!startEngine(err))
            return false;
        utils::MainLogger::get().debug("[PHP] runtime started (" +
                                        std::string(PHP_VERSION) + ", embed SAPI)");
    }
    ++users_;
    return true;
}

void PhpRuntime::release() {
    if (users_ == 0)
        return;
    if (--users_ == 0)
        stopEngine();
}

int64_t PhpRuntime::makeEntityHandle(const std::shared_ptr<entity::Entity>& entity) {
    if (!entity)
        return 0;
    EntityBox box;
    box.obj = entity;
    box.generation = Handles<entity::Entity>::get().generation(entity.get());
    const int64_t id = ++nextEntityId_;
    entities_[id] = std::move(box);
    return id;
}

std::shared_ptr<entity::Entity> PhpRuntime::entityFromHandle(int64_t handle) {
    auto it = entities_.find(handle);
    if (it == entities_.end() || !it->second.obj)
        return nullptr;
    // The core bumps the generation on despawn: a mismatch means the
    // entity is gone even though the shared_ptr still holds a body.
    if (it->second.generation !=
        Handles<entity::Entity>::get().generation(it->second.obj.get()))
        return nullptr;
    return it->second.obj;
}

} // namespace cursestone::plugin
