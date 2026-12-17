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
// PHP event bindings and supported event names — the same typed-event
// dispatch the Lua surface runs, with the event fields written into a
// CurseStone\Event object (dynamic properties + cancel()).
//
// Events::on("PlayerJoin", function(Event $e): void { ... });
// ... every name the Lua backend accepts is accepted here; writable
// fields (message, damage amounts and modifier rates, knockback,
// exhaustion, hunger level, kick message, combust duration) are read
// back after the handler returns, and $e->cancel() cancels the
// cancellable types. Unknown names register a PLUGIN-DEFINED custom
// event fired through Events::fire().
//
// Listeners are removed when their plugin is disabled (owner-based).
#include "plugin/backends/php/PhpBindings.h"
#include "plugin/backends/php/PhpPlugin.h"
#include "Player.h"
#include "entity/EntityTypes.h"
#include "event/EventManager.h"
#include "event/player/PlayerJoinEvent.h"
#include "event/player/PlayerQuitEvent.h"
#include "event/player/PlayerChatEvent.h"
#include "event/player/PlayerInteractEntityEvent.h"
#include "event/player/PlayerDeathEvent.h"
#include "event/player/PlayerRespawnEvent.h"
#include "event/player/PlayerBedEnterEvent.h"
#include "event/player/PlayerBedLeaveEvent.h"
#include "event/player/PlayerInteractEvent.h"
#include "event/player/PlayerMoveEvent.h"
#include "event/player/PlayerDropItemEvent.h"
#include "event/player/PlayerItemHeldEvent.h"
#include "event/player/PlayerExhaustEvent.h"
#include "event/player/PlayerHungerChangeEvent.h"
#include "event/player/PlayerToggleSneakEvent.h"
#include "event/player/PlayerToggleSprintEvent.h"
#include "event/player/PlayerPreLoginEvent.h"
#include "event/player/PlayerBucketEvent.h"
#include "event/player/PlayerBucketFillEvent.h"
#include "event/player/PlayerGamemodeChangeEvent.h"
#include "event/player/PlayerCreationEvent.h"
#include "event/player/PlayerAnimationEvent.h"
#include "event/block/BlockBreakEvent.h"
#include "event/block/BlockPlaceEvent.h"
#include "event/block/DoorToggleEvent.h"
#include "event/entity/EntityDamageEvent.h"
#include "event/entity/EntityDamageByEntityEvent.h"
#include "event/entity/EntityCombustByEntityEvent.h"
#include "event/entity/EntityEffectEvent.h"
#include "event/entity/EntityEffectRemoveEvent.h"
#include "event/entity/EntityDeathEvent.h"
#include "event/entity/MobAIEvent.h"
#include "event/inventory/InventoryCloseEvent.h"
#include "event/inventory/InventoryClickEvent.h"
#include "event/inventory/InventoryOpenEvent.h"
#include "event/world/WorldLoadEvent.h"
#include "event/world/WorldUnloadEvent.h"
#include "world/World.h"
#include "plugin/backends/php/PhpEngine.h"
#include <Zend/zend_API.h>
#include <Zend/zend_exceptions.h>
#include <cctype>
#include <functional>
#include <string>
#include <type_traits>
#include <unordered_map>

