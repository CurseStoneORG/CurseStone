/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
| |   | | | | '__/ __|/ _ \`--. \ __/ _ \| '_ \ / _ \
| \__/\ |_| | |  |  \__ \  __/\__/ / || (_) | | | |  __/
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

// Base class for living entities with health, armor, and effects.
// Mobs, players, and humans derive from this class. AI is not included.
#pragma once
#include "cursestone/CsExport.h"
#include "Entity.h"
#include "Attribute.h"
#include "Effect.h"
#include "event/entity/EntityDamageEvent.h"
#include <vector>
#include <memory>

namespace cursestone::entity {

// Result of a damage() or damageByEntity() call.
// CANCELLED: No damage was applied because the entity was dead, immune, or the event was cancelled.
// HURT: Damage was applied, and the entity survived.
// KILLED: Damage was applied, and the entity died.
// Callers use this result to determine whether to synchronize the hit with clients.
// CANCELLED hits send no packets, health updates, or knockback.

enum class DamageApply {
    CANCELLED = 0,
    HURT = 1,
    KILLED = 2,
};

class CS_API Living : public Entity {
  public:
    using Entity::Entity;

    float health() const {
        return health_;
    }

    void setHealth(float h) {
        health_ = h;
    }

    float maxHealth() const {
        return max_health_;
    }

    void setMaxHealth(float m) {
        max_health_ = m;
    }

    // Apply generic damage without a known attacker using the CUSTOM cause.
    // Fires EntityDamageEvent before applying damage, allowing listeners to modify or cancel it.
    virtual DamageApply damage(float amount);

    // Apply damage from a known attacker and fire EntityDamageByEntityEvent.
    // Used by melee combat and projectile damage.
    virtual DamageApply
    damageByEntity(float amount, Entity* damager,
                   event::entity::DamageCause cause = event::entity::DamageCause::ENTITY_ATTACK);

    // Generic attack entry point matching Entity::attack(EntityDamageEvent).
    // Delegates to damage() when the attacker is unknown.
    void attack(float amount) override {
        damage(amount);
    }

    /**
     * @brief Applies a prepared damage event following the reference
     *        attack pipeline.
     *
     * The caller constructs the event (with its modifier rates filled and
     * the knockback set) and passes the projected final damage. The victim
     * cancels fire-family causes for Fire Resistance, enforces the 10-tick
     * damage immunity window, fires the event, applies the rounded final
     * damage, re-arms the window, and shoves by-entity attackers away with
     * the event's knockback (projectile hits keep the call-site shove
     * because the reference projectile pipeline knocks the victim away
     * from the projectile's own position, which is not carried here).
     *
     * @param amount The projected final damage used by the immunity window.
     * @param source The prepared damage event to fire.
     * @return CANCELLED when the event was cancelled, otherwise HURT/KILLED.
     */
    virtual DamageApply attack(float amount, event::entity::EntityDamageEvent& source);

    // Apply damage with an explicit cause and fire EntityDamageEvent.
    // Allows listeners to cancel or reduce damage based on its cause.
    // Used for fall damage, lava, fire, cactus, drowning, and starvation.
    virtual DamageApply damage(float amount, event::entity::DamageCause cause);

    // Restore health without exceeding maxHealth.
    virtual void heal(float amount, const char* regainCause = "custom");

    // Returns whether the entity's health is zero or lower.
    bool isDead() const {
        return health_ <= 0.0f;
    }

    /**
     * @brief Adds or upgrades an effect, replacing weaker effects with
     * stronger ones.
     *
     * Fires a cancellable EntityEffectEvent first. Weaker effects are
     * ignored and instant effects apply immediately. Effect lifecycle hooks
     * let subclasses synchronize client state.
     *
     * @param e The effect to apply.
     * @return True when the effect was stored or replaced a running one;
     * false when it was null, expired, cancelled by a listener, or not
     * stronger than the running effect.
     */
    bool addEffect(std::shared_ptr<Effect> e);

    /**
     * @brief Removes the effect with the specified ID, if present, and
     * fires EntityEffectRemoveEvent.
     *
     * @param id The effect id to remove.
     */
    void removeEffect(uint8_t id);

    /**
     * @brief Removes all active effects, firing EntityEffectRemoveEvent for
     * each one.
     */
    void removeAllEffects();

    bool hasEffect(uint8_t id) const;

