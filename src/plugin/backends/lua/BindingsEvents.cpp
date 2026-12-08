/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
| |   | | | | '__/ __|/ _ \`--. \ __/ _ \| '_ \ / _ \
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
// Lua event bindings and supported event names.
//
// events.on("PlayerJoin", function(e) ... end)
// events.on("PlayerQuit", function(e) ... end)
// events.on("PlayerChat", function(e) ... end)
// events.on("PlayerMove", function(e) ... end)
// events.on("PlayerDropItem", function(e) ... end)
// events.on("PlayerItemHeld", function(e) ... end)
// events.on("BlockBreak", function(e) ... end)
// events.on("BlockPlace", function(e) ... end)
// events.on("EntityDamage", function(e) ... end)
// events.on("EntityDamageByEntity", function(e) ... end)
// events.on("EntityCombustByEntity", function(e) ... end)
// events.on("EntityEffect", function(e) ... end) -- cancellable
// events.on("EntityEffectRemove", function(e) ... end)
// events.on("MobAI", function(e) ... end) -- cancellable: e.entity /
//     e.entityName / e.entityType / e.x / e.y / e.z; cancelling parks the
//     mob for the tick (no goals, no movement)
// events.on("PlayerDeath", function(e) ... end)
// events.on("PlayerRespawn", function(e) ... end)
// events.on("PlayerBedEnter", function(e) ... end)
// events.on("PlayerSleepInBed", function(e) ... end) -- Alias for PlayerBedEnter.
// events.on("PlayerBedLeave", function(e) ... end)
// events.on("DoorToggle", function(e) ... end)
// events.on("PlayerInteract", function(e) ... end)
// events.on("InventoryOpen", function(e) ... end)
// events.on("InventoryClick", function(e) ... end)
// events.on("InventoryClose", function(e) ... end)
// events.on("WorldLoad", function(e) ... end)   -- e.world name, e.dimension
// events.on("WorldUnload", function(e) ... end) -- cancellable, e.world name
//
// Event fields:
// - Player events: e.player and e.message.
// - PlayerMove: e.player and fromX/fromY/fromZ/toX/toY/toZ.
// - Item events: e.item_id, e.item_meta, and e.item_count.
// - Block events: e.player, e.x, e.y, e.z, and e.block_id.
// - Damage events: e.entity, writable e.amount, e.cause, e.finalDamage,
//   and the writable modifier rates in e.modifiers (base mirrors
//   e.amount; resistance/armor/protection/strength/weakness are the
//   multiplicative factors).
// - EntityDamageByEntity also provides e.damager and the writable
//   e.knockback. EntityCombustByEntity provides e.damager, e.entity and
//   the writable e.duration.
// - EntityEffect provides e.entity, e.effectId, e.duration (ticks) and
//   e.amplifier; world-mob victims also carry e.entityName and
//   e.entityType. EntityEffectRemove provides e.entity, e.effectId,
//   e.amplifier and e.expired (true when the duration ran out, false for
//   an explicit removal); it is not cancellable.
// - Inventory events: e.player and e.inventory; InventoryClick also
//   provides e.slot with e.item_id/e.item_meta/e.item_count.
// - Call e.cancel() to cancel cancellable events.
//
// Listeners use NORMAL priority and are removed when their plugin is disabled.
#include "plugin/backends/lua/LuaBindings.h"
#include "plugin/backends/lua/LuaPlugin.h"
#include "Player.h" // Complete Player definition.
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
#include "entity/EntityTypes.h"
#include "event/inventory/InventoryCloseEvent.h"
#include "event/inventory/InventoryClickEvent.h"
#include "event/inventory/InventoryOpenEvent.h"
#include "event/world/WorldLoadEvent.h"
#include "event/world/WorldUnloadEvent.h"
#include "world/World.h"
#include <cctype>
#include <functional>
#include <string>
#include <type_traits>

