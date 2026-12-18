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
// PHP bindings: the world handle surface, the sound/effect catalogs,
// the entity rows and the shared extension registries. World handles
// are NAME-KEYED (the glue World object carries the name; every call
// resolves against Server::getWorldByName, so an unloaded world answers
// null/false instead of dangling) — the same contract the Lua world
// handles follow.
#include "plugin/backends/php/PhpBindings.h"
#include "plugin/backends/php/PhpPlugin.h"
#include "plugin/backends/php/PhpRuntime.h"
#include "plugin/core/PluginRegistries.h"
#include "cursestone/Effects.h"
#include "item/Item.h"
#include "entity/EntityTypes.h"
#include "entity/Human.h"
#include "event/entity/EntityDamageEvent.h"
#include "scheduler/CallbackTask.h"
#include "scheduler/ServerScheduler.h"
#include "Server.h"
#include "Player.h"
#include "world/World.h"
#include "world/particle/ParticleNames.h"
#include "world/sound/SoundCatalog.h"
#include "plugin/backends/php/PhpEngine.h"
#include <Zend/zend_API.h>
#include <Zend/zend_exceptions.h>
#include <algorithm>
#include <limits>
#include <string>
#include <vector>

namespace cursestone::plugin {
namespace csphpdetail {

namespace {

#define CS_ARGINFO_BLOCK \
    CS_AI(ai0, 0) \
    CS_AI(ai1, 1) \
    CS_AI(ai2, 2) \
    CS_AI(ai3, 3) \
    CS_AI(ai4, 4) \
    CS_AI(ai5, 5) \
    CS_AI(ai6, 6) \
    CS_AI(ai7, 7) \
    CS_AI(ai8, 8)

CS_ARGINFO_BLOCK

PhpPlugin* needPlugin() {
    PhpPlugin* pl = csphp::plugin();
    if (!pl) {
        zend_throw_error(nullptr, "cs_* API called without an active PHP plugin context");
        return nullptr;
    }
    return pl;
}

// Resolves the world name every cs_world_* call carries as its first
// argument (already parsed by the caller); the RETURN_* macros of the
// caller handle the null case (WORLD_OR_NIL semantics).
world::World* worldArg(const char* name, size_t len) {
    return csphp::resolveWorld(std::string(name, len));
}

void pushVec3(zval* out, const math::Vector3& v) {
    array_init(out);
    csphp::addAssocDouble(out, "x", v.x);
    csphp::addAssocDouble(out, "y", v.y);
    csphp::addAssocDouble(out, "z", v.z);
}

int32_t clampInt32(zend_long v) {
    return static_cast<int32_t>(
        std::clamp<zend_long>(v, std::numeric_limits<int32_t>::min(),
                              std::numeric_limits<int32_t>::max()));
}

uint8_t effectIdArg(zend_long id) {
    return static_cast<uint8_t>(id >= 1 && id <= 255 ? id : 0);
}

void pushEffectInfo(zval* out, const cs::effects::EffectInfo& info) {
    array_init(out);
    csphp::addAssocLong(out, "id", info.id);
    csphp::addAssocString(out, "name", std::string(info.name));
    csphp::addAssocLong(out, "color", info.color);
    csphp::addAssocBool(out, "bad", info.bad);
    csphp::addAssocBool(out, "instant", info.instant);
    csphp::addAssocBool(out, "custom", info.custom);
}

void pushActiveEffect(zval* out, const entity::Effect& e) {
    array_init(out);
    csphp::addAssocLong(out, "id", static_cast<int64_t>(e.id()));
    csphp::addAssocString(out, "name", std::string(e.name()));
    csphp::addAssocLong(out, "duration", e.duration());
    csphp::addAssocLong(out, "amplifier", e.amplifier());
}

// Resolves the spawnParticle type argument: a catalog name or a raw
// protocol id 1..32.
int32_t particleTypeArg(const zval* v) {
    if (Z_TYPE_P(v) == IS_STRING) {
        int32_t id = -1;
        world::particle::particleFromName(std::string(Z_STRVAL_P(v), Z_STRLEN_P(v)), id);
        return id;
    }
    if (Z_TYPE_P(v) == IS_LONG) {
        const int32_t id = static_cast<int32_t>(Z_LVAL_P(v));
        return world::particle::isValidParticleType(id) ? id : -1;
    }
    return -1;
}

// Resolves the spawnEntity type argument: a mob name (aliases included)
// or a network id (vanilla or a registered plugin factory type).
int32_t entityTypeArg(const zval* v) {
    if (Z_TYPE_P(v) == IS_STRING) {
        int32_t id = -1;
        entity::mobTypeFromName(std::string(Z_STRVAL_P(v), Z_STRLEN_P(v)), &id);
        return id;
    }
    if (Z_TYPE_P(v) == IS_LONG) {
        const int32_t id = static_cast<int32_t>(Z_LVAL_P(v));
        if (entity::isValidMobType(id))
            return id;
        const auto* type = registry::PluginRegistries::get().findEntityType(id);
        return type && type->factory ? id : -1;
    }
    return -1;
}

void pushMobTable(zval* out, const world::MobEntity* m) {
    if (!m) {
        ZVAL_NULL(out);
        return;
    }
    array_init(out);
    csphp::addAssocLong(out, "id", m->eid);
    csphp::addAssocLong(out, "type", m->type);
    const char* name = entity::mobTypeName(m->type);
    csphp::addAssocString(out, "name", name ? name : "");
    csphp::addAssocDouble(out, "x", m->x);
    csphp::addAssocDouble(out, "y", m->y);
    csphp::addAssocDouble(out, "z", m->z);
    csphp::addAssocDouble(out, "yaw", m->yaw);
    csphp::addAssocDouble(out, "pitch", m->pitch);
}

bool resolveDamageCauseArg(const zval* v, event::entity::DamageCause* out) {
    using event::entity::DamageCause;
    if (!v || Z_TYPE_P(v) == IS_NULL) {
        *out = DamageCause::ENTITY_ATTACK;
        return true;
    }
    if (Z_TYPE_P(v) == IS_LONG) {
        const zend_long val = Z_LVAL_P(v);
        if (val < 0 || val > static_cast<zend_long>(DamageCause::MAGIC))
            return false;
        *out = static_cast<DamageCause>(val);
        return true;
    }
    if (Z_TYPE_P(v) == IS_STRING) {
        static const struct {
            const char* name;
            DamageCause cause;
        } kCauses[] = {
            {"custom", DamageCause::CUSTOM},
            {"entity_attack", DamageCause::ENTITY_ATTACK},
            {"contact", DamageCause::CONTACT},
            {"fall", DamageCause::FALL},
            {"lava", DamageCause::LAVA},
            {"fire", DamageCause::FIRE},
            {"fire_tick", DamageCause::FIRE_TICK},
            {"drowning", DamageCause::DROWNING},
            {"cactus", DamageCause::CACTUS},
            {"starvation", DamageCause::STARVATION},
            {"void", DamageCause::VOID},
            {"projectile", DamageCause::PROJECTILE},
            {"magic", DamageCause::MAGIC},
            {"entity_explosion", DamageCause::ENTITY_EXPLOSION},
            {"block_explosion", DamageCause::BLOCK_EXPLOSION},
        };
        const std::string key(Z_STRVAL_P(v), Z_STRLEN_P(v));
        for (const auto& c : kCauses) {
            if (key == c.name) {
                *out = c.cause;
                return true;
            }
        }
    }
    return false;
}

} // namespace

static PHP_FUNCTION(cs_world_seed) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(worldName, worldNameLen)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_NULL();
    ZVAL_LONG(return_value, w->seed());
}

static PHP_FUNCTION(cs_world_dimension) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(worldName, worldNameLen)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_NULL();
    ZVAL_LONG(return_value, w->dimension());
}