    // Return the active effect with the specified ID, or null if absent.
    const Effect* getEffect(uint8_t id) const;

    const std::vector<std::shared_ptr<Effect>>& effects() const {
        return effects_;
    }

    // Process effect durations, periodic behaviors, and expiration.
    void tickEffects();

    void tick(uint64_t current_tick) override;

    // Current absorption pool (vanilla generic.absorption): damage is
    // consumed from this pool before health.
    float absorption() const {
        return absorption_;
    }

    // Sets the absorption pool; subclasses synchronize the attribute with
    // their clients. Negative values clamp to zero.
    virtual void setAbsorption(float v);

  protected:
    // Called whenever the absorption pool changes so subclasses can push
    // the attribute update to their viewers.
    virtual void onAbsorptionChanged() {
    }
    // Called when health decreases without causing death.
    // The default reaction broadcasts the red hurt flash to every spawned
    // player in the entity's world: the flash is a viewer-side EntityEvent,
    // so a damage path that only updates health would otherwise leave the
    // body unmarked on every screen except the victim's own.
    // Players override this to add the self health sync (SetHealthPacket
    // vignette + attribute) on top of the viewer broadcast.
    virtual void onHealthChanged();

    // Broadcast the red hurt flash (EntityEventPacket event 2) for this
    // entity to every spawned player in its world, the victim included.
    // All recipients share one packet object, and the allocation is skipped
    // entirely when no client can see the entity, so zero-viewer damage
    // (empty worlds, distant mobs) stays allocation-free.
    //
    // `world_override` — the audience resolves against Entity::world_,
    // which is only meaningful for bodies constructed with their world
    // (mobs, plugin entities). Player bodies are constructed before login
    // and keep their live world in a Player-scope member that shadows this
    // one, so the player override passes the real world explicitly; a null
    // override keeps the Entity::world_ lookup. Defaulted (not overloaded)
    // on purpose: the mangled symbol stays stable for the plugin ABI.
    void broadcastHurtFlash(World* world_override = nullptr);

    // Called when health first reaches zero or below.
    // Players override this to trigger PlayerDeathEvent.
    virtual void onDeath() {
    }

    /**
     * @brief Shoves this living body away from a source point.
     *
     * The reference knockback halves the current motion, then adds the
     * horizontal shove scaled by the base and a vertical pop clamped at
     * the base, and streams the new motion to the same-world viewers.
     *
     * @param source_x Source point X the shove pushes away from.
     * @param source_z Source point Z the shove pushes away from.
     * @param base Knockback strength (the reference default is 0.4).
     */
    virtual void applyKnockbackFrom(double source_x, double source_z, double base = 0.4);

    // Apply damage, clamp health to zero, and call onDeath() when lethal.
    // Shared by damage() and damageByEntity() to avoid duplicated logic.
    bool applyDamage(float amount);

    // Effect lifecycle hooks for subclasses to synchronize client state.
    virtual void onEffectAdded(const Effect& e) {
        (void)e;
    }

    virtual void onEffectModified(const Effect& e) {
        (void)e;
    }

    virtual void onEffectRemoved(const Effect& e) {
        (void)e;
    }

    // Default hunger effect behavior does not consume food.
    virtual void onHungerEffectTick(int amplifier) {
        (void)amplifier;
    }

    // Default saturation effect behavior does not restore food.
    virtual void onSaturationEffectTick(int amplifier) {
        (void)amplifier;
    }

    // Apply the gameplay behavior of an effect tick.
    void applyEffectBehavior(const Effect& e);

    // Shared removal path; @p expired tells listeners whether the duration
    // ran out or the effect was removed explicitly.
    void removeEffectInternal(uint8_t id, bool expired);

        float health_ = 20.0f;
    float max_health_ = 20.0f;
    // Server tick the 10-tick damage immunity window closes at (the
    // reference attackTime: 0.5 s at 20 TPS, re-armed on every applied hit).
    uint64_t attack_time_until_tick_ = 0;
    // Base damage of the last event accepted inside the window; the window
    // only rejects a new hit whose projected final damage does not exceed it.
    float last_damage_amount_ = 0.0f;
    // Vanilla generic.absorption pool: golden apples and the Absorption
    // effect fill it, damage drains it before touching health.
    float absorption_ = 0.0f;

    // Stores at most one active effect per ID.
    std::vector<std::shared_ptr<Effect>> effects_;
};

} // namespace cursestone