namespace cursestone::plugin {

namespace {

// Marks the event table as cancelled.
int l_cancel(lua_State* L) {
    lua_pushboolean(L, 1);
    lua_setfield(L, lua_upvalueindex(1), "cancelled");
    return 0;
}

// Creates the event table, calls the Lua handler, and applies writable fields.
template <typename EventT>
void hook(LuaPlugin* pl, int fnRef, std::function<void(lua_State*, int /*eIdx*/, EventT&)> fill,
          std::function<void(lua_State*, int /*eIdx*/, EventT&)> readBack) {
    // Priority + ignoreCancelled come from events.on's optional arguments
    // (parsed into the plugin's registration context by events_on).
    event::EventManager::get().listen<EventT>(
        pl, // The plugin owns the listener.
        [pl, fnRef, fill, readBack](EventT& ev) {
            if (!pl->isEnabled())
                return;
            lua_State* L = pl->L();
            int base = lua_gettop(L);

            lua_newtable(L); // Event table.
            int eIdx = lua_gettop(L);

            // Bind cancel() to the event table.
            lua_pushvalue(L, eIdx);
            lua_pushcclosure(L, l_cancel, 1);
            lua_setfield(L, eIdx, "cancel");

            fill(L, eIdx, ev);

            // Push the handler before its argument.
            lua_rawgeti(L, LUA_REGISTRYINDEX, fnRef);
            lua_pushvalue(L, eIdx);
            if (pl->pcall(1, 0)) {
                // Apply cancellation only to cancellable event types.
                lua_getfield(L, eIdx, "cancelled");
                if (lua_toboolean(L, -1)) {
                    if constexpr (std::is_base_of_v<event::Cancellable, EventT>) {
                        ev.setCancelled(true);
                    }
                }
                lua_pop(L, 1);
                if (readBack)
                    readBack(L, eIdx, ev);
            }
            lua_settop(L, base); // Restore the Lua stack.
        },
        pl->pendingPriority_, pl->pendingIgnoreCancelled_);
}

// Sets the player name, using an empty string for null players.
template <typename EventT>
void fillPlayer(lua_State* L, int eIdx, EventT& ev) {
    lua_pushstring(L, ev.player ? ev.player->getName().c_str() : "");
    lua_setfield(L, eIdx, "player");
}

// Sets the player name and the event message (join/quit/chat).
template <typename EventT>
void fillPlayerMessage(lua_State* L, int eIdx, EventT& ev) {
    fillPlayer<EventT>(L, eIdx, ev);
    lua_pushstring(L, ev.message.c_str());
    lua_setfield(L, eIdx, "message");
}

// Applies a modified message from the event table.
template <typename EventT>
void readBackMessage(lua_State* L, int eIdx, EventT& ev) {
    lua_getfield(L, eIdx, "message");
    if (const char* s = lua_tostring(L, -1))
        ev.message = s;
    lua_pop(L, 1);
}

// Adds the player and block coordinates to the event table.
template <typename EventT>
void fillBlock(lua_State* L, int eIdx, EventT& ev) {
    lua_pushstring(L, ev.player ? ev.player->getName().c_str() : "");
    lua_setfield(L, eIdx, "player");
    lua_pushnumber(L, (lua_Number)ev.pos.x);
    lua_setfield(L, eIdx, "x");
    lua_pushnumber(L, (lua_Number)ev.pos.y);
    lua_setfield(L, eIdx, "y");
    lua_pushnumber(L, (lua_Number)ev.pos.z);
    lua_setfield(L, eIdx, "z");
    lua_pushinteger(L, (lua_Integer)ev.block_id);
    lua_setfield(L, eIdx, "block_id");
}

// Adds the item stack fields using the given prefix.
void fillItemStack(lua_State* L, int eIdx, const char* prefix,
                   const cursestone::item::ItemStack& st) {
    lua_pushfstring(L, "%s_id", prefix);
    lua_pushinteger(L, (lua_Integer)st.id);
    lua_settable(L, eIdx);
    lua_pushfstring(L, "%s_meta", prefix);
    lua_pushinteger(L, (lua_Integer)st.meta);
    lua_settable(L, eIdx);
    lua_pushfstring(L, "%s_count", prefix);
    lua_pushinteger(L, (lua_Integer)st.count);
    lua_settable(L, eIdx);
}

// Adds a readable entity identifier to the event table.
void fillEntityField(lua_State* L, int eIdx, const char* field, cursestone::entity::Entity* e) {
    if (!e) {
        lua_pushstring(L, "unknown");
        lua_setfield(L, eIdx, field);
        return;
    }
    if (auto* pl = dynamic_cast<Player*>(e)) {
        lua_pushstring(L, pl->getName().c_str());
    } else {
        // lua_pushfstring has no "ll" length modifier (Lua 5.3 formats
        // through its own converter, not printf's), so the id joins a
        // plain string.
        lua_pushstring(L, ("eid:" + std::to_string(e->runtimeId())).c_str());
    }
    lua_setfield(L, eIdx, field);
}

// Adds the mob victim identity to an event table: e.entity ("eid:N",
// the same shape a non-player Entity victim carries), e.entityName and
// e.entityType. Mob victims are world records without a C++ Entity
// object, so the (eid, network type) pair is their whole identity.
void pushMobVictimFields(lua_State* L, int eIdx, int64_t victimEid, int32_t victimType) {
    lua_pushstring(L, ("eid:" + std::to_string(victimEid)).c_str());
    lua_setfield(L, eIdx, "entity");
    const char* name = entity::mobTypeName(victimType);
    lua_pushstring(L, name ? name : "");
    lua_setfield(L, eIdx, "entityName");
    lua_pushinteger(L, (lua_Integer)victimType);
    lua_setfield(L, eIdx, "entityType");
}

// Converts damage causes to lowercase event names.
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

// Adds the victim, damage amount, cause, modifier rates, and finalized
// damage to the event table. Mob victims (entity == nullptr, victimEid !=
// 0) resolve to the "eid:N" identity plus the mob name/type extras.
void fillDamage(lua_State* L, int eIdx, event::entity::EntityDamageEvent& ev) {
    if (ev.entity)
        fillEntityField(L, eIdx, "entity", ev.entity);
    else if (ev.victimEid != 0)
        pushMobVictimFields(L, eIdx, ev.victimEid, ev.victimType);
    else {
        lua_pushstring(L, "unknown");
        lua_setfield(L, eIdx, "entity");
    }
    lua_pushnumber(L, (lua_Number)ev.amount);
    lua_setfield(L, eIdx, "amount");
    lua_pushstring(L, damageCauseName(ev.cause));
    lua_setfield(L, eIdx, "cause");
    // Modifier rates of the reference damage model. Only MODIFIER_BASE is
    // additive and mirrors e.amount; the rest are multiplicative factors.
    using event::entity::DamageModifier;
    lua_newtable(L);
    lua_pushnumber(L, (lua_Number)ev.getDamage(DamageModifier::MODIFIER_BASE));
    lua_setfield(L, -2, "base");
    lua_pushnumber(L, (lua_Number)ev.getRateDamage(DamageModifier::MODIFIER_RESISTANCE));
    lua_setfield(L, -2, "resistance");
    lua_pushnumber(L, (lua_Number)ev.getRateDamage(DamageModifier::MODIFIER_ARMOR));
    lua_setfield(L, -2, "armor");
    lua_pushnumber(L, (lua_Number)ev.getRateDamage(DamageModifier::MODIFIER_PROTECTION));
    lua_setfield(L, -2, "protection");
    lua_pushnumber(L, (lua_Number)ev.getRateDamage(DamageModifier::MODIFIER_STRENGTH));
    lua_setfield(L, -2, "strength");
    lua_pushnumber(L, (lua_Number)ev.getRateDamage(DamageModifier::MODIFIER_WEAKNESS));
    lua_setfield(L, -2, "weakness");
    lua_setfield(L, eIdx, "modifiers");
    lua_pushnumber(L, (lua_Number)ev.getFinalDamage());
    lua_setfield(L, eIdx, "finalDamage");
}

// Applies the writable damage fields from the event table: the base
// amount (clamped at zero) and the modifier rates (clamped at zero).
void readBackDamage(lua_State* L, int eIdx, event::entity::EntityDamageEvent& ev) {
    lua_getfield(L, eIdx, "amount");
    if (lua_isnumber(L, -1)) {
        lua_Number a = lua_tonumber(L, -1);
        ev.amount = (float)(a > 0 ? a : 0);
    }
    lua_pop(L, 1);
    lua_getfield(L, eIdx, "modifiers");
    if (lua_istable(L, -1)) {
        using event::entity::DamageModifier;
        struct RateField {
            const char* name;
            DamageModifier modifier;
        };
        static constexpr RateField kRateFields[] = {
            {"resistance", DamageModifier::MODIFIER_RESISTANCE},
            {"armor", DamageModifier::MODIFIER_ARMOR},
            {"protection", DamageModifier::MODIFIER_PROTECTION},
            {"strength", DamageModifier::MODIFIER_STRENGTH},
            {"weakness", DamageModifier::MODIFIER_WEAKNESS},
        };
        for (const RateField& field : kRateFields) {
            lua_getfield(L, -1, field.name);
            if (lua_isnumber(L, -1)) {
                lua_Number r = lua_tonumber(L, -1);
                ev.setRateDamage((float)(r > 0 ? r : 0), field.modifier);
            }
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);
}

// Adds the attacker and the knockback strength to the damage event table.
void fillDamageByEntity(lua_State* L, int eIdx, event::entity::EntityDamageByEntityEvent& ev) {
    fillDamage(L, eIdx, ev);
    fillEntityField(L, eIdx, "damager", ev.damager);
    lua_pushnumber(L, (lua_Number)ev.getKnockBack());
    lua_setfield(L, eIdx, "knockback");
}

// Applies the modified knockback strength, clamped at zero or greater.
void readBackKnockBack(lua_State* L, int eIdx, event::entity::EntityDamageByEntityEvent& ev) {
    lua_getfield(L, eIdx, "knockback");
    if (lua_isnumber(L, -1)) {
        lua_Number k = lua_tonumber(L, -1);
        ev.setKnockBack((float)(k > 0 ? k : 0));
    }
    lua_pop(L, 1);
}

// Parses events.on's optional arguments: priority name (arg 3) and
// ignoreCancelled (arg 4). Defaults keep the historic NORMAL semantics.
void parseRegistrationArgs(LuaPlugin* pl, lua_State* L) {
    pl->pendingPriority_ = event::EventPriority::NORMAL;
    pl->pendingIgnoreCancelled_ = false;
    if (lua_gettop(L) >= 3 && !lua_isnil(L, 3)) {
        const char* p = luaL_checkstring(L, 3);
        std::string key = p;
        for (char& c : key)
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        if (key == "LOWEST")
            pl->pendingPriority_ = event::EventPriority::LOWEST;
        else if (key == "LOW")
            pl->pendingPriority_ = event::EventPriority::LOW;
        else if (key == "HIGH")
            pl->pendingPriority_ = event::EventPriority::HIGH;
        else if (key == "HIGHEST")
            pl->pendingPriority_ = event::EventPriority::HIGHEST;
        else if (key == "MONITOR")
            pl->pendingPriority_ = event::EventPriority::MONITOR;
        else if (key != "NORMAL")
            luaL_error(L, "unknown priority: %s (LOWEST..MONITOR)", p);
    }
    if (lua_gettop(L) >= 4 && !lua_isnil(L, 4))
        pl->pendingIgnoreCancelled_ = lua_toboolean(L, 4);
}

} // namespace

namespace csbridge {

// Registers a Lua event listener.
int events_on(lua_State* L) {
    LuaPlugin* pl = LuaPlugin::from(L);
    std::string name = luaL_checkstring(L, 1);
    luaL_checktype(L, 2, LUA_TFUNCTION);
    parseRegistrationArgs(pl, L);
    lua_pushvalue(L, 2);
    int ref = luaL_ref(L, LUA_REGISTRYINDEX);

    if (name == "PlayerJoin") {
        hook<event::player::PlayerJoinEvent>(pl, ref, fillPlayerMessage<event::player::PlayerJoinEvent>,
                                             readBackMessage<event::player::PlayerJoinEvent>);
    } else if (name == "PlayerQuit") {
        hook<event::player::PlayerQuitEvent>(pl, ref, fillPlayerMessage<event::player::PlayerQuitEvent>,
                                             readBackMessage<event::player::PlayerQuitEvent>);
    } else if (name == "PlayerChat") {
        hook<event::player::PlayerChatEvent>(pl, ref, fillPlayerMessage<event::player::PlayerChatEvent>,
                                             readBackMessage<event::player::PlayerChatEvent>);
    } else if (name == "BlockBreak") {
        auto f = [](lua_State* L, int eIdx, event::block::BlockBreakEvent& ev) {
            fillBlock(L, eIdx, ev);
        };
        hook<event::block::BlockBreakEvent>(pl, ref, f, {});
    } else if (name == "BlockPlace") {
        auto f = [](lua_State* L, int eIdx, event::block::BlockPlaceEvent& ev) {
            fillBlock(L, eIdx, ev);
        };
        hook<event::block::BlockPlaceEvent>(pl, ref, f, {});
    } else if (name == "EntityDamage") {
        auto f = [](lua_State* L, int eIdx, event::entity::EntityDamageEvent& ev) {
            fillDamage(L, eIdx, ev);
        };
        hook<event::entity::EntityDamageEvent>(pl, ref, f, readBackDamage);
    } else if (name == "EntityDamageByEntity") {
        auto f = [](lua_State* L, int eIdx, event::entity::EntityDamageByEntityEvent& ev) {
            fillDamageByEntity(L, eIdx, ev);
        };
        // Applies writable damage, modifier rate and knockback changes.
        hook<event::entity::EntityDamageByEntityEvent>(
            pl, ref, f,
            std::function<void(lua_State*, int, event::entity::EntityDamageByEntityEvent&)>(
                [](lua_State* L, int eIdx, event::entity::EntityDamageByEntityEvent& ev) {
                    readBackDamage(L, eIdx, ev);
                    readBackKnockBack(L, eIdx, ev);
                }));
    } else if (name == "EntityCombustByEntity") {
        // Fired when Fire Aspect sets a victim on fire; e.duration is
        // writable and the event is cancellable.
        auto f = [](lua_State* L, int eIdx, event::entity::EntityCombustByEntityEvent& ev) {
            fillEntityField(L, eIdx, "entity", ev.combustee);
            fillEntityField(L, eIdx, "damager", ev.combuster);
            lua_pushinteger(L, (lua_Integer)ev.getDuration());
            lua_setfield(L, eIdx, "duration");
        };
        auto rb = [](lua_State* L, int eIdx, event::entity::EntityCombustByEntityEvent& ev) {
            lua_getfield(L, eIdx, "duration");
            if (lua_isnumber(L, -1))
                ev.setDuration((int)lua_tointeger(L, -1));
            lua_pop(L, 1);
        };
        hook<event::entity::EntityCombustByEntityEvent>(pl, ref, f, rb);
    } else if (name == "EntityEffect") {
        auto f = [](lua_State* L, int eIdx, event::entity::EntityEffectEvent& ev) {
            if (ev.victim)
                fillEntityField(L, eIdx, "entity", ev.victim);
            else
                pushMobVictimFields(L, eIdx, ev.victimEid, ev.victimType);
            lua_pushinteger(L, (lua_Integer)ev.effectId);
            lua_setfield(L, eIdx, "effectId");
            lua_pushinteger(L, (lua_Integer)ev.duration);
            lua_setfield(L, eIdx, "duration");
            lua_pushinteger(L, (lua_Integer)ev.amplifier);
            lua_setfield(L, eIdx, "amplifier");
        };
        hook<event::entity::EntityEffectEvent>(pl, ref, f, {});
    } else if (name == "EntityEffectRemove") {
        auto f = [](lua_State* L, int eIdx, event::entity::EntityEffectRemoveEvent& ev) {
            if (ev.victim)
                fillEntityField(L, eIdx, "entity", ev.victim);
            else
                pushMobVictimFields(L, eIdx, ev.victimEid, ev.victimType);
            lua_pushinteger(L, (lua_Integer)ev.effectId);
            lua_setfield(L, eIdx, "effectId");
            lua_pushinteger(L, (lua_Integer)ev.amplifier);
            lua_setfield(L, eIdx, "amplifier");
            lua_pushboolean(L, ev.expired ? 1 : 0);
            lua_setfield(L, eIdx, "expired");
        };
        hook<event::entity::EntityEffectRemoveEvent>(pl, ref, f, {});
    } else if (name == "EntityDeath") {
        // Fired when a world mob's health reaches zero (after the lethal
        // damage — not cancellable; cancel EntityDamage instead).
        auto f = [](lua_State* L, int eIdx, event::entity::EntityDeathEvent& ev) {
            pushMobVictimFields(L, eIdx, ev.victimEid, ev.victimType);
            lua_pushstring(L, damageCauseName(ev.cause));
            lua_setfield(L, eIdx, "cause");
            fillEntityField(L, eIdx, "damager", ev.damager);
        };
        hook<event::entity::EntityDeathEvent>(pl, ref, f, {});
    } else if (name == "MobAI") {
        // Fired right before one mob's AI pass; e.cancel() parks the
        // body for the tick (no goals, no actuated movement).
        auto f = [](lua_State* L, int eIdx, event::entity::MobAIEvent& ev) {
            pushMobVictimFields(L, eIdx, ev.eid, ev.type);
            lua_pushnumber(L, (lua_Number)ev.x);
            lua_setfield(L, eIdx, "x");
            lua_pushnumber(L, (lua_Number)ev.y);
            lua_setfield(L, eIdx, "y");
            lua_pushnumber(L, (lua_Number)ev.z);
            lua_setfield(L, eIdx, "z");
        };
        hook<event::entity::MobAIEvent>(pl, ref, f, {});
    } else if (name == "PlayerDeath") {
        auto f = [](lua_State* L, int eIdx, event::player::PlayerDeathEvent& ev) {
            fillPlayer<event::player::PlayerDeathEvent>(L, eIdx, ev);
            lua_pushstring(L, ev.message.c_str());
            lua_setfield(L, eIdx, "message");
        };
        hook<event::player::PlayerDeathEvent>(pl, ref, f,
                                              readBackMessage<event::player::PlayerDeathEvent>);
    } else if (name == "PlayerRespawn") {
        auto f = [](lua_State* L, int eIdx, event::player::PlayerRespawnEvent& ev) {
            fillPlayer<event::player::PlayerRespawnEvent>(L, eIdx, ev);
            lua_pushnumber(L, (lua_Number)ev.respawnX);
            lua_setfield(L, eIdx, "x");
            lua_pushnumber(L, (lua_Number)ev.respawnY);
            lua_setfield(L, eIdx, "y");
            lua_pushnumber(L, (lua_Number)ev.respawnZ);
            lua_setfield(L, eIdx, "z");
        };
        // Respawn events are intentionally not cancellable.
        hook<event::player::PlayerRespawnEvent>(pl, ref, f, {});
    } else if (name == "PlayerBedEnter" || name == "PlayerSleepInBed") {
        // PlayerSleepInBed is an alias for PlayerBedEnter.
        auto f = [](lua_State* L, int eIdx, event::player::PlayerBedEnterEvent& ev) {
            fillPlayer<event::player::PlayerBedEnterEvent>(L, eIdx, ev);
            lua_pushnumber(L, (lua_Number)ev.x);
            lua_setfield(L, eIdx, "x");
            lua_pushnumber(L, (lua_Number)ev.y);
            lua_setfield(L, eIdx, "y");
            lua_pushnumber(L, (lua_Number)ev.z);
            lua_setfield(L, eIdx, "z");
        };
        hook<event::player::PlayerBedEnterEvent>(pl, ref, f, {});
    } else if (name == "PlayerBedLeave") {
        // Fired when a player stops sleeping.
        auto f = [](lua_State* L, int eIdx, event::player::PlayerBedLeaveEvent& ev) {
            fillPlayer<event::player::PlayerBedLeaveEvent>(L, eIdx, ev);
            lua_pushnumber(L, (lua_Number)ev.x);
            lua_setfield(L, eIdx, "x");
            lua_pushnumber(L, (lua_Number)ev.y);
            lua_setfield(L, eIdx, "y");
            lua_pushnumber(L, (lua_Number)ev.z);
            lua_setfield(L, eIdx, "z");
        };
        hook<event::player::PlayerBedLeaveEvent>(pl, ref, f, {});
    } else if (name == "DoorToggle") {
        // Fired when a wooden door is toggled by a player.
        auto f = [](lua_State* L, int eIdx, event::block::DoorToggleEvent& ev) {
            lua_pushstring(L, ev.player ? ev.player->getName().c_str() : "");
            lua_setfield(L, eIdx, "player");
            lua_pushnumber(L, (lua_Number)ev.x);
            lua_setfield(L, eIdx, "x");
            lua_pushnumber(L, (lua_Number)ev.y);
            lua_setfield(L, eIdx, "y");
            lua_pushnumber(L, (lua_Number)ev.z);
            lua_setfield(L, eIdx, "z");
        };
        hook<event::block::DoorToggleEvent>(pl, ref, f, {});
    } else if (name == "PlayerInteract") {
        // Fired before a block or item interaction is processed.
        auto f = [](lua_State* L, int eIdx, event::player::PlayerInteractEvent& ev) {
            fillPlayer<event::player::PlayerInteractEvent>(L, eIdx, ev);
            lua_pushnumber(L, (lua_Number)ev.blockX);
            lua_setfield(L, eIdx, "x");
            lua_pushnumber(L, (lua_Number)ev.blockY);
            lua_setfield(L, eIdx, "y");
            lua_pushnumber(L, (lua_Number)ev.blockZ);
            lua_setfield(L, eIdx, "z");
            lua_pushnumber(L, (lua_Number)ev.face);
            lua_setfield(L, eIdx, "face");
            const char* act = "left_click_block";
            if (ev.action == event::player::PlayerInteractEvent::RIGHT_CLICK_BLOCK)
                act = "right_click_block";
            else if (ev.action == event::player::PlayerInteractEvent::RIGHT_CLICK_AIR)
                act = "right_click_air";
            else if (ev.action == event::player::PlayerInteractEvent::LEFT_CLICK_AIR)
                act = "left_click_air";
            else if (ev.action == event::player::PlayerInteractEvent::PHYSICAL)
                act = "physical";
            lua_pushstring(L, act);
            lua_setfield(L, eIdx, "action");
            fillItemStack(L, eIdx, "item", ev.item);
        };
        hook<event::player::PlayerInteractEvent>(pl, ref, f, {});
    } else if (name == "PlayerInteractEntity") {
        // F10: fired when a player clicks an entity, both buttons (plugin
        // NPC bodies included). `action` carries the InteractPacket byte:
        // 1 = right-click ("use"), 2 = left-click ("attack" — the shape a
        // phone tap takes on touch clients). Cancelling swallows it.
        auto f = [](lua_State* L, int eIdx, event::player::PlayerInteractEntityEvent& ev) {
            fillPlayer<event::player::PlayerInteractEntityEvent>(L, eIdx, ev);
            lua_pushinteger(L, (lua_Integer)ev.targetEid);
            lua_setfield(L, eIdx, "targetEid");
            lua_pushinteger(L, (lua_Integer)ev.targetType);
            lua_setfield(L, eIdx, "targetType");
            lua_pushinteger(L, (lua_Integer)ev.action);
            lua_setfield(L, eIdx, "action");
            lua_pushboolean(L, ev.target != nullptr ? 1 : 0);
            lua_setfield(L, eIdx, "hasBody");
        };
        hook<event::player::PlayerInteractEntityEvent>(pl, ref, f, {});
    } else if (name == "PlayerMove") {
        // Fired for each accepted player movement packet.
        auto f = [](lua_State* L, int eIdx, event::player::PlayerMoveEvent& ev) {
            lua_pushstring(L, ev.player ? ev.player->getName().c_str() : "");
            lua_setfield(L, eIdx, "player");
            lua_pushnumber(L, (lua_Number)ev.fromX);
            lua_setfield(L, eIdx, "fromX");
            lua_pushnumber(L, (lua_Number)ev.fromY);
            lua_setfield(L, eIdx, "fromY");
            lua_pushnumber(L, (lua_Number)ev.fromZ);
            lua_setfield(L, eIdx, "fromZ");
            lua_pushnumber(L, (lua_Number)ev.toX);
            lua_setfield(L, eIdx, "toX");
            lua_pushnumber(L, (lua_Number)ev.toY);
            lua_setfield(L, eIdx, "toY");
            lua_pushnumber(L, (lua_Number)ev.toZ);
            lua_setfield(L, eIdx, "toZ");
        };
        hook<event::player::PlayerMoveEvent>(pl, ref, f, {});
    } else if (name == "PlayerDropItem") {
        // Fired before the item leaves the inventory.
        auto f = [](lua_State* L, int eIdx, event::player::PlayerDropItemEvent& ev) {
            lua_pushstring(L, ev.player ? ev.player->getName().c_str() : "");
            lua_setfield(L, eIdx, "player");
            fillItemStack(L, eIdx, "item", ev.item);
        };
        hook<event::player::PlayerDropItemEvent>(pl, ref, f, {});
    } else if (name == "PlayerItemHeld") {
        // Fired when the player selects a hotbar slot.
        auto f = [](lua_State* L, int eIdx, event::player::PlayerItemHeldEvent& ev) {
            lua_pushstring(L, ev.player ? ev.player->getName().c_str() : "");
            lua_setfield(L, eIdx, "player");
            fillItemStack(L, eIdx, "item", ev.item);
            lua_pushinteger(L, (lua_Integer)ev.slot);
            lua_setfield(L, eIdx, "slot");
        };
        hook<event::player::PlayerItemHeldEvent>(pl, ref, f, {});
    } else if (name == "PlayerExhaust") {
        // Fired before exhaustion is applied (cancellable). e.amount is
        // writable: the surviving value is what the accumulator receives.
        auto f = [](lua_State* L, int eIdx, event::player::PlayerExhaustEvent& ev) {
            lua_pushstring(L, ev.player ? ev.player->getName().c_str() : "");
            lua_setfield(L, eIdx, "player");
            lua_pushnumber(L, (lua_Number)ev.amount());
            lua_setfield(L, eIdx, "amount");
            lua_pushstring(L, event::player::PlayerExhaustEvent::causeName(ev.cause()).c_str());
            lua_setfield(L, eIdx, "cause");
        };
        auto rb = [](lua_State* L, int eIdx, event::player::PlayerExhaustEvent& ev) {
            lua_getfield(L, eIdx, "amount");
            if (lua_isnumber(L, -1))
                ev.setAmount((float)lua_tonumber(L, -1));
            lua_pop(L, 1);
        };
        hook<event::player::PlayerExhaustEvent>(pl, ref, f, rb);
    } else if (name == "PlayerHungerChange") {
        // Fired before the food level moves (cancellable). e.new_level is
        // writable; the caller clamps it into the 0..20 protocol range.
        auto f = [](lua_State* L, int eIdx, event::player::PlayerHungerChangeEvent& ev) {
            lua_pushstring(L, ev.player ? ev.player->getName().c_str() : "");
            lua_setfield(L, eIdx, "player");
            lua_pushinteger(L, (lua_Integer)ev.getOldLevel());
            lua_setfield(L, eIdx, "old_level");
            lua_pushinteger(L, (lua_Integer)ev.getNewLevel());
            lua_setfield(L, eIdx, "new_level");
            lua_pushstring(L, event::player::PlayerHungerChangeEvent::reasonName(ev.reason()));
            lua_setfield(L, eIdx, "reason");
        };
        auto rb = [](lua_State* L, int eIdx, event::player::PlayerHungerChangeEvent& ev) {
            lua_getfield(L, eIdx, "new_level");
            if (lua_isnumber(L, -1))
                ev.setNewLevel((int32_t)lua_tointeger(L, -1));
            lua_pop(L, 1);
        };
        hook<event::player::PlayerHungerChangeEvent>(pl, ref, f, rb);
    } else if (name == "PlayerToggleSneak") {
        // Fired before the sneak pose changes (cancellable).
        auto f = [](lua_State* L, int eIdx, event::player::PlayerToggleSneakEvent& ev) {
            lua_pushstring(L, ev.player ? ev.player->getName().c_str() : "");
            lua_setfield(L, eIdx, "player");
            lua_pushboolean(L, ev.isSneaking() ? 1 : 0);
            lua_setfield(L, eIdx, "sneaking");
        };
        hook<event::player::PlayerToggleSneakEvent>(pl, ref, f, {});
    } else if (name == "PlayerToggleSprint") {
        // Fired before the sprint flag changes (cancellable).
        auto f = [](lua_State* L, int eIdx, event::player::PlayerToggleSprintEvent& ev) {
            lua_pushstring(L, ev.player ? ev.player->getName().c_str() : "");
            lua_setfield(L, eIdx, "player");
            lua_pushboolean(L, ev.isSprinting() ? 1 : 0);
            lua_setfield(L, eIdx, "sprinting");
        };
        hook<event::player::PlayerToggleSprintEvent>(pl, ref, f, {});
    } else if (name == "PlayerAnimation") {
        // Fired on a client animation packet (cancellable; stops the relay
        // to other viewers only — combat is untouched).
        auto f = [](lua_State* L, int eIdx, event::player::PlayerAnimationEvent& ev) {
            lua_pushstring(L, ev.player ? ev.player->getName().c_str() : "");
            lua_setfield(L, eIdx, "player");
            lua_pushinteger(L, (lua_Integer)ev.animationId());
            lua_setfield(L, eIdx, "animation");
            lua_pushstring(L, event::player::PlayerAnimationEvent::animationName(ev.animationId()));
            lua_setfield(L, eIdx, "action");
        };
        hook<event::player::PlayerAnimationEvent>(pl, ref, f, {});
    } else if (name == "PlayerPreLogin") {
        // Fired mid-handshake, before whitelist/bans/data load (cancellable).
        // e.message is the writable kick message for a rejected connection.
        auto f = [](lua_State* L, int eIdx, event::player::PlayerPreLoginEvent& ev) {
            lua_pushstring(L, ev.player ? ev.player->getName().c_str() : "");
            lua_setfield(L, eIdx, "player");
            lua_pushstring(L, ev.ip().c_str());
            lua_setfield(L, eIdx, "ip");
            lua_pushinteger(L, (lua_Integer)ev.port());
            lua_setfield(L, eIdx, "port");
            lua_pushstring(L, ev.clientId().c_str());
            lua_setfield(L, eIdx, "client_id");
            lua_pushstring(L, ev.kickMessage().c_str());
            lua_setfield(L, eIdx, "message");
        };
        auto rb = [](lua_State* L, int eIdx, event::player::PlayerPreLoginEvent& ev) {
            lua_getfield(L, eIdx, "message");
            if (const char* s = lua_tostring(L, -1))
                ev.setKickMessage(s);
            lua_pop(L, 1);
        };
        hook<event::player::PlayerPreLoginEvent>(pl, ref, f, rb);
    } else if (name == "PlayerGamemodeChange") {
        // Fired before a game mode switch lands (cancellable).
        auto f = [](lua_State* L, int eIdx, event::player::PlayerGamemodeChangeEvent& ev) {
            lua_pushstring(L, ev.player ? ev.player->getName().c_str() : "");
            lua_setfield(L, eIdx, "player");
            lua_pushinteger(L, (lua_Integer)ev.getOldGamemode());
            lua_setfield(L, eIdx, "old_gamemode");
            lua_pushinteger(L, (lua_Integer)ev.getNewGamemode());
            lua_setfield(L, eIdx, "new_gamemode");
        };
        hook<event::player::PlayerGamemodeChangeEvent>(pl, ref, f, {});
    } else if (name == "PlayerCreation") {
        // Fired right before a Player object is built for a fresh session.
        // Observational from Lua; custom player classes are a C++-side
        // factory Not cancellable.
        auto f = [](lua_State* L, int eIdx, event::player::PlayerCreationEvent& ev) {
            lua_pushstring(L, "");
            lua_setfield(L, eIdx, "player");
            lua_pushstring(L, ev.ip().c_str());
            lua_setfield(L, eIdx, "ip");
            lua_pushinteger(L, (lua_Integer)ev.port());
            lua_setfield(L, eIdx, "port");
        };
        hook<event::player::PlayerCreationEvent>(pl, ref, f, {});
    } else if (name == "PlayerBucket") {
        // Fired before a filled bucket pours its liquid (cancellable).
        auto f = [](lua_State* L, int eIdx, event::player::PlayerBucketEvent& ev) {
            lua_pushstring(L, ev.player ? ev.player->getName().c_str() : "");
            lua_setfield(L, eIdx, "player");
            fillItemStack(L, eIdx, "bucket", ev.getBucket());
            lua_pushinteger(L, (lua_Integer)ev.getLiquidId());
            lua_setfield(L, eIdx, "liquid_id");
            lua_pushnumber(L, (lua_Number)ev.getBlockX());
            lua_setfield(L, eIdx, "x");
            lua_pushnumber(L, (lua_Number)ev.getBlockY());
            lua_setfield(L, eIdx, "y");
            lua_pushnumber(L, (lua_Number)ev.getBlockZ());
            lua_setfield(L, eIdx, "z");
            lua_pushstring(L, "pour");
            lua_setfield(L, eIdx, "action");
        };
        hook<event::player::PlayerBucketEvent>(pl, ref, f, {});
    } else if (name == "PlayerBucketFill") {
        // Fired before an empty bucket scoops a liquid source (cancellable).
        auto f = [](lua_State* L, int eIdx, event::player::PlayerBucketFillEvent& ev) {
            lua_pushstring(L, ev.player ? ev.player->getName().c_str() : "");
            lua_setfield(L, eIdx, "player");
            fillItemStack(L, eIdx, "bucket", ev.getBucket());
            lua_pushinteger(L, (lua_Integer)ev.getLiquidId());
            lua_setfield(L, eIdx, "liquid_id");
            lua_pushnumber(L, (lua_Number)ev.getBlockX());
            lua_setfield(L, eIdx, "x");
            lua_pushnumber(L, (lua_Number)ev.getBlockY());
            lua_setfield(L, eIdx, "y");
            lua_pushnumber(L, (lua_Number)ev.getBlockZ());
            lua_setfield(L, eIdx, "z");
            lua_pushstring(L, "fill");
            lua_setfield(L, eIdx, "action");
        };
        hook<event::player::PlayerBucketFillEvent>(pl, ref, f, {});
    } else if (name == "InventoryOpen") {
        // Fired when a player opens a chest/furnace window (cancellable).
        auto f = [](lua_State* L, int eIdx, event::inventory::InventoryOpenEvent& ev) {
            lua_pushstring(L, ev.who ? ev.who->getName().c_str() : "");
            lua_setfield(L, eIdx, "player");
            lua_pushstring(L, ev.inv ? ev.inv->getName().c_str() : "");
            lua_setfield(L, eIdx, "inventory");
        };
        hook<event::inventory::InventoryOpenEvent>(pl, ref, f, {});
    } else if (name == "InventoryClick") {
        // Fired for container and player inventory slot clicks (cancellable).
        auto f = [](lua_State* L, int eIdx, event::inventory::InventoryClickEvent& ev) {
            lua_pushstring(L, ev.who ? ev.who->getName().c_str() : "");
            lua_setfield(L, eIdx, "player");
            lua_pushstring(L, ev.inv ? ev.inv->getName().c_str() : "");
            lua_setfield(L, eIdx, "inventory");
            lua_pushinteger(L, (lua_Integer)ev.slot);
            lua_setfield(L, eIdx, "slot");
            fillItemStack(L, eIdx, "item", ev.item);
        };
        hook<event::inventory::InventoryClickEvent>(pl, ref, f, {});
    } else if (name == "InventoryClose") {
        // Fired when a container window closes (client close, replaced window, quit).
        auto f = [](lua_State* L, int eIdx, event::inventory::InventoryCloseEvent& ev) {
            lua_pushstring(L, ev.who ? ev.who->getName().c_str() : "");
            lua_setfield(L, eIdx, "player");
            lua_pushstring(L, ev.inv ? ev.inv->getName().c_str() : "");
            lua_setfield(L, eIdx, "inventory");
        };
        hook<event::inventory::InventoryCloseEvent>(pl, ref, f, {});
    } else if (name == "WorldLoad") {
        // Fired when a world finishes loading (startup manifest replay and
        // plugin /worlds loads). e.world is the world NAME, e.dimension is
        // 0 surface / 1 Nether. Not cancellable — the world already exists.
        auto f = [](lua_State* L, int eIdx, event::world::WorldLoadEvent& ev) {
            lua_pushstring(L, ev.world ? ev.world->name().c_str() : "");
            lua_setfield(L, eIdx, "world");
            lua_pushinteger(L, ev.world ? ev.world->dimension() : 0);
            lua_setfield(L, eIdx, "dimension");
        };
        hook<event::world::WorldLoadEvent>(pl, ref, f, {});
    } else if (name == "WorldUnload") {
        // Fired before a world unloads (cancellable). e.world is the name.
        auto f = [](lua_State* L, int eIdx, event::world::WorldUnloadEvent& ev) {
            lua_pushstring(L, ev.world ? ev.world->name().c_str() : "");
            lua_setfield(L, eIdx, "world");
            lua_pushinteger(L, ev.world ? ev.world->dimension() : 0);
            lua_setfield(L, eIdx, "dimension");
        };
        hook<event::world::WorldUnloadEvent>(pl, ref, f, {});
    } else {
        // Unknown name: a PLUGIN-DEFINED custom event (F8). Handlers live
        // in a VM-local table and fire through events.fire(name, table) —
        // same VM, same ordering guarantees as the core bus.
        luaL_unref(L, LUA_REGISTRYINDEX, ref);
        lua_pushvalue(L, 2); // the handler function
        lua_getfield(L, LUA_REGISTRYINDEX, "cursestone.customEvents");
        if (!lua_istable(L, -1)) {
            lua_pop(L, 1);
            lua_newtable(L);
            lua_pushvalue(L, -1);
            lua_setfield(L, LUA_REGISTRYINDEX, "cursestone.customEvents");
        }
        lua_getfield(L, -1, name.c_str());
        if (!lua_istable(L, -1)) {
            lua_pop(L, 1);
            lua_newtable(L);
            lua_pushvalue(L, -1);
            lua_setfield(L, -3, name.c_str());
        }
        int len = (int)luaL_len(L, -1);
        lua_pushvalue(L, -3); // handler
        lua_seti(L, -2, len + 1);
        lua_pop(L, 3); // list, table, handler
        return 0;
    }
    return 0;
}

// events.fire(name, table) — dispatches a plugin-defined custom event to
// every handler registered through events.on for that name. The table is
// passed by reference, so handler mutations are visible down the chain.
int events_fire(lua_State* L) {
    LuaPlugin* pl = LuaPlugin::from(L);
    const char* name = luaL_checkstring(L, 1);
    luaL_checktype(L, 2, LUA_TTABLE);
    lua_getfield(L, LUA_REGISTRYINDEX, "cursestone.customEvents");
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        return 0;
    }
    lua_getfield(L, -1, name);
    if (!lua_istable(L, -1)) {
        lua_pop(L, 2);
        return 0;
    }
    int len = (int)luaL_len(L, -1);
    for (int i = 1; i <= len; ++i) {
        lua_rawgeti(L, -1, i);      // handler
        lua_pushvalue(L, 2);        // the same event table
        if (!pl->pcall(1, 0))
            break; // the breaker tripped: stop dispatching
    }
    lua_pop(L, 2);
    return 0;
}

} // namespace csbridge

namespace {

// events.CAUSE — the DamageCause constant table. STAYS HAND-WRITTEN
// (constants, not callables — the
// descriptor describes method surfaces. Stamped onto the descriptor-
// created `events` global after bindGenerated runs.
void bindEventsCause(lua_State* L) {
    lua_getglobal(L, "events");
    if (!lua_istable(L, -1))
        return;
    lua_createtable(L, 0, 12);
    int ci = lua_gettop(L);
    auto setCause = [L, ci](const char* n, event::entity::DamageCause c) {
        lua_pushinteger(L, (lua_Integer)c);
        lua_setfield(L, ci, n);
    };
    setCause("CUSTOM", event::entity::DamageCause::CUSTOM);
    setCause("ENTITY_ATTACK", event::entity::DamageCause::ENTITY_ATTACK);
    setCause("CONTACT", event::entity::DamageCause::CONTACT);
    setCause("FALL", event::entity::DamageCause::FALL);
    setCause("LAVA", event::entity::DamageCause::LAVA);
    setCause("FIRE", event::entity::DamageCause::FIRE);
    setCause("FIRE_TICK", event::entity::DamageCause::FIRE_TICK);
    setCause("DROWNING", event::entity::DamageCause::DROWNING);
    setCause("CACTUS", event::entity::DamageCause::CACTUS);
    setCause("STARVATION", event::entity::DamageCause::STARVATION);
    setCause("VOID", event::entity::DamageCause::VOID);
    setCause("PROJECTILE", event::entity::DamageCause::PROJECTILE);
    lua_setfield(L, -2, "CAUSE");
    lua_pop(L, 1);
}

} // namespace

void bindEvents(lua_State* L) {
    // G4: events.on/fire are descriptor-created (EventsApi bridges —
    // the string->typed-event dispatch is one dynamic bridge). This
    // function now only registers the CAUSE constant table and runs
    // AFTER bindGenerated created the global (see registerApi).
    bindEventsCause(L);
}

} // namespace cursestone::plugin