static PHP_FUNCTION(cs_world_gettime) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(worldName, worldNameLen)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_NULL();
    ZVAL_LONG(return_value, w->time());
}

static PHP_FUNCTION(cs_world_settime) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    zend_long t = 0;
    ZEND_PARSE_PARAMETERS_START(2, 2)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_LONG(t)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_FALSE;
    t = ((t % 24000) + 24000) % 24000;
    w->setTime(static_cast<int32_t>(t));
    // Push the new clock to the viewers immediately (a plugin-driven
    // change that only landed server-side leaves clients on the old sky
    // until the next periodic re-anchor).
    w->broadcastTimeSync();
    RETURN_TRUE;
}

static PHP_FUNCTION(cs_world_getblock) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    double x = 0, y = 0, z = 0;
    ZEND_PARSE_PARAMETERS_START(4, 4)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_DOUBLE(x)
    Z_PARAM_DOUBLE(y)
    Z_PARAM_DOUBLE(z)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_NULL();
    const int64_t bx = csphp::cellCoord(x);
    const int64_t by = csphp::cellCoord(y);
    const int64_t bz = csphp::cellCoord(z);
    if (EG(exception))
        RETURN_THROWS();
    if (by < 0 || by > 255)
        RETURN_LONG(0);
    ZVAL_LONG(return_value, w->getBlockId(static_cast<int32_t>(bx), static_cast<int32_t>(by),
                                          static_cast<int32_t>(bz)));
}

static PHP_FUNCTION(cs_world_getblockmeta) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    double x = 0, y = 0, z = 0;
    ZEND_PARSE_PARAMETERS_START(4, 4)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_DOUBLE(x)
    Z_PARAM_DOUBLE(y)
    Z_PARAM_DOUBLE(z)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_NULL();
    const int64_t bx = csphp::cellCoord(x);
    const int64_t by = csphp::cellCoord(y);
    const int64_t bz = csphp::cellCoord(z);
    if (EG(exception))
        RETURN_THROWS();
    if (by < 0 || by > 255)
        RETURN_LONG(0);
    ZVAL_LONG(return_value, w->getBlockData(static_cast<int32_t>(bx), static_cast<int32_t>(by),
                                            static_cast<int32_t>(bz)));
}

static PHP_FUNCTION(cs_world_setblock) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    double x = 0, y = 0, z = 0;
    zend_long id = 0, meta = 0;
    ZEND_PARSE_PARAMETERS_START(5, 6)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_DOUBLE(x)
    Z_PARAM_DOUBLE(y)
    Z_PARAM_DOUBLE(z)
    Z_PARAM_LONG(id)
    Z_PARAM_OPTIONAL
    Z_PARAM_LONG(meta)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_FALSE;
    const int64_t bx = csphp::cellCoord(x);
    const int64_t by = csphp::cellCoord(y);
    const int64_t bz = csphp::cellCoord(z);
    if (EG(exception))
        RETURN_THROWS();
    if (by < 0 || by > 255 || id < 0 || id > 255 || meta < 0 || meta > 15)
        RETURN_FALSE;
    // The chunk must be resident before the write (World::setBlock only
    // writes loaded chunks) and every viewer is refreshed afterwards —
    // the ghost-block contract the Lua surface follows.
    w->chunks().getChunk(static_cast<int32_t>(bx) >> 4, static_cast<int32_t>(bz) >> 4);
    w->setBlock(static_cast<int32_t>(bx), static_cast<int32_t>(by), static_cast<int32_t>(bz),
                static_cast<uint8_t>(id), static_cast<uint8_t>(meta));
    w->broadcastBlockUpdate(static_cast<int32_t>(bx), static_cast<int32_t>(by),
                            static_cast<int32_t>(bz));
    RETURN_TRUE;
}

static PHP_FUNCTION(cs_world_fill) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    double x1 = 0, y1 = 0, z1 = 0, x2 = 0, y2 = 0, z2 = 0;
    zend_long id = 0, meta = 0;
    ZEND_PARSE_PARAMETERS_START(8, 9)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_DOUBLE(x1)
    Z_PARAM_DOUBLE(y1)
    Z_PARAM_DOUBLE(z1)
    Z_PARAM_DOUBLE(x2)
    Z_PARAM_DOUBLE(y2)
    Z_PARAM_DOUBLE(z2)
    Z_PARAM_LONG(id)
    Z_PARAM_OPTIONAL
    Z_PARAM_LONG(meta)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_NULL();
    if (id < 0 || id > 255 || meta < 0 || meta > 15)
        RETURN_LONG(0);
    ZVAL_LONG(return_value,
              w->fillBlocks(static_cast<int32_t>(csphp::cellCoord(x1)),
                            static_cast<int32_t>(csphp::cellCoord(y1)),
                            static_cast<int32_t>(csphp::cellCoord(z1)),
                            static_cast<int32_t>(csphp::cellCoord(x2)),
                            static_cast<int32_t>(csphp::cellCoord(y2)),
                            static_cast<int32_t>(csphp::cellCoord(z2)),
                            static_cast<uint8_t>(id), static_cast<uint8_t>(meta)));
}

static PHP_FUNCTION(cs_world_setblocks) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    zval* cells = nullptr;
    ZEND_PARSE_PARAMETERS_START(2, 2)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_ARRAY(cells)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_NULL();
    const zend_long len = zend_array_count(Z_ARRVAL_P(cells));
    if (len % 5 != 0) {
        zend_argument_value_error(2, "cell list must hold 5 numbers per cell (x, y, z, id, meta)");
        RETURN_THROWS();
    }
    if (len / 5 > World::FILL_MAX_VOLUME)
        RETURN_LONG(-1);
    // Five numbers per cell (x, y, z, id, meta), flat — the undo/paste
    // shape the Lua surface hands to the same core call.
    std::vector<double> nums;
    nums.reserve(static_cast<size_t>(len));
    zval* item = nullptr;
    ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(cells), item) {
        if (!item || (Z_TYPE_P(item) != IS_LONG && Z_TYPE_P(item) != IS_DOUBLE))
            RETURN_LONG(0);
        nums.push_back(zval_get_double(item));
    }
    ZEND_HASH_FOREACH_END();
    std::vector<World::BlockWrite> writes;
    writes.reserve(nums.size() / 5);
    for (size_t i = 0; i + 4 < nums.size(); i += 5) {
        const zend_long id = static_cast<zend_long>(nums[i + 3]);
        const zend_long meta = static_cast<zend_long>(nums[i + 4]);
        if (id < 0 || id > 255 || meta < 0 || meta > 15)
            RETURN_LONG(0);
        writes.push_back(World::BlockWrite{static_cast<int32_t>(csphp::cellCoord(nums[i])),
                                           static_cast<int32_t>(csphp::cellCoord(nums[i + 1])),
                                           static_cast<int32_t>(csphp::cellCoord(nums[i + 2])),
                                           static_cast<uint8_t>(id), static_cast<uint8_t>(meta)});
    }
    ZVAL_LONG(return_value, w->setBlocks(writes.data(), static_cast<int32_t>(writes.size())));
}

static PHP_FUNCTION(cs_world_getblocks) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    double x1 = 0, y1 = 0, z1 = 0, x2 = 0, y2 = 0, z2 = 0;
    ZEND_PARSE_PARAMETERS_START(7, 7)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_DOUBLE(x1)
    Z_PARAM_DOUBLE(y1)
    Z_PARAM_DOUBLE(z1)
    Z_PARAM_DOUBLE(x2)
    Z_PARAM_DOUBLE(y2)
    Z_PARAM_DOUBLE(z2)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_NULL();
    std::vector<uint8_t> out;
    const int32_t n = w->readBlockRegion(static_cast<int32_t>(csphp::cellCoord(x1)),
                                         static_cast<int32_t>(csphp::cellCoord(y1)),
                                         static_cast<int32_t>(csphp::cellCoord(z1)),
                                         static_cast<int32_t>(csphp::cellCoord(x2)),
                                         static_cast<int32_t>(csphp::cellCoord(y2)),
                                         static_cast<int32_t>(csphp::cellCoord(z2)), out);
    if (EG(exception))
        RETURN_THROWS();
    if (n < 0)
        RETURN_NULL();
    array_init(return_value);
    for (const uint8_t v : out)
        add_next_index_long(return_value, v);
}