namespace cursestone::plugin {
namespace csphpdetail {

namespace {

#define CS_ARGINFO_BLOCK \
    CS_AI(ai0, 0) \
    CS_AI(ai1, 1) \
    CS_AI(ai2, 2) \
    CS_AI(ai3, 3) \
    CS_AI(ai4, 4)

CS_ARGINFO_BLOCK

PhpPlugin* needPlugin() {
    PhpPlugin* pl = csphp::plugin();
    if (!pl) {
        zend_throw_error(nullptr, "cs_* API called without an active PHP plugin context");
        return nullptr;
    }
    return pl;
}

// ---- event field writers ------------------------------------------------

void evString(zval* e, const char* key, const std::string& v) {
    add_property_stringl(e, key, const_cast<char*>(v.data()), v.size());
}

void evDouble(zval* e, const char* key, double v) {
    add_property_double(e, key, v);
}

void evLong(zval* e, const char* key, int64_t v) {
    add_property_long(e, key, v);
}

void evBool(zval* e, const char* key, bool v) {
    add_property_bool(e, key, v ? 1 : 0);
}

// Property reads go through the object: the 8.3 read API takes the
// zend_object, not the zval wrapper.
zval* evProp(zval* e, const char* key, zval& rv) {
    return zend_read_property(nullptr, Z_OBJ_P(e), key, std::strlen(key), 1, &rv);
}

bool evPropIsTrue(zval* e, const char* key) {
    zval rv;
    zval* v = evProp(e, key, rv);
    return v && Z_TYPE_P(v) == IS_TRUE;
}

bool evPropString(zval* e, const char* key, std::string& out) {
    zval rv;
    zval* v = evProp(e, key, rv);
    if (v && Z_TYPE_P(v) == IS_STRING) {
        out.assign(Z_STRVAL_P(v), Z_STRLEN_P(v));
        return true;
    }
    return false;
}

bool evPropNumber(zval* e, const char* key, double& out) {
    zval rv;
    zval* v = evProp(e, key, rv);
    if (v && (Z_TYPE_P(v) == IS_LONG || Z_TYPE_P(v) == IS_DOUBLE)) {
        out = zval_get_double(v);
        return true;
    }
    return false;
}

template <typename EventT>
void fillPlayer(zval* e, EventT& ev) {
    evString(e, "player", ev.player ? ev.player->getName() : std::string());
}

template <typename EventT>
void fillPlayerMessage(zval* e, EventT& ev) {
    fillPlayer(e, ev);
    evString(e, "message", ev.message);
}

template <typename EventT>
void readBackMessage(zval* e, EventT& ev) {
    std::string msg;
    if (evPropString(e, "message", msg))
        ev.message = msg;
}

template <typename EventT>
void fillBlock(zval* e, EventT& ev) {
    evString(e, "player", ev.player ? ev.player->getName() : std::string());
    evDouble(e, "x", ev.pos.x);
    evDouble(e, "y", ev.pos.y);
    evDouble(e, "z", ev.pos.z);
    evLong(e, "block_id", ev.block_id);
}

void fillItemStack(zval* e, const char* prefix, const cursestone::item::ItemStack& st) {
    const std::string p(prefix);
    evLong(e, (p + "_id").c_str(), st.id);
    evLong(e, (p + "_meta").c_str(), st.meta);
    evLong(e, (p + "_count").c_str(), st.count);
}

void fillEntityField(zval* e, const char* field, cursestone::entity::Entity* ent) {
    if (!ent) {
        evString(e, field, "unknown");
        return;
    }
    if (auto* player = dynamic_cast<Player*>(ent))
        evString(e, field, player->getName());
    else
        evString(e, field, "eid:" + std::to_string(ent->runtimeId()));
}

// Mob victims are world records without a C++ Entity object: the
// (eid, network type) pair is their whole identity.
void pushMobVictimFields(zval* e, int64_t victimEid, int32_t victimType) {
    evString(e, "entity", "eid:" + std::to_string(victimEid));
    const char* name = entity::mobTypeName(victimType);
    evString(e, "entityName", name ? name : "");
    evLong(e, "entityType", victimType);
}

const char* damageCauseName(event::entity::DamageCause c) {
    using event::entity::DamageCause;
    switch (c) {
    case DamageCause::ENTITY_ATTACK:
        return "entity_attack";
    case DamageCause::CONTACT:
        return "contact";
    case DamageCause::FALL:
        return "fall";
    case DamageCause::LAVA:
        return "lava";
    case DamageCause::FIRE:
        return "fire";
    case DamageCause::FIRE_TICK:
        return "fire_tick";
    case DamageCause::DROWNING:
        return "drowning";
    case DamageCause::CACTUS:
        return "cactus";
    case DamageCause::STARVATION:
        return "starvation";
    case DamageCause::VOID:
        return "void";
    case DamageCause::PROJECTILE:
        return "projectile";
    case DamageCause::MAGIC:
        return "magic";
    case DamageCause::ENTITY_EXPLOSION:
        return "entity_explosion";
    case DamageCause::BLOCK_EXPLOSION:
        return "block_explosion";
    case DamageCause::CUSTOM:
        return "custom";
    }
    return "custom";
}

void fillDamage(zval* e, event::entity::EntityDamageEvent& ev) {
    if (ev.entity)
        fillEntityField(e, "entity", ev.entity);
    else if (ev.victimEid != 0)
        pushMobVictimFields(e, ev.victimEid, ev.victimType);
    else
        evString(e, "entity", "unknown");
    evDouble(e, "amount", ev.amount);
    evString(e, "cause", damageCauseName(ev.cause));
    using event::entity::DamageModifier;
    evDouble(e, "mod_base", ev.getDamage(DamageModifier::MODIFIER_BASE));
    evDouble(e, "mod_resistance", ev.getRateDamage(DamageModifier::MODIFIER_RESISTANCE));
    evDouble(e, "mod_armor", ev.getRateDamage(DamageModifier::MODIFIER_ARMOR));
    evDouble(e, "mod_protection", ev.getRateDamage(DamageModifier::MODIFIER_PROTECTION));
    evDouble(e, "mod_strength", ev.getRateDamage(DamageModifier::MODIFIER_STRENGTH));
    evDouble(e, "mod_weakness", ev.getRateDamage(DamageModifier::MODIFIER_WEAKNESS));
    evDouble(e, "finalDamage", ev.getFinalDamage());
}

void readBackDamage(zval* e, event::entity::EntityDamageEvent& ev) {
    double a = 0;
    if (evPropNumber(e, "amount", a))
        ev.amount = static_cast<float>(a > 0 ? a : 0);
    struct RateField {
        const char* name;
        event::entity::DamageModifier modifier;
    };
    static constexpr RateField kRateFields[] = {
        {"mod_resistance", event::entity::DamageModifier::MODIFIER_RESISTANCE},
        {"mod_armor", event::entity::DamageModifier::MODIFIER_ARMOR},
        {"mod_protection", event::entity::DamageModifier::MODIFIER_PROTECTION},
        {"mod_strength", event::entity::DamageModifier::MODIFIER_STRENGTH},
        {"mod_weakness", event::entity::DamageModifier::MODIFIER_WEAKNESS},
    };
    for (const RateField& f : kRateFields) {
        double r = 0;
        if (evPropNumber(e, f.name, r))
            ev.setRateDamage(static_cast<float>(r > 0 ? r : 0), f.modifier);
    }
}

void fillDamageByEntity(zval* e, event::entity::EntityDamageByEntityEvent& ev) {
    fillDamage(e, ev);
    fillEntityField(e, "damager", ev.damager);
    evDouble(e, "knockback", ev.getKnockBack());
}

void readBackKnockBack(zval* e, event::entity::EntityDamageByEntityEvent& ev) {
    double k = 0;
    if (evPropNumber(e, "knockback", k))
        ev.setKnockBack(static_cast<float>(k > 0 ? k : 0));
}

// Creates the event object, fills it, invokes the handler and applies
// cancellation + writable fields (the phpHook analogue of the Lua
// hook<> template).
template <typename EventT>
void phpHook(PhpPlugin* pl, size_t slot, event::EventPriority priority, bool ignoreCancelled,
             std::function<void(zval*, EventT&)> fill,
             std::function<void(zval*, EventT&)> readBack) {
    event::EventManager::get().listen<EventT>(
        pl,
        [pl, slot, fill, readBack](EventT& ev) {
            if (!pl->isEnabled())
                return;
            zval e;
            if (object_init_ex(&e, PhpBindings::eventCe()) != SUCCESS)
                return;
            fill(&e, ev);
            zval args[1];
            args[0] = e;
            pl->invokeSlot(slot, 1, args);
            if (evPropIsTrue(&e, "cancelled")) {
                if constexpr (std::is_base_of_v<event::Cancellable, EventT>)
                    ev.setCancelled(true);
            }
            if (readBack)
                readBack(&e, ev);
            zval_ptr_dtor(&e);
        },
        priority, ignoreCancelled);
}

} // namespace

static PHP_FUNCTION(cs_events_on) {
    char* name = nullptr;
    size_t len = 0;
    zval* callable = nullptr;
    zval* priority = nullptr;
    zend_bool ignoreCancelled = 0;
    ZEND_PARSE_PARAMETERS_START(2, 4)
    Z_PARAM_STRING(name, len)
    Z_PARAM_OBJECT(callable)
    Z_PARAM_OPTIONAL
    Z_PARAM_ZVAL(priority)
    Z_PARAM_BOOL(ignoreCancelled)
    ZEND_PARSE_PARAMETERS_END();
    PhpPlugin* pl = needPlugin();
    if (!pl)
        RETURN_THROWS();

    event::EventPriority prio = event::EventPriority::NORMAL;
    if (priority && Z_TYPE_P(priority) == IS_STRING) {
        std::string key(Z_STRVAL_P(priority), Z_STRLEN_P(priority));
        for (char& c : key)
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        if (key == "LOWEST")
            prio = event::EventPriority::LOWEST;
        else if (key == "LOW")
            prio = event::EventPriority::LOW;
        else if (key == "HIGH")
            prio = event::EventPriority::HIGH;
        else if (key == "HIGHEST")
            prio = event::EventPriority::HIGHEST;
        else if (key == "MONITOR")
            prio = event::EventPriority::MONITOR;
        else if (key != "NORMAL") {
            zend_argument_value_error(3, "unknown priority (LOWEST..MONITOR)");
            RETURN_THROWS();
        }
    }

    pl->addCallback(callable);
    const size_t slot = pl->callbacksSize() - 1;
    const std::string evName(name, len);

    if (evName == "PlayerJoin") {
        phpHook<event::player::PlayerJoinEvent>(pl, slot, prio, ignoreCancelled,
                                                fillPlayerMessage<event::player::PlayerJoinEvent>,
                                                readBackMessage<event::player::PlayerJoinEvent>);
    } else if (evName == "PlayerQuit") {
        phpHook<event::player::PlayerQuitEvent>(pl, slot, prio, ignoreCancelled,
                                                fillPlayerMessage<event::player::PlayerQuitEvent>,
                                                readBackMessage<event::player::PlayerQuitEvent>);
    } else if (evName == "PlayerChat") {
        phpHook<event::player::PlayerChatEvent>(pl, slot, prio, ignoreCancelled,
                                                fillPlayerMessage<event::player::PlayerChatEvent>,
                                                readBackMessage<event::player::PlayerChatEvent>);
    } else if (evName == "BlockBreak") {
        phpHook<event::block::BlockBreakEvent>(pl, slot, prio, ignoreCancelled,
                                               fillBlock<event::block::BlockBreakEvent>, {});
    } else if (evName == "BlockPlace") {
        phpHook<event::block::BlockPlaceEvent>(pl, slot, prio, ignoreCancelled,
                                               fillBlock<event::block::BlockPlaceEvent>, {});
    } else if (evName == "EntityDamage") {
        phpHook<event::entity::EntityDamageEvent>(pl, slot, prio, ignoreCancelled, fillDamage,
                                                  readBackDamage);
    } else if (evName == "EntityDamageByEntity") {
        phpHook<event::entity::EntityDamageByEntityEvent>(pl, slot, prio, ignoreCancelled,
                                                          fillDamageByEntity, readBackKnockBack);
    } else if (evName == "EntityCombustByEntity") {
        auto f = [](zval* e, event::entity::EntityCombustByEntityEvent& ev) {
            fillEntityField(e, "entity", ev.combustee);
            fillEntityField(e, "damager", ev.combuster);
            evLong(e, "duration", ev.getDuration());
        };
        auto rb = [](zval* e, event::entity::EntityCombustByEntityEvent& ev) {
            double d = 0;
            if (evPropNumber(e, "duration", d))
                ev.setDuration(static_cast<int>(d));
        };
        phpHook<event::entity::EntityCombustByEntityEvent>(pl, slot, prio, ignoreCancelled, f, rb);
    } else if (evName == "EntityEffect") {
        auto f = [](zval* e, event::entity::EntityEffectEvent& ev) {
            if (ev.victim)
                fillEntityField(e, "entity", ev.victim);
            else
                pushMobVictimFields(e, ev.victimEid, ev.victimType);
            evLong(e, "effectId", ev.effectId);
            evLong(e, "duration", ev.duration);
            evLong(e, "amplifier", ev.amplifier);
        };
        phpHook<event::entity::EntityEffectEvent>(pl, slot, prio, ignoreCancelled, f, {});
    } else if (evName == "EntityEffectRemove") {
        auto f = [](zval* e, event::entity::EntityEffectRemoveEvent& ev) {
            if (ev.victim)
                fillEntityField(e, "entity", ev.victim);
            else
                pushMobVictimFields(e, ev.victimEid, ev.victimType);
            evLong(e, "effectId", ev.effectId);
            evLong(e, "amplifier", ev.amplifier);
            evBool(e, "expired", ev.expired);
        };
        phpHook<event::entity::EntityEffectRemoveEvent>(pl, slot, prio, ignoreCancelled, f, {});
    } else if (evName == "EntityDeath") {
        auto f = [](zval* e, event::entity::EntityDeathEvent& ev) {
            pushMobVictimFields(e, ev.victimEid, ev.victimType);
            evString(e, "cause", damageCauseName(ev.cause));
            fillEntityField(e, "damager", ev.damager);
        };
        phpHook<event::entity::EntityDeathEvent>(pl, slot, prio, ignoreCancelled, f, {});
    } else if (evName == "MobAI") {
        auto f = [](zval* e, event::entity::MobAIEvent& ev) {
            pushMobVictimFields(e, ev.eid, ev.type);
            evDouble(e, "x", ev.x);
            evDouble(e, "y", ev.y);
            evDouble(e, "z", ev.z);
        };
        phpHook<event::entity::MobAIEvent>(pl, slot, prio, ignoreCancelled, f, {});
    } else if (evName == "PlayerDeath") {
        phpHook<event::player::PlayerDeathEvent>(pl, slot, prio, ignoreCancelled,
                                                 fillPlayerMessage<event::player::PlayerDeathEvent>,
                                                 readBackMessage<event::player::PlayerDeathEvent>);
    } else if (evName == "PlayerRespawn") {
        auto f = [](zval* e, event::player::PlayerRespawnEvent& ev) {
            fillPlayer(e, ev);
            evDouble(e, "x", ev.respawnX);
            evDouble(e, "y", ev.respawnY);
            evDouble(e, "z", ev.respawnZ);
        };
        phpHook<event::player::PlayerRespawnEvent>(pl, slot, prio, ignoreCancelled, f, {});
    } else if (evName == "PlayerBedEnter" || evName == "PlayerSleepInBed") {
        auto f = [](zval* e, event::player::PlayerBedEnterEvent& ev) {
            fillPlayer(e, ev);
            evDouble(e, "x", ev.x);
            evDouble(e, "y", ev.y);
            evDouble(e, "z", ev.z);
        };
        phpHook<event::player::PlayerBedEnterEvent>(pl, slot, prio, ignoreCancelled, f, {});
    } else if (evName == "PlayerBedLeave") {
        auto f = [](zval* e, event::player::PlayerBedLeaveEvent& ev) {
            fillPlayer(e, ev);
            evDouble(e, "x", ev.x);
            evDouble(e, "y", ev.y);
            evDouble(e, "z", ev.z);
        };
        phpHook<event::player::PlayerBedLeaveEvent>(pl, slot, prio, ignoreCancelled, f, {});
    } else if (evName == "DoorToggle") {
        auto f = [](zval* e, event::block::DoorToggleEvent& ev) {
            evString(e, "player", ev.player ? ev.player->getName() : std::string());
            evDouble(e, "x", ev.x);
            evDouble(e, "y", ev.y);
            evDouble(e, "z", ev.z);
        };
        phpHook<event::block::DoorToggleEvent>(pl, slot, prio, ignoreCancelled, f, {});
    } else if (evName == "PlayerInteract") {
        auto f = [](zval* e, event::player::PlayerInteractEvent& ev) {
            fillPlayer(e, ev);
            evDouble(e, "x", ev.blockX);
            evDouble(e, "y", ev.blockY);
            evDouble(e, "z", ev.blockZ);
            evDouble(e, "face", ev.face);
            const char* act = "left_click_block";
            if (ev.action == event::player::PlayerInteractEvent::RIGHT_CLICK_BLOCK)
                act = "right_click_block";
            else if (ev.action == event::player::PlayerInteractEvent::RIGHT_CLICK_AIR)
                act = "right_click_air";
            else if (ev.action == event::player::PlayerInteractEvent::LEFT_CLICK_AIR)
                act = "left_click_air";
            else if (ev.action == event::player::PlayerInteractEvent::PHYSICAL)
                act = "physical";
            evString(e, "action", act);
            fillItemStack(e, "item", ev.item);
        };
        phpHook<event::player::PlayerInteractEvent>(pl, slot, prio, ignoreCancelled, f, {});
    } else if (evName == "PlayerInteractEntity") {
        auto f = [](zval* e, event::player::PlayerInteractEntityEvent& ev) {
            fillPlayer(e, ev);
            evLong(e, "targetEid", ev.targetEid);
            evLong(e, "targetType", ev.targetType);
            evLong(e, "action", ev.action);
            evBool(e, "hasBody", ev.target != nullptr);
        };
        phpHook<event::player::PlayerInteractEntityEvent>(pl, slot, prio, ignoreCancelled, f, {});
    } else if (evName == "PlayerMove") {
        auto f = [](zval* e, event::player::PlayerMoveEvent& ev) {
            evString(e, "player", ev.player ? ev.player->getName() : std::string());
            evDouble(e, "fromX", ev.fromX);
            evDouble(e, "fromY", ev.fromY);
            evDouble(e, "fromZ", ev.fromZ);
            evDouble(e, "toX", ev.toX);
            evDouble(e, "toY", ev.toY);
            evDouble(e, "toZ", ev.toZ);
        };
        phpHook<event::player::PlayerMoveEvent>(pl, slot, prio, ignoreCancelled, f, {});
    } else if (evName == "PlayerDropItem") {
        auto f = [](zval* e, event::player::PlayerDropItemEvent& ev) {
            evString(e, "player", ev.player ? ev.player->getName() : std::string());
            fillItemStack(e, "item", ev.item);
        };
        phpHook<event::player::PlayerDropItemEvent>(pl, slot, prio, ignoreCancelled, f, {});
    } else if (evName == "PlayerItemHeld") {
        auto f = [](zval* e, event::player::PlayerItemHeldEvent& ev) {
            evString(e, "player", ev.player ? ev.player->getName() : std::string());
            fillItemStack(e, "item", ev.item);
            evLong(e, "slot", ev.slot);
        };
        phpHook<event::player::PlayerItemHeldEvent>(pl, slot, prio, ignoreCancelled, f, {});
    } else if (evName == "PlayerExhaust") {
        auto f = [](zval* e, event::player::PlayerExhaustEvent& ev) {
            evString(e, "player", ev.player ? ev.player->getName() : std::string());
            evDouble(e, "amount", ev.amount());
            evString(e, "cause", event::player::PlayerExhaustEvent::causeName(ev.cause()));
        };
        auto rb = [](zval* e, event::player::PlayerExhaustEvent& ev) {
            double a = 0;
            if (evPropNumber(e, "amount", a))
                ev.setAmount(static_cast<float>(a));
        };
        phpHook<event::player::PlayerExhaustEvent>(pl, slot, prio, ignoreCancelled, f, rb);
    } else if (evName == "PlayerHungerChange") {
        auto f = [](zval* e, event::player::PlayerHungerChangeEvent& ev) {
            evString(e, "player", ev.player ? ev.player->getName() : std::string());
            evLong(e, "old_level", ev.getOldLevel());
            evLong(e, "new_level", ev.getNewLevel());
            evString(e, "reason", event::player::PlayerHungerChangeEvent::reasonName(ev.reason()));
        };
        auto rb = [](zval* e, event::player::PlayerHungerChangeEvent& ev) {
            double lvl = 0;
            if (evPropNumber(e, "new_level", lvl))
                ev.setNewLevel(static_cast<int32_t>(lvl));
        };
        phpHook<event::player::PlayerHungerChangeEvent>(pl, slot, prio, ignoreCancelled, f, rb);
    } else if (evName == "PlayerToggleSneak") {
        auto f = [](zval* e, event::player::PlayerToggleSneakEvent& ev) {
            evString(e, "player", ev.player ? ev.player->getName() : std::string());
            evBool(e, "sneaking", ev.isSneaking());
        };
        phpHook<event::player::PlayerToggleSneakEvent>(pl, slot, prio, ignoreCancelled, f, {});
    } else if (evName == "PlayerToggleSprint") {
        auto f = [](zval* e, event::player::PlayerToggleSprintEvent& ev) {
            evString(e, "player", ev.player ? ev.player->getName() : std::string());
            evBool(e, "sprinting", ev.isSprinting());
        };
        phpHook<event::player::PlayerToggleSprintEvent>(pl, slot, prio, ignoreCancelled, f, {});
    } else if (evName == "PlayerAnimation") {
        auto f = [](zval* e, event::player::PlayerAnimationEvent& ev) {
            evString(e, "player", ev.player ? ev.player->getName() : std::string());
            evLong(e, "animation", ev.animationId());
            evString(e, "action",
                     event::player::PlayerAnimationEvent::animationName(ev.animationId()));
        };
        phpHook<event::player::PlayerAnimationEvent>(pl, slot, prio, ignoreCancelled, f, {});
    } else if (evName == "PlayerPreLogin") {
        auto f = [](zval* e, event::player::PlayerPreLoginEvent& ev) {
            evString(e, "player", ev.player ? ev.player->getName() : std::string());
            evString(e, "ip", ev.ip());
            evLong(e, "port", ev.port());
            evString(e, "client_id", ev.clientId());
            evString(e, "message", ev.kickMessage());
        };
        auto rb = [](zval* e, event::player::PlayerPreLoginEvent& ev) {
            std::string msg;
            if (evPropString(e, "message", msg))
                ev.setKickMessage(msg);
        };
        phpHook<event::player::PlayerPreLoginEvent>(pl, slot, prio, ignoreCancelled, f, rb);
    } else if (evName == "PlayerGamemodeChange") {
        auto f = [](zval* e, event::player::PlayerGamemodeChangeEvent& ev) {
            evString(e, "player", ev.player ? ev.player->getName() : std::string());
            evLong(e, "old_gamemode", ev.getOldGamemode());
            evLong(e, "new_gamemode", ev.getNewGamemode());
        };
        phpHook<event::player::PlayerGamemodeChangeEvent>(pl, slot, prio, ignoreCancelled, f, {});
    } else if (evName == "PlayerCreation") {
        auto f = [](zval* e, event::player::PlayerCreationEvent& ev) {
            evString(e, "player", "");
            evString(e, "ip", ev.ip());
            evLong(e, "port", ev.port());
        };
        phpHook<event::player::PlayerCreationEvent>(pl, slot, prio, ignoreCancelled, f, {});
    } else if (evName == "PlayerBucket") {
        auto f = [](zval* e, event::player::PlayerBucketEvent& ev) {
            evString(e, "player", ev.player ? ev.player->getName() : std::string());
            fillItemStack(e, "bucket", ev.getBucket());
            evLong(e, "liquid_id", ev.getLiquidId());
            evDouble(e, "x", ev.getBlockX());
            evDouble(e, "y", ev.getBlockY());
            evDouble(e, "z", ev.getBlockZ());
            evString(e, "action", "pour");
        };
        phpHook<event::player::PlayerBucketEvent>(pl, slot, prio, ignoreCancelled, f, {});
    } else if (evName == "PlayerBucketFill") {
        auto f = [](zval* e, event::player::PlayerBucketFillEvent& ev) {
            evString(e, "player", ev.player ? ev.player->getName() : std::string());
            fillItemStack(e, "bucket", ev.getBucket());
            evLong(e, "liquid_id", ev.getLiquidId());
            evDouble(e, "x", ev.getBlockX());
            evDouble(e, "y", ev.getBlockY());
            evDouble(e, "z", ev.getBlockZ());
            evString(e, "action", "fill");
        };
        phpHook<event::player::PlayerBucketFillEvent>(pl, slot, prio, ignoreCancelled, f, {});
    } else if (evName == "InventoryOpen") {
        auto f = [](zval* e, event::inventory::InventoryOpenEvent& ev) {
            evString(e, "player", ev.who ? ev.who->getName() : std::string());
            evString(e, "inventory", ev.inv ? ev.inv->getName() : std::string());
        };
        phpHook<event::inventory::InventoryOpenEvent>(pl, slot, prio, ignoreCancelled, f, {});
    } else if (evName == "InventoryClick") {
        auto f = [](zval* e, event::inventory::InventoryClickEvent& ev) {
            evString(e, "player", ev.who ? ev.who->getName() : std::string());
            evString(e, "inventory", ev.inv ? ev.inv->getName() : std::string());
            evLong(e, "slot", ev.slot);
            fillItemStack(e, "item", ev.item);
        };
        phpHook<event::inventory::InventoryClickEvent>(pl, slot, prio, ignoreCancelled, f, {});
    } else if (evName == "InventoryClose") {
        auto f = [](zval* e, event::inventory::InventoryCloseEvent& ev) {
            evString(e, "player", ev.who ? ev.who->getName() : std::string());
            evString(e, "inventory", ev.inv ? ev.inv->getName() : std::string());
        };
        phpHook<event::inventory::InventoryCloseEvent>(pl, slot, prio, ignoreCancelled, f, {});
    } else if (evName == "WorldLoad") {
        auto f = [](zval* e, event::world::WorldLoadEvent& ev) {
            evString(e, "world", ev.world ? ev.world->name() : std::string());
            evLong(e, "dimension", ev.world ? ev.world->dimension() : 0);
        };
        phpHook<event::world::WorldLoadEvent>(pl, slot, prio, ignoreCancelled, f, {});
    } else if (evName == "WorldUnload") {
        auto f = [](zval* e, event::world::WorldUnloadEvent& ev) {
            evString(e, "world", ev.world ? ev.world->name() : std::string());
            evLong(e, "dimension", ev.world ? ev.world->dimension() : 0);
        };
        phpHook<event::world::WorldUnloadEvent>(pl, slot, prio, ignoreCancelled, f, {});
    } else {
        // Unknown name: a PLUGIN-DEFINED custom event, fired through
        // Events::fire() — VM-local, like the Lua surface.
        csphp::registerCustomEvent(pl, evName, callable);
    }
}

static PHP_FUNCTION(cs_events_fire) {
    char* name = nullptr;
    size_t len = 0;
    zval* data = nullptr;
    ZEND_PARSE_PARAMETERS_START(2, 2)
    Z_PARAM_STRING(name, len)
    Z_PARAM_ZVAL(data)
    ZEND_PARSE_PARAMETERS_END();
    PhpPlugin* pl = needPlugin();
    if (!pl)
        RETURN_THROWS();
    csphp::fireCustomEvent(pl, std::string(name, len), data);
}

void appendEventsFunctions(std::vector<zend_function_entry>& out) {
    out.insert(out.end(), {
        zend_function_entry{"cs_events_on", ZEND_FN(cs_events_on), ai2, 2, 0},
        zend_function_entry{"cs_events_fire", ZEND_FN(cs_events_fire), ai2, 2, 0},
    });
}

} // namespace csphpdetail

namespace csphp {

// Custom events live per plugin (VM-local, like the Lua registry table);
// slots point at the plugin's callback store and die with it.
namespace {
std::unordered_map<PhpPlugin*, std::unordered_map<std::string, std::vector<size_t>>> g_custom;
}

void registerCustomEvent(PhpPlugin* plugin, const std::string& name, zval* callable) {
    plugin->addCallback(callable);
    g_custom[plugin][name].push_back(plugin->callbacksSize() - 1);
}

void fireCustomEvent(PhpPlugin* plugin, const std::string& name, zval* data) {
    auto it = g_custom.find(plugin);
    if (it == g_custom.end())
        return;
    auto handlers = it->second.find(name);
    if (handlers == it->second.end())
        return;
    // Copy the list: a handler may fire further events of the same name.
    const std::vector<size_t> slots = handlers->second;
    zval arg[1];
    arg[0] = *data;
    for (size_t slot : slots)
        plugin->invokeSlot(slot, 1, arg);
}

void clearCustomEvents(PhpPlugin* plugin) {
    g_custom.erase(plugin);
}

} // namespace csphp
} // namespace cursestone::plugin
