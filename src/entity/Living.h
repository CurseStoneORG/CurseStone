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

    // Add or upgrade an effect, replacing weaker effects with stronger ones.
    // Weaker effects are ignored; instant effects apply immediately.
    // Effect lifecycle hooks allow subclasses to synchronize client state.
    void addEffect(std::shared_ptr<Effect> e);

    // Remove the effect with the specified ID, if present.
    void removeEffect(uint8_t id);

    // Remove all active effects.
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

        float health_ = 20.0f;
    float max_health_ = 20.0f;
    // Vanilla generic.absorption pool: golden apples and the Absorption
    // effect fill it, damage drains it before touching health.
    float absorption_ = 0.0f;

    // Stores at most one active effect per ID.
    std::vector<std::shared_ptr<Effect>> effects_;
};

} // namespace cursestone