static PHP_FUNCTION(cs_world_getspawn) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(worldName, worldNameLen)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_NULL();
    pushVec3(return_value, w->spawn());
}

static PHP_FUNCTION(cs_world_setspawn) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    double x = 0, y = 0, z = 0;
    ZEND_PARSE_PARAMETERS_START(4, 4)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_DOUBLE(x)
    Z_PARAM_DOUBLE(y)
    Z_PARAM_DOUBLE(z)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_FALSE;
    w->setSpawn(mcp_v3(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)));
    RETURN_TRUE;
}

static PHP_FUNCTION(cs_world_getplayers) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(worldName, worldNameLen)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_NULL();
    array_init(return_value);
    for (const auto& p : Server::getInstance().playersSnapshot()) {
        if (p && p->getWorld() == w)
            add_next_index_string(return_value, const_cast<char*>(p->getName().c_str()));
    }
}

static PHP_FUNCTION(cs_world_playercount) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(worldName, worldNameLen)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_NULL();
    int64_t n = 0;
    for (const auto& p : Server::getInstance().playersSnapshotRef()) {
        if (p && p->getWorld() == w)
            ++n;
    }
    ZVAL_LONG(return_value, n);
}

static PHP_FUNCTION(cs_world_ischunkloaded) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    double cx = 0, cz = 0;
    ZEND_PARSE_PARAMETERS_START(3, 3)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_DOUBLE(cx)
    Z_PARAM_DOUBLE(cz)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_NULL();
    ZVAL_BOOL(return_value,
              w->chunks().getChunkIfLoaded(static_cast<int32_t>(csphp::cellCoord(cx)),
                                           static_cast<int32_t>(csphp::cellCoord(cz))) != nullptr
                  ? 1
                  : 0);
}

static PHP_FUNCTION(cs_world_chunkcount) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(worldName, worldNameLen)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_NULL();
    ZVAL_LONG(return_value, w->chunkCount());
}

static PHP_FUNCTION(cs_world_generator) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(worldName, worldNameLen)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_NULL();
    ZVAL_STRING(return_value, const_cast<char*>(w->config().generator.c_str()));
}

static PHP_FUNCTION(cs_world_isdefault) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(worldName, worldNameLen)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_NULL();
    ZVAL_BOOL(return_value, Server::getInstance().getDefaultWorld() == w ? 1 : 0);
}

static PHP_FUNCTION(cs_world_save) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(worldName, worldNameLen)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_NULL();
    ZVAL_BOOL(return_value, w->save() >= 0 ? 1 : 0);
}

static PHP_FUNCTION(cs_world_unload) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(worldName, worldNameLen)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_FALSE;
    ZVAL_BOOL(return_value, Server::getInstance().unloadWorld(w->name()) ? 1 : 0);
}

static PHP_FUNCTION(cs_world_spawnparticle) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    double x = 0, y = 0, z = 0;
    zval* type = nullptr;
    zend_long data = 0;
    ZEND_PARSE_PARAMETERS_START(5, 6)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_DOUBLE(x)
    Z_PARAM_DOUBLE(y)
    Z_PARAM_DOUBLE(z)
    Z_PARAM_ZVAL(type)
    Z_PARAM_OPTIONAL
    Z_PARAM_LONG(data)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_FALSE;
    const int32_t id = particleTypeArg(type);
    ZVAL_BOOL(return_value, id >= 0 && w->spawnParticle(id, static_cast<float>(x),
                                                        static_cast<float>(y),
                                                        static_cast<float>(z),
                                                        static_cast<int32_t>(data))
                                  ? 1
                                  : 0);
}

static PHP_FUNCTION(cs_world_spawnblockparticles) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    double x = 0, y = 0, z = 0;
    zend_long id = 0, meta = 0;
    ZEND_PARSE_PARAMETERS_START(5, 6)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_DOUBLE(x)
    Z_PARAM_DOUBLE(y)
    Z_PARAM_DOUBLE(z)
    Z_PARAM_LONG(id)
    Z_PARAM_OPTIONAL
    Z_PARAM_LONG(meta)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_FALSE;
    const int64_t bx = csphp::cellCoord(x);
    const int64_t by = csphp::cellCoord(y);
    const int64_t bz = csphp::cellCoord(z);
    if (EG(exception))
        RETURN_THROWS();
    if (id < 0 || id > 255 || meta < 0 || meta > 15)
        RETURN_FALSE;
    w->broadcastBlockParticles(static_cast<int32_t>(bx), static_cast<int32_t>(by),
                               static_cast<int32_t>(bz), static_cast<uint8_t>(id),
                               static_cast<uint8_t>(meta));
    RETURN_TRUE;
}

static PHP_FUNCTION(cs_world_splashparticles) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    double x = 0, y = 0, z = 0;
    zend_long rgb = 0;
    ZEND_PARSE_PARAMETERS_START(5, 5)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_DOUBLE(x)
    Z_PARAM_DOUBLE(y)
    Z_PARAM_DOUBLE(z)
    Z_PARAM_LONG(rgb)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_FALSE;
    ZVAL_BOOL(return_value, rgb >= 0 && rgb <= 0xFFFFFF &&
                                w->spawnSplashParticles(static_cast<float>(x),
                                                        static_cast<float>(y),
                                                        static_cast<float>(z),
                                                        static_cast<uint32_t>(rgb))
                                ? 1
                                : 0);
}

static PHP_FUNCTION(cs_world_playsound) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    double x = 0, y = 0, z = 0, pitch = 0;
    char* sound = nullptr;
    size_t len = 0;
    ZEND_PARSE_PARAMETERS_START(5, 6)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_DOUBLE(x)
    Z_PARAM_DOUBLE(y)
    Z_PARAM_DOUBLE(z)
    Z_PARAM_STRING(sound, len)
    Z_PARAM_OPTIONAL
    Z_PARAM_DOUBLE(pitch)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_FALSE;
    ZVAL_BOOL(return_value, w->playSound(std::string(sound, len), static_cast<float>(x),
                                         static_cast<float>(y), static_cast<float>(z),
                                         static_cast<float>(pitch))
                                ? 1
                                : 0);
}

static PHP_FUNCTION(cs_world_levelevent) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    zend_long evid = 0;
    double x = 0, y = 0, z = 0;
    zend_long data = 0;
    ZEND_PARSE_PARAMETERS_START(5, 6)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_LONG(evid)
    Z_PARAM_DOUBLE(x)
    Z_PARAM_DOUBLE(y)
    Z_PARAM_DOUBLE(z)
    Z_PARAM_OPTIONAL
    Z_PARAM_LONG(data)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_FALSE;
    w->levelEvent(static_cast<int16_t>(evid), static_cast<float>(x), static_cast<float>(y),
                  static_cast<float>(z), static_cast<int32_t>(data));
    RETURN_TRUE;
}

static PHP_FUNCTION(cs_sounds_list) {
    ZEND_PARSE_PARAMETERS_NONE();
    array_init(return_value);
    const size_t n = cursestone::world::sound::SoundCatalog::count();
    for (size_t i = 0; i < n; ++i) {
        const auto* s = cursestone::world::sound::SoundCatalog::at(i);
        if (!s)
            break;
        zval row;
        array_init(&row);
        csphp::addAssocLong(&row, "id", s->id);
        csphp::addAssocString(&row, "name", s->name);
        // The list takes the row's reference; no dtor here.
        add_next_index_zval(return_value, &row);
    }
}

static PHP_FUNCTION(cs_world_spawnfloatingtext) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    double x = 0, y = 0, z = 0;
    char* text = nullptr;
    size_t len = 0;
    zend_long ttl = 0;
    ZEND_PARSE_PARAMETERS_START(5, 6)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_DOUBLE(x)
    Z_PARAM_DOUBLE(y)
    Z_PARAM_DOUBLE(z)
    Z_PARAM_STRING(text, len)
    Z_PARAM_OPTIONAL
    Z_PARAM_LONG(ttl)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_NULL();
    const int64_t id =
        w->spawnFloatingText(x, y, z, std::string(text, len), static_cast<int32_t>(ttl));
    if (id < 0)
        RETURN_NULL(); // per-world cap reached
    ZVAL_LONG(return_value, id);
}

static PHP_FUNCTION(cs_world_movefloatingtext) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    zend_long id = 0;
    double x = 0, y = 0, z = 0;
    ZEND_PARSE_PARAMETERS_START(5, 5)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_LONG(id)
    Z_PARAM_DOUBLE(x)
    Z_PARAM_DOUBLE(y)
    Z_PARAM_DOUBLE(z)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_FALSE;
    ZVAL_BOOL(return_value,
              w->moveFloatingText(static_cast<int64_t>(id), x, y, z) ? 1 : 0);
}

static PHP_FUNCTION(cs_world_setfloatingtext) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    zend_long id = 0;
    char* text = nullptr;
    size_t len = 0;
    ZEND_PARSE_PARAMETERS_START(3, 3)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_LONG(id)
    Z_PARAM_STRING(text, len)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_FALSE;
    ZVAL_BOOL(return_value,
              w->setFloatingText(static_cast<int64_t>(id), std::string(text, len)) ? 1 : 0);
}

static PHP_FUNCTION(cs_world_setfloatingtexttitle) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    zend_long id = 0;
    char* text = nullptr;
    size_t len = 0;
    ZEND_PARSE_PARAMETERS_START(3, 3)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_LONG(id)
    Z_PARAM_STRING(text, len)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_FALSE;
    ZVAL_BOOL(return_value,
              w->setFloatingTextTitle(static_cast<int64_t>(id), std::string(text, len)) ? 1 : 0);
}

static PHP_FUNCTION(cs_world_setfloatingtextbody) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    zend_long id = 0;
    char* text = nullptr;
    size_t len = 0;
    ZEND_PARSE_PARAMETERS_START(3, 3)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_LONG(id)
    Z_PARAM_STRING(text, len)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_FALSE;
    ZVAL_BOOL(return_value,
              w->setFloatingTextBody(static_cast<int64_t>(id), std::string(text, len)) ? 1 : 0);
}

static PHP_FUNCTION(cs_world_setfloatingtextvisible) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    zend_long id = 0;
    zend_bool visible = 0;
    ZEND_PARSE_PARAMETERS_START(3, 3)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_LONG(id)
    Z_PARAM_BOOL(visible)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_FALSE;
    ZVAL_BOOL(return_value,
              w->setFloatingTextVisible(static_cast<int64_t>(id), visible != 0) ? 1 : 0);
}

static PHP_FUNCTION(cs_world_setfloatingtextfollow) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    zend_long id = 0, target = 0;
    ZEND_PARSE_PARAMETERS_START(3, 3)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_LONG(id)
    Z_PARAM_LONG(target)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_FALSE;
    ZVAL_BOOL(return_value,
              w->setFloatingTextFollow(static_cast<int64_t>(id), static_cast<int64_t>(target))
                  ? 1
                  : 0);
}

static PHP_FUNCTION(cs_world_setfloatingtextfollowplayer) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    zend_long id = 0;
    char* name = nullptr;
    size_t len = 0;
    ZEND_PARSE_PARAMETERS_START(3, 3)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_LONG(id)
    Z_PARAM_STRING(name, len)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_FALSE;
    ZVAL_BOOL(return_value,
              w->setFloatingTextFollowPlayer(static_cast<int64_t>(id), std::string(name, len))
                  ? 1
                  : 0);
}

static PHP_FUNCTION(cs_world_setfloatingtextviewers) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    zend_long id = 0;
    zval* viewers = nullptr;
    ZEND_PARSE_PARAMETERS_START(3, 3)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_LONG(id)
    Z_PARAM_ZVAL(viewers)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_FALSE;
    std::vector<std::string> names;
    if (viewers && Z_TYPE_P(viewers) == IS_ARRAY) {
        zval* item = nullptr;
        ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(viewers), item) {
            if (item && Z_TYPE_P(item) == IS_STRING)
                names.emplace_back(Z_STRVAL_P(item), Z_STRLEN_P(item));
        }
        ZEND_HASH_FOREACH_END();
    }
    ZVAL_BOOL(return_value,
              w->setFloatingTextViewers(static_cast<int64_t>(id), std::move(names)) ? 1 : 0);
}

static PHP_FUNCTION(cs_world_getfloatingtexts) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(worldName, worldNameLen)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_NULL();
    auto list = w->floatingTexts();
    array_init(return_value);
    for (const auto& t : list) {
        zval row;
        array_init(&row);
        csphp::addAssocLong(&row, "id", t.id);
        csphp::addAssocDouble(&row, "x", t.x);
        csphp::addAssocDouble(&row, "y", t.y);
        csphp::addAssocDouble(&row, "z", t.z);
        csphp::addAssocString(&row, "text", t.text);
        csphp::addAssocString(&row, "title", t.title);
        csphp::addAssocString(&row, "body", t.body);
        csphp::addAssocBool(&row, "visible", t.visible);
        csphp::addAssocLong(&row, "follow", t.followTarget);
        // The list takes the row's reference; no dtor here.
        add_next_index_zval(return_value, &row);
    }
}

static PHP_FUNCTION(cs_world_removefloatingtext) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    zend_long id = 0;
    ZEND_PARSE_PARAMETERS_START(2, 2)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_LONG(id)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_FALSE;
    ZVAL_BOOL(return_value, w->removeFloatingText(static_cast<int64_t>(id)) ? 1 : 0);
}

static PHP_FUNCTION(cs_world_spawnentity) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    zval* type = nullptr;
    double x = 0, y = 0, z = 0, yaw = 0, pitch = 0;
    ZEND_PARSE_PARAMETERS_START(5, 7)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_ZVAL(type)
    Z_PARAM_DOUBLE(x)
    Z_PARAM_DOUBLE(y)
    Z_PARAM_DOUBLE(z)
    Z_PARAM_OPTIONAL
    Z_PARAM_DOUBLE(yaw)
    Z_PARAM_DOUBLE(pitch)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_NULL();
    const int32_t id = entityTypeArg(type);
    if (id < 0)
        RETURN_NULL();
    const int64_t eid = w->spawnMob(id, x, y, z, static_cast<float>(yaw),
                                    static_cast<float>(pitch));
    if (eid < 0)
        RETURN_NULL(); // cap reached / invalid position
    ZVAL_LONG(return_value, eid);
}

static PHP_FUNCTION(cs_world_moveentity) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    zend_long id = 0;
    double x = 0, y = 0, z = 0, yaw = -9999.0, pitch = -9999.0;
    ZEND_PARSE_PARAMETERS_START(5, 7)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_LONG(id)
    Z_PARAM_DOUBLE(x)
    Z_PARAM_DOUBLE(y)
    Z_PARAM_DOUBLE(z)
    Z_PARAM_OPTIONAL
    Z_PARAM_DOUBLE(yaw)
    Z_PARAM_DOUBLE(pitch)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_FALSE;
    // The sentinel keeps the recorded rotation when the caller only
    // wants to reposition.
    float useYaw = static_cast<float>(yaw);
    float usePitch = static_cast<float>(pitch);
    {
        world::MobEntity* m = w->mob(static_cast<int64_t>(id));
        if (!m)
            RETURN_FALSE;
        if (yaw <= -9998.0)
            useYaw = m->yaw;
        if (pitch <= -9998.0)
            usePitch = m->pitch;
    }
    ZVAL_BOOL(return_value,
              w->moveMob(static_cast<int64_t>(id), x, y, z, useYaw, usePitch) ? 1 : 0);
}

static PHP_FUNCTION(cs_world_removeentity) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    zend_long id = 0;
    ZEND_PARSE_PARAMETERS_START(2, 2)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_LONG(id)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_FALSE;
    ZVAL_BOOL(return_value, w->removeMob(static_cast<int64_t>(id)) ? 1 : 0);
}

static PHP_FUNCTION(cs_world_getentity) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    zend_long id = 0;
    ZEND_PARSE_PARAMETERS_START(2, 2)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_LONG(id)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_NULL();
    pushMobTable(return_value, w->mob(static_cast<int64_t>(id)));
}

static PHP_FUNCTION(cs_world_getentities) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(worldName, worldNameLen)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_NULL();
    auto list = w->mobs();
    array_init(return_value);
    for (const world::MobEntity* m : list) {
        zval row;
        pushMobTable(&row, m);
        // The list takes the row's reference; no dtor here.
        add_next_index_zval(return_value, &row);
    }
}

static PHP_FUNCTION(cs_world_entitytypes) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_STRING(worldName, worldNameLen)
    ZEND_PARSE_PARAMETERS_END();
    // name -> protocol-84 id, straight from the shared registry so the
    // PHP surface never drifts from the eggs/native one.
    static const char* kNames[] = {
        "chicken",   "cow",             "pig",             "sheep",
        "wolf",      "villager",        "mooshroom",       "squid",
        "rabbit",    "bat",             "ocelot",          "horse",
        "donkey",    "mule",            "skeleton_horse",  "zombie_horse",
        "zombie",    "creeper",         "skeleton",        "spider",
        "zombie_pigman", "slime",       "enderman",        "silverfish",
        "ghast",     "lava_slime",      "magma_cube",      "blaze",
        "zombie_villager", "witch",     "stray",           "husk",
        "wither_skeleton",
    };
    array_init(return_value);
    for (const char* n : kNames) {
        int32_t id = -1;
        if (entity::mobTypeFromName(n, &id))
            csphp::addAssocLong(return_value, n, id);
    }
}

static PHP_FUNCTION(cs_world_setentitynametag) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    zend_long id = 0;
    char* tag = nullptr;
    size_t len = 0;
    ZEND_PARSE_PARAMETERS_START(3, 3)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_LONG(id)
    Z_PARAM_STRING(tag, len)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_FALSE;
    ZVAL_BOOL(return_value,
              w->setEntityNameTag(static_cast<int64_t>(id), std::string(tag, len)) ? 1 : 0);
}

static PHP_FUNCTION(cs_world_getentitynametag) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    zend_long id = 0;
    ZEND_PARSE_PARAMETERS_START(2, 2)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_LONG(id)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_NULL();
    auto obj = w->entityObject(static_cast<int64_t>(id));
    if (!obj)
        RETURN_NULL();
    ZVAL_STRING(return_value, const_cast<char*>(obj->getNameTag().c_str()));
}

static PHP_FUNCTION(cs_world_getentityskin) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    zend_long id = 0;
    ZEND_PARSE_PARAMETERS_START(2, 2)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_LONG(id)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_NULL();
    auto obj = w->entityObject(static_cast<int64_t>(id));
    auto* h = obj ? dynamic_cast<entity::Human*>(obj.get()) : nullptr;
    if (!h)
        RETURN_NULL();
    array_init(return_value);
    add_assoc_string(return_value, "id", const_cast<char*>(h->skinId().c_str()));
    add_assoc_stringl(return_value, "data", const_cast<char*>(h->skinData().data()),
                      h->skinData().size());
}

static PHP_FUNCTION(cs_world_setentityskin) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    zend_long id = 0;
    char* skinId = nullptr;
    size_t ilen = 0;
    char* skinData = nullptr;
    size_t dlen = 0;
    ZEND_PARSE_PARAMETERS_START(4, 4)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_LONG(id)
    Z_PARAM_STRING(skinId, ilen)
    Z_PARAM_STRING(skinData, dlen)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_FALSE;
    auto obj = w->entityObject(static_cast<int64_t>(id));
    auto* h = obj ? dynamic_cast<entity::Human*>(obj.get()) : nullptr;
    if (!h)
        RETURN_FALSE;
    h->setSkin(std::string(skinId, ilen), std::string(skinData, dlen));
    RETURN_TRUE;
}

static PHP_FUNCTION(cs_world_lookat) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    zend_long id = 0;
    double x = 0, y = 0, z = 0;
    ZEND_PARSE_PARAMETERS_START(5, 5)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_LONG(id)
    Z_PARAM_DOUBLE(x)
    Z_PARAM_DOUBLE(y)
    Z_PARAM_DOUBLE(z)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_FALSE;
    auto obj = w->entityObject(static_cast<int64_t>(id));
    if (!obj)
        RETURN_FALSE;
    ZVAL_BOOL(return_value, obj->lookAt(cursestone::math::Vector3{x, y, z}) ? 1 : 0);
}

static PHP_FUNCTION(cs_world_setentitynoai) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    zend_long id = 0;
    zend_bool noAi = 0;
    ZEND_PARSE_PARAMETERS_START(3, 3)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_LONG(id)
    Z_PARAM_BOOL(noAi)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_FALSE;
    ZVAL_BOOL(return_value, w->setEntityNoAi(static_cast<int64_t>(id), noAi != 0) ? 1 : 0);
}

static PHP_FUNCTION(cs_world_getentitynoai) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    zend_long id = 0;
    ZEND_PARSE_PARAMETERS_START(2, 2)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_LONG(id)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_NULL();
    auto obj = w->entityObject(static_cast<int64_t>(id));
    if (!obj)
        RETURN_NULL();
    ZVAL_BOOL(return_value, obj->noAi() ? 1 : 0);
}

static PHP_FUNCTION(cs_world_spawnentityto) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    zend_long id = 0;
    char* name = nullptr;
    size_t len = 0;
    ZEND_PARSE_PARAMETERS_START(3, 3)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_LONG(id)
    Z_PARAM_STRING(name, len)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_FALSE;
    for (auto& p : Server::getInstance().playersSnapshotRef()) {
        if (p && !p->isPendingRemoval() && p->getName() == std::string(name, len)) {
            ZVAL_BOOL(return_value, w->spawnEntityTo(static_cast<int64_t>(id), p.get()) ? 1 : 0);
            return;
        }
    }
    RETURN_FALSE;
}

static PHP_FUNCTION(cs_world_despawnentityfrom) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    zend_long id = 0;
    char* name = nullptr;
    size_t len = 0;
    ZEND_PARSE_PARAMETERS_START(3, 3)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_LONG(id)
    Z_PARAM_STRING(name, len)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_FALSE;
    for (auto& p : Server::getInstance().playersSnapshotRef()) {
        if (p && !p->isPendingRemoval() && p->getName() == std::string(name, len)) {
            ZVAL_BOOL(return_value,
                      w->despawnEntityFrom(static_cast<int64_t>(id), p.get()) ? 1 : 0);
            return;
        }
    }
    RETURN_FALSE;
}

static PHP_FUNCTION(cs_world_afterticks) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    zend_long ticks = 0;
    zval* callable = nullptr;
    ZEND_PARSE_PARAMETERS_START(3, 3)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_LONG(ticks)
    Z_PARAM_OBJECT(callable)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_NULL();
    PhpPlugin* pl = needPlugin();
    if (!pl)
        RETURN_THROWS();
    if (ticks < 1) {
        zend_argument_value_error(2, "ticks must be >= 1");
        RETURN_THROWS();
    }
    pl->addCallback(callable);
    const size_t slot = pl->callbacksSize() - 1;
    auto task = std::make_shared<scheduler::CallbackTask>([pl, slot]() {
        if (pl->isEnabled())
            pl->invokeSlot(slot, 0, nullptr);
    });
    const uint64_t id = scheduler::ServerScheduler::get().scheduleSync(
        std::move(task), static_cast<uint64_t>(ticks), static_cast<uint64_t>(ticks));
    pl->addTask(id, slot);
    ZVAL_LONG(return_value, static_cast<zend_long>(id));
}

static PHP_FUNCTION(cs_world_entityobject) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    zend_long eid = 0;
    ZEND_PARSE_PARAMETERS_START(2, 2)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_LONG(eid)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_NULL();
    auto obj = w->entityObject(static_cast<int64_t>(eid));
    if (!obj)
        RETURN_NULL();
    ZVAL_LONG(return_value, PhpRuntime::get().makeEntityHandle(obj));
}

static PHP_FUNCTION(cs_entity_runtimeid) {
    zend_long handle = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_LONG(handle)
    ZEND_PARSE_PARAMETERS_END();
    auto obj = PhpRuntime::get().entityFromHandle(static_cast<int64_t>(handle));
    if (!obj)
        RETURN_NULL();
    ZVAL_LONG(return_value, obj->runtimeId());
}

static PHP_FUNCTION(cs_entity_nametag) {
    zend_long handle = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_LONG(handle)
    ZEND_PARSE_PARAMETERS_END();
    auto obj = PhpRuntime::get().entityFromHandle(static_cast<int64_t>(handle));
    if (!obj)
        RETURN_NULL();
    ZVAL_STRING(return_value, const_cast<char*>(obj->getNameTag().c_str()));
}

static PHP_FUNCTION(cs_world_getentityhealth) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    zend_long id = 0;
    ZEND_PARSE_PARAMETERS_START(2, 2)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_LONG(id)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_NULL();
    world::MobEntity* m = w->mob(static_cast<int64_t>(id));
    if (!m)
        RETURN_NULL();
    ZVAL_DOUBLE(return_value, m->health);
}

static PHP_FUNCTION(cs_world_getentitymaxhealth) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    zend_long id = 0;
    ZEND_PARSE_PARAMETERS_START(2, 2)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_LONG(id)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_NULL();
    world::MobEntity* m = w->mob(static_cast<int64_t>(id));
    if (!m)
        RETURN_NULL();
    ZVAL_DOUBLE(return_value, m->max_health);
}

static PHP_FUNCTION(cs_world_setentityhealth) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    zend_long id = 0;
    double hp = 0;
    ZEND_PARSE_PARAMETERS_START(3, 3)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_LONG(id)
    Z_PARAM_DOUBLE(hp)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_FALSE;
    ZVAL_BOOL(return_value, w->setMobHealth(static_cast<int64_t>(id), static_cast<float>(hp))
                                ? 1
                                : 0);
}

static PHP_FUNCTION(cs_world_setentitymaxhealth) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    zend_long id = 0;
    double max = 0;
    ZEND_PARSE_PARAMETERS_START(3, 3)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_LONG(id)
    Z_PARAM_DOUBLE(max)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_FALSE;
    ZVAL_BOOL(return_value,
              w->setMobMaxHealth(static_cast<int64_t>(id), static_cast<float>(max)) ? 1 : 0);
}

static PHP_FUNCTION(cs_world_damageentity) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    zend_long id = 0;
    double amount = 0;
    zval* cause = nullptr;
    ZEND_PARSE_PARAMETERS_START(3, 4)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_LONG(id)
    Z_PARAM_DOUBLE(amount)
    Z_PARAM_OPTIONAL
    Z_PARAM_ZVAL(cause)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_NULL();
    event::entity::DamageCause dc;
    if (!resolveDamageCauseArg(cause, &dc)) {
        zend_argument_value_error(4, "unknown damage cause (name or Events::CAUSE value)");
        RETURN_THROWS();
    }
    if (!w->mob(static_cast<int64_t>(id)))
        RETURN_NULL(); // unknown id, not a cancelled hit
    const auto applied = w->damageMob(static_cast<int64_t>(id), static_cast<float>(amount),
                                      nullptr, dc);
    ZVAL_STRING(return_value,
                applied == entity::DamageApply::HURT
                    ? "hurt"
                    : (applied == entity::DamageApply::KILLED ? "killed" : "cancelled"));
}

static PHP_FUNCTION(cs_world_createexplosion) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    double x = 0, y = 0, z = 0, power = 0;
    zend_bool breaks = 1;
    ZEND_PARSE_PARAMETERS_START(5, 6)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_DOUBLE(x)
    Z_PARAM_DOUBLE(y)
    Z_PARAM_DOUBLE(z)
    Z_PARAM_DOUBLE(power)
    Z_PARAM_OPTIONAL
    Z_PARAM_BOOL(breaks)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_NULL();
    if (power < 0.0) {
        zend_argument_value_error(5, "explosion power must be >= 0");
        RETURN_THROWS();
    }
    ZVAL_LONG(return_value, w->createExplosion(x, y, z, static_cast<float>(power), breaks != 0));
}

static PHP_FUNCTION(cs_world_spawnprimedtnt) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    double x = 0, y = 0, z = 0, vx = 0, vy = 0, vz = 0;
    zend_long fuse = 80;
    ZEND_PARSE_PARAMETERS_START(4, 8)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_DOUBLE(x)
    Z_PARAM_DOUBLE(y)
    Z_PARAM_DOUBLE(z)
    Z_PARAM_OPTIONAL
    Z_PARAM_LONG(fuse)
    Z_PARAM_DOUBLE(vx)
    Z_PARAM_DOUBLE(vy)
    Z_PARAM_DOUBLE(vz)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_NULL();
    if (fuse <= 0) {
        zend_argument_value_error(5, "fuse must be > 0");
        RETURN_THROWS();
    }
    ZVAL_LONG(return_value,
              w->spawnPrimedTnt(x, y, z, static_cast<int>(fuse), vx, vy, vz));
}

// ---- effects ------------------------------------------------------------

static PHP_FUNCTION(cs_effects_list) {
    ZEND_PARSE_PARAMETERS_NONE();
    array_init(return_value);
    for (const auto& info : cs::effects::list()) {
        zval row;
        pushEffectInfo(&row, info);
        // The list takes the row's reference; no dtor here.
        add_next_index_zval(return_value, &row);
    }
}

static PHP_FUNCTION(cs_effects_get) {
    zend_long id = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_LONG(id)
    ZEND_PARSE_PARAMETERS_END();
    cs::effects::EffectInfo info;
    if (!cs::effects::info(clampInt32(id), info))
        RETURN_NULL();
    pushEffectInfo(return_value, info);
}

static PHP_FUNCTION(cs_world_addentityeffect) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    zend_long eid = 0, id = 0, ticks = 0, amplifier = 0;
    ZEND_PARSE_PARAMETERS_START(4, 5)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_LONG(eid)
    Z_PARAM_LONG(id)
    Z_PARAM_LONG(ticks)
    Z_PARAM_OPTIONAL
    Z_PARAM_LONG(amplifier)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_FALSE;
    auto effect = cs::effects::create(clampInt32(id), clampInt32(ticks), clampInt32(amplifier));
    if (!effect)
        RETURN_FALSE;
    ZVAL_BOOL(return_value, w->addMobEffect(static_cast<int64_t>(eid), std::move(effect)) ? 1 : 0);
}

static PHP_FUNCTION(cs_world_removeentityeffect) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    zend_long eid = 0, id = 0;
    ZEND_PARSE_PARAMETERS_START(3, 3)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_LONG(eid)
    Z_PARAM_LONG(id)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_FALSE;
    ZVAL_BOOL(return_value,
              w->removeMobEffect(static_cast<int64_t>(eid), effectIdArg(id)) ? 1 : 0);
}

static PHP_FUNCTION(cs_world_hasentityeffect) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    zend_long eid = 0, id = 0;
    ZEND_PARSE_PARAMETERS_START(3, 3)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_LONG(eid)
    Z_PARAM_LONG(id)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_FALSE;
    const uint8_t effectId = effectIdArg(id);
    const auto active = w->mobEffects(static_cast<int64_t>(eid));
    ZVAL_BOOL(return_value, std::any_of(active.begin(), active.end(),
                                        [effectId](const entity::Effect& e) {
                                            return static_cast<uint8_t>(e.id()) == effectId;
                                        })
                                  ? 1
                                  : 0);
}

static PHP_FUNCTION(cs_world_getentityeffect) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    zend_long eid = 0, id = 0;
    ZEND_PARSE_PARAMETERS_START(3, 3)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_LONG(eid)
    Z_PARAM_LONG(id)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w)
        RETURN_NULL();
    const uint8_t effectId = effectIdArg(id);
    for (const auto& e : w->mobEffects(static_cast<int64_t>(eid))) {
        if (static_cast<uint8_t>(e.id()) == effectId) {
            pushActiveEffect(return_value, e);
            return;
        }
    }
    RETURN_NULL();
}

static PHP_FUNCTION(cs_world_getentityeffects) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    zend_long eid = 0;
    ZEND_PARSE_PARAMETERS_START(2, 2)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_LONG(eid)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w || !w->mob(static_cast<int64_t>(eid)))
        RETURN_NULL();
    const auto active = w->mobEffects(static_cast<int64_t>(eid));
    array_init(return_value);
    for (const auto& e : active) {
        zval row;
        pushActiveEffect(&row, e);
        // The list takes the row's reference; no dtor here.
        add_next_index_zval(return_value, &row);
    }
}

static PHP_FUNCTION(cs_world_clearentityeffects) {
    char* worldName = nullptr;
    size_t worldNameLen = 0;
    zend_long eid = 0;
    ZEND_PARSE_PARAMETERS_START(2, 2)
    Z_PARAM_STRING(worldName, worldNameLen)
    Z_PARAM_LONG(eid)
    ZEND_PARSE_PARAMETERS_END();
    world::World* w = worldArg(worldName, worldNameLen);
    if (!w || !w->mob(static_cast<int64_t>(eid)))
        RETURN_FALSE;
    w->clearMobEffects(static_cast<int64_t>(eid));
    RETURN_TRUE;
}

// ---- registries -----------------------------------------------------------

static PHP_FUNCTION(cs_registries_registerEntity) {
    zend_long id = 0;
    char* name = nullptr;
    size_t len = 0;
    zval* aliases = nullptr;
    double maxHealth = 20.0;
    ZEND_PARSE_PARAMETERS_START(3, 4)
    Z_PARAM_LONG(id)
    Z_PARAM_STRING(name, len)
    Z_PARAM_ARRAY(aliases)
    Z_PARAM_OPTIONAL
    Z_PARAM_DOUBLE(maxHealth)
    ZEND_PARSE_PARAMETERS_END();
    PhpPlugin* pl = needPlugin();
    if (!pl)
        RETURN_THROWS();
    std::vector<std::string> aliasList;
    zval* item = nullptr;
    ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(aliases), item) {
        if (item && Z_TYPE_P(item) == IS_STRING)
            aliasList.emplace_back(Z_STRVAL_P(item), Z_STRLEN_P(item));
    }
    ZEND_HASH_FOREACH_END();
    ZVAL_BOOL(return_value,
              registry::PluginRegistries::get().registerEntityType(
                  pl, static_cast<int32_t>(id), std::string(name, len), std::move(aliasList),
                  static_cast<float>(maxHealth))
                  ? 1
                  : 0);
}

static PHP_FUNCTION(cs_registries_registerItem) {
    zend_long id = 0;
    ZEND_PARSE_PARAMETERS_START(1, 1)
    Z_PARAM_LONG(id)
    ZEND_PARSE_PARAMETERS_END();
    PhpPlugin* pl = needPlugin();
    if (!pl)
        RETURN_THROWS();
    if (id <= 0 || id > 65535)
        RETURN_FALSE;
    auto item = std::make_unique<cursestone::item::Item>(static_cast<uint16_t>(id));
    ZVAL_BOOL(return_value, registry::PluginRegistries::get().registerItem(pl, std::move(item))
                                ? 1
                                : 0);
}

static PHP_FUNCTION(cs_registries_registerEffect) {
    zend_long id = 0;
    char* name = nullptr;
    size_t len = 0;
    ZEND_PARSE_PARAMETERS_START(2, 2)
    Z_PARAM_LONG(id)
    Z_PARAM_STRING(name, len)
    ZEND_PARSE_PARAMETERS_END();
    PhpPlugin* pl = needPlugin();
    if (!pl)
        RETURN_THROWS();
    ZVAL_BOOL(return_value,
              registry::PluginRegistries::get().registerEffect(
                  pl, static_cast<int32_t>(id), std::string(name, len))
                  ? 1
                  : 0);
}

static PHP_FUNCTION(cs_registries_enablePacketHooks) {
    ZEND_PARSE_PARAMETERS_NONE();
    PhpPlugin* pl = needPlugin();
    if (!pl)
        RETURN_THROWS();
    ZVAL_BOOL(return_value, registry::PluginRegistries::get().enablePacketHooks(pl) ? 1 : 0);
}

void appendWorldFunctions(std::vector<zend_function_entry>& out) {
    out.insert(out.end(), {
        zend_function_entry{"cs_world_seed", ZEND_FN(cs_world_seed), ai1, 1, 0},
        zend_function_entry{"cs_world_dimension", ZEND_FN(cs_world_dimension), ai1, 1, 0},
        zend_function_entry{"cs_world_gettime", ZEND_FN(cs_world_gettime), ai1, 1, 0},
        zend_function_entry{"cs_world_settime", ZEND_FN(cs_world_settime), ai2, 2, 0},
        zend_function_entry{"cs_world_getblock", ZEND_FN(cs_world_getblock), ai4, 4, 0},
        zend_function_entry{"cs_world_getblockmeta", ZEND_FN(cs_world_getblockmeta), ai4, 4, 0},
        zend_function_entry{"cs_world_setblock", ZEND_FN(cs_world_setblock), ai5, 5, 0},
        zend_function_entry{"cs_world_fill", ZEND_FN(cs_world_fill), ai8, 8, 0},
        zend_function_entry{"cs_world_setblocks", ZEND_FN(cs_world_setblocks), ai2, 2, 0},
        zend_function_entry{"cs_world_getblocks", ZEND_FN(cs_world_getblocks), ai7, 7, 0},
        zend_function_entry{"cs_world_getspawn", ZEND_FN(cs_world_getspawn), ai1, 1, 0},
        zend_function_entry{"cs_world_setspawn", ZEND_FN(cs_world_setspawn), ai4, 4, 0},
        zend_function_entry{"cs_world_getplayers", ZEND_FN(cs_world_getplayers), ai1, 1, 0},
        zend_function_entry{"cs_world_playercount", ZEND_FN(cs_world_playercount), ai1, 1, 0},
        zend_function_entry{"cs_world_ischunkloaded", ZEND_FN(cs_world_ischunkloaded), ai3, 3, 0},
        zend_function_entry{"cs_world_chunkcount", ZEND_FN(cs_world_chunkcount), ai1, 1, 0},
        zend_function_entry{"cs_world_generator", ZEND_FN(cs_world_generator), ai1, 1, 0},
        zend_function_entry{"cs_world_isdefault", ZEND_FN(cs_world_isdefault), ai1, 1, 0},
        zend_function_entry{"cs_world_save", ZEND_FN(cs_world_save), ai1, 1, 0},
        zend_function_entry{"cs_world_unload", ZEND_FN(cs_world_unload), ai1, 1, 0},
        zend_function_entry{"cs_world_spawnparticle", ZEND_FN(cs_world_spawnparticle), ai5, 5, 0},
        zend_function_entry{"cs_world_spawnblockparticles", ZEND_FN(cs_world_spawnblockparticles), ai5, 5, 0},
        zend_function_entry{"cs_world_splashparticles", ZEND_FN(cs_world_splashparticles), ai5, 5, 0},
        zend_function_entry{"cs_world_playsound", ZEND_FN(cs_world_playsound), ai5, 5, 0},
        zend_function_entry{"cs_world_levelevent", ZEND_FN(cs_world_levelevent), ai5, 5, 0},
        zend_function_entry{"cs_sounds_list", ZEND_FN(cs_sounds_list), ai0, 0, 0},
        zend_function_entry{"cs_world_spawnfloatingtext", ZEND_FN(cs_world_spawnfloatingtext), ai5, 5, 0},
        zend_function_entry{"cs_world_movefloatingtext", ZEND_FN(cs_world_movefloatingtext), ai5, 5, 0},
        zend_function_entry{"cs_world_setfloatingtext", ZEND_FN(cs_world_setfloatingtext), ai3, 3, 0},
        zend_function_entry{"cs_world_setfloatingtexttitle", ZEND_FN(cs_world_setfloatingtexttitle), ai3, 3, 0},
        zend_function_entry{"cs_world_setfloatingtextbody", ZEND_FN(cs_world_setfloatingtextbody), ai3, 3, 0},
        zend_function_entry{"cs_world_setfloatingtextvisible", ZEND_FN(cs_world_setfloatingtextvisible), ai3, 3, 0},
        zend_function_entry{"cs_world_setfloatingtextfollow", ZEND_FN(cs_world_setfloatingtextfollow), ai3, 3, 0},
        zend_function_entry{"cs_world_setfloatingtextfollowplayer", ZEND_FN(cs_world_setfloatingtextfollowplayer), ai3, 3, 0},
        zend_function_entry{"cs_world_setfloatingtextviewers", ZEND_FN(cs_world_setfloatingtextviewers), ai3, 3, 0},
        zend_function_entry{"cs_world_getfloatingtexts", ZEND_FN(cs_world_getfloatingtexts), ai1, 1, 0},
        zend_function_entry{"cs_world_removefloatingtext", ZEND_FN(cs_world_removefloatingtext), ai2, 2, 0},
        zend_function_entry{"cs_world_spawnentity", ZEND_FN(cs_world_spawnentity), ai5, 5, 0},
        zend_function_entry{"cs_world_moveentity", ZEND_FN(cs_world_moveentity), ai5, 5, 0},
        zend_function_entry{"cs_world_removeentity", ZEND_FN(cs_world_removeentity), ai2, 2, 0},
        zend_function_entry{"cs_world_getentity", ZEND_FN(cs_world_getentity), ai2, 2, 0},
        zend_function_entry{"cs_world_getentities", ZEND_FN(cs_world_getentities), ai1, 1, 0},
        zend_function_entry{"cs_world_entitytypes", ZEND_FN(cs_world_entitytypes), ai1, 1, 0},
        zend_function_entry{"cs_world_setentitynametag", ZEND_FN(cs_world_setentitynametag), ai3, 3, 0},
        zend_function_entry{"cs_world_getentitynametag", ZEND_FN(cs_world_getentitynametag), ai2, 2, 0},
        zend_function_entry{"cs_world_getentityskin", ZEND_FN(cs_world_getentityskin), ai2, 2, 0},
        zend_function_entry{"cs_world_setentityskin", ZEND_FN(cs_world_setentityskin), ai4, 4, 0},
        zend_function_entry{"cs_world_lookat", ZEND_FN(cs_world_lookat), ai5, 5, 0},
        zend_function_entry{"cs_world_setentitynoai", ZEND_FN(cs_world_setentitynoai), ai3, 3, 0},
        zend_function_entry{"cs_world_getentitynoai", ZEND_FN(cs_world_getentitynoai), ai2, 2, 0},
        zend_function_entry{"cs_world_spawnentityto", ZEND_FN(cs_world_spawnentityto), ai3, 3, 0},
        zend_function_entry{"cs_world_despawnentityfrom", ZEND_FN(cs_world_despawnentityfrom), ai3, 3, 0},
        zend_function_entry{"cs_world_afterticks", ZEND_FN(cs_world_afterticks), ai3, 3, 0},
        zend_function_entry{"cs_world_entityobject", ZEND_FN(cs_world_entityobject), ai2, 2, 0},
        zend_function_entry{"cs_entity_runtimeid", ZEND_FN(cs_entity_runtimeid), ai1, 1, 0},
        zend_function_entry{"cs_entity_nametag", ZEND_FN(cs_entity_nametag), ai1, 1, 0},
        zend_function_entry{"cs_world_getentityhealth", ZEND_FN(cs_world_getentityhealth), ai2, 2, 0},
        zend_function_entry{"cs_world_getentitymaxhealth", ZEND_FN(cs_world_getentitymaxhealth), ai2, 2, 0},
        zend_function_entry{"cs_world_setentityhealth", ZEND_FN(cs_world_setentityhealth), ai3, 3, 0},
        zend_function_entry{"cs_world_setentitymaxhealth", ZEND_FN(cs_world_setentitymaxhealth), ai3, 3, 0},
        zend_function_entry{"cs_world_damageentity", ZEND_FN(cs_world_damageentity), ai3, 3, 0},
        zend_function_entry{"cs_world_createexplosion", ZEND_FN(cs_world_createexplosion), ai5, 5, 0},
        zend_function_entry{"cs_world_spawnprimedtnt", ZEND_FN(cs_world_spawnprimedtnt), ai4, 4, 0},
        zend_function_entry{"cs_effects_list", ZEND_FN(cs_effects_list), ai0, 0, 0},
        zend_function_entry{"cs_effects_get", ZEND_FN(cs_effects_get), ai1, 1, 0},
        zend_function_entry{"cs_world_addentityeffect", ZEND_FN(cs_world_addentityeffect), ai4, 4, 0},
        zend_function_entry{"cs_world_removeentityeffect", ZEND_FN(cs_world_removeentityeffect), ai3, 3, 0},
        zend_function_entry{"cs_world_hasentityeffect", ZEND_FN(cs_world_hasentityeffect), ai3, 3, 0},
        zend_function_entry{"cs_world_getentityeffect", ZEND_FN(cs_world_getentityeffect), ai3, 3, 0},
        zend_function_entry{"cs_world_getentityeffects", ZEND_FN(cs_world_getentityeffects), ai2, 2, 0},
        zend_function_entry{"cs_world_clearentityeffects", ZEND_FN(cs_world_clearentityeffects), ai2, 2, 0},
        zend_function_entry{"cs_registries_registerEntity", ZEND_FN(cs_registries_registerEntity), ai3, 3, 0},
        zend_function_entry{"cs_registries_registerItem", ZEND_FN(cs_registries_registerItem), ai1, 1, 0},
        zend_function_entry{"cs_registries_registerEffect", ZEND_FN(cs_registries_registerEffect), ai2, 2, 0},
        zend_function_entry{"cs_registries_enablePacketHooks", ZEND_FN(cs_registries_enablePacketHooks), ai0, 0, 0},
    });
}

} // namespace csphpdetail
} // namespace cursestone::plugin
