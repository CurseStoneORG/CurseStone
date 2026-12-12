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
// SPDX-License-Identifier: LGPL-3.0-or-later
#include "Explosion.h"
#include "Server.h"
#include "Player.h"
#include "block/BlockIds.h"
#include "block/BlockMining.h"
#include "event/EventManager.h"
#include "event/entity/EntityDamageEvent.h"
#include "event/entity/EntityExplosionEvent.h"
#include "math/Vector3.h"
#include "network/protocol/ExplodePacket.h"
#include "network/protocol/SetEntityMotionPacket.h"
#include "world/format/Chunk.h"
#include "world/particle/HugeExplodeParticle.h"
#include "world/sound/ExplodeSound.h"
#include "world/World.h"
#include <cmath>
#include <cstdlib>
#include <unordered_set>
namespace cursestone::world {
namespace {

// One destroyed cell of the blast sphere.
struct BlastCell {
    int32_t x = 0, y = 0, z = 0;
};

// Dedup key of one cell: 16-bit X, 16-bit Z and 8-bit Y — every key
// stays unique inside the blast radius the rays can reach.
uint64_t blastCellKey(int32_t x, int32_t y, int32_t z) {
    return ((uint64_t)(uint16_t)(x & 0xFFFF) << 24) |
           ((uint64_t)(uint16_t)(z & 0xFFFF) << 8) | (uint64_t)(uint8_t)y;
}

// Broadcasts one packet to every spawned viewer of the chunk that holds
// (x, z) in this world (the shared particle/event viewer filter).
void sendToWorldViewers(World* w, int32_t x, int32_t z,
                        const std::shared_ptr<network::protocol::DataPacket>& pk) {
    const int32_t cx = (int32_t)std::floor(x) >> 4;
    const int32_t cz = (int32_t)std::floor(z) >> 4;
    for (auto& p : cursestone::Server::getInstance().playersSnapshotRef()) {
        if (!p || !p->spawned() || p->isPendingRemoval())
            continue;
        if (p->getWorld() != w || !p->canSeeBlock(cx, cz))
            continue;
        p->sendPacket(pk);
    }
}

} // namespace

int Explosion::explode() {
    auto world = pos_.world();
    if (!world)
        return 0;

    // Cancellable blast: cancelling skips every block, packet and damage
    // step — a protected region simply does not explode.
    {
        event::entity::EntityExplosionEvent ev(world.get(), pos_.x, pos_.y, pos_.z,
                                               power_, breaks_blocks_);
        event::EventManager::get().call(ev);
        if (ev.isCancelled())
            return 0;
    }
    if (power_ < 0.1f)
        return 0;

    // ---- Blast rays (the reference explodeA): 16^3 rays cover the shell
    // of the source cube; each ray spends its randomized force against the
    // blast resistance of every cell it passes (resistance/5 + 0.3 per
    // stepLen cell) and each step eats stepLen * 0.75 on its own.
    std::vector<BlastCell> affected;
    if (breaks_blocks_) {
        constexpr int kRays = 16;
        constexpr double kStepLen = 0.3;
        const int last = kRays - 1;
        std::unordered_set<uint64_t> seen;
        affected.reserve(64);
        for (int i = 0; i < kRays; ++i)
            for (int j = 0; j < kRays; ++j)
                for (int k = 0; k < kRays; ++k) {
                    if (i != 0 && i != last && j != 0 && j != last && k != 0 && k != last)
                        continue; // Only the cube shell launches rays.
                    double dx = (double)i / last * 2 - 1;
                    double dy = (double)j / last * 2 - 1;
                    double dz = (double)k / last * 2 - 1;
                    const double len = std::sqrt(dx * dx + dy * dy + dz * dz);
                    if (len < 1e-9)
                        continue;
                    dx = dx / len * kStepLen;
                    dy = dy / len * kStepLen;
                    dz = dz / len * kStepLen;
                    double px = pos_.x, py = pos_.y, pz = pos_.z;
                    double force = (double)power_ * ((std::rand() % 601 + 700) / 1000.0);
                    while (force > 0.0) {
                        const int fx = (int)std::floor(px);
                        const int fy = (int)std::floor(py);
                        const int fz = (int)std::floor(pz);
                        if (fy < 0 || fy >= 256)
                            break;
                        const uint8_t id = world->getBlockId(fx, fy, fz);
                        if (id != 0) {
                            const double resistance = (double)block::blastResistance(id);
                            force -= (resistance / 5.0 + 0.3) * kStepLen;
                            if (force > 0.0 &&
                                seen.insert(blastCellKey(fx, fy, fz)).second)
                                affected.push_back({fx, fy, fz});
                        }
                        px += dx;
                        py += dy;
                        pz += dz;
                        force -= kStepLen * 0.75;
                    }
                }
    }

    // ---- Entity damage and shove (the reference explodeB): every
    // victim inside twice the radius takes the impact-scaled damage and
    // is pushed away from the source along the (source -> victim) ray.
    const double blastSize = (double)power_ * 2.0;
    if (blastSize > 0.0) {
        const auto cause = from_entity_ ? event::entity::DamageCause::ENTITY_EXPLOSION
                                        : event::entity::DamageCause::BLOCK_EXPLOSION;
        auto& srv = cursestone::Server::getInstance();
        for (auto& p : srv.playersSnapshotRef()) {
            if (!p || !p->spawned() || p->isPendingRemoval())
                continue;
            if (p->getWorld() != world.get() || p->isSpectator())
                continue;
            const math::Vector3& pos = p->position();
            const double dx = pos.x - pos_.x;
            const double dy = pos.y - pos_.y;
            const double dz = pos.z - pos_.z;
            const double distance = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (distance > blastSize)
                continue;
            const double impact = 1.0 - distance / blastSize;
            const int damage =
                (int)(((impact * impact + impact) / 2.0) * 8.0 * blastSize + 1.0);
            p->damage((float)damage, cause);
            // The reference explodeB applies the shove after the damage
            // attempt unconditionally: an immune or cancelled victim (the
            // creative gate) still takes the blast push.
            const double len = distance > 1e-6 ? distance : 1.0;
            const double vx = dx / len * impact;
            const double vy = dy / len * impact;
            const double vz = dz / len * impact;
            p->setMotion(math::Vector3{vx, vy, vz});
            // The shove rides SetEntityMotion: the victim's client
            // integrates it and every other viewer of the victim's chunk
            // sees the same lurch on the body.
            auto motion = std::make_shared<network::protocol::SetEntityMotionPacket>();
            motion->entities.push_back({p->runtimeId(), (float)vx, (float)vy, (float)vz});
            sendToWorldViewers(world.get(), (int32_t)pos.x, (int32_t)pos.z, motion);
        }
        for (MobEntity* m : world->mobs()) {
            if (!m || m->death_tick != 0 || m->health <= 0.0f)
                continue;
            const double dx = m->x - pos_.x;
            const double dy = m->y - pos_.y;
            const double dz = m->z - pos_.z;
            const double distance = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (distance > blastSize)
                continue;
            const double impact = 1.0 - distance / blastSize;
            const int damage =
                (int)(((impact * impact + impact) / 2.0) * 8.0 * blastSize + 1.0);
            world->damageMob(m->eid, (float)damage, nullptr, cause);
            // The record shove is horizontal only (the AI actuation owns
            // the vertical channel) and applies after the damage attempt
            // unconditionally: an immune mob still takes the blast push.
            const double len = distance > 1e-6 ? distance : 1.0;
            std::lock_guard<std::mutex> lk(world->mobMutex());
            m->kbx = (float)(dx / len * impact);
            m->kbz = (float)(dz / len * impact);
            m->kb_tick = srv.getCurrentTick();
        }
        // The non-living records (dropped items, falling blocks, other
        // primed TNT bodies) take the same reference setMotion shove; the
        // chain throw-off of neighboring primed bodies rides it too.
        world->blastPushRecords(pos_.x, pos_.y, pos_.z, blastSize);
    }

    // ---- Block removal and drops (the reference explodeB tail): every
    // affected cell clears, a yield share spills as item entities, and
    // each destroyed offset joins the record list the client blast
    // renders from.
    int destroyed = 0;
    if (breaks_blocks_) {
        const int yield = (int)(1.0 / (double)power_ * 100.0);
        for (const BlastCell& c : affected) {
            const uint8_t id = world->getBlockId(c.x, c.y, c.z);
            if (id == 0)
                continue; // Lost the race against another cell's falling check.
            const uint8_t data = world->getBlockData(c.x, c.y, c.z);
            world->setBlock(c.x, c.y, c.z, 0, 0);
            world->broadcastBlockUpdate(c.x, c.y, c.z);
            ++destroyed;
            // Chain reaction: a blasted TNT block primes a new body with
            // the reference random fuse and the small random toss, and it
            // spills no drop.
            if (id == block::TNT) {
                const double angle = ((double)std::rand() / ((double)RAND_MAX + 1.0) * 2.0 -
                                      1.0) *
                                     6.28318530717958647692;
                world->spawnPrimedTnt(c.x + 0.5, c.y, c.z + 0.5,
                                      std::rand() % 21 + 10, -std::sin(angle) * 0.02, 0.2,
                                      -std::cos(angle) * 0.02);
            } else if (yield > 0 && (std::rand() % 101) < yield) {
                const auto drop = block::blockDropFor(id, data);
                if (drop.first != 0)
                    world->dropItemAt(c.x + 0.5, c.y + 0.5, c.z + 0.5, drop.first, 1,
                                      drop.second);
            }
        }
    }

    // ---- The client blast (the reference explodeB tail, unconditionally
    // after the damage pass): one ExplodePacket carries the shockwave plus
    // one record per destroyed cell, so the packet size stays
    // proportional to the crater; the huge explode seed particle and the
    // blast sound ride the level channels at the detonation source right
    // after it — a no-block-breaking blast still renders and sounds.
    const int srcX = (int)std::floor(pos_.x);
    const int srcY = (int)std::floor(pos_.y);
    const int srcZ = (int)std::floor(pos_.z);
    auto pk = std::make_shared<network::protocol::ExplodePacket>();
    pk->x = (float)pos_.x;
    pk->y = (float)pos_.y;
    pk->z = (float)pos_.z;
    pk->radius = power_;
    pk->records.reserve(affected.size());
    for (const BlastCell& c : affected)
        pk->records.push_back({c.x - srcX, c.y - srcY, c.z - srcZ});
    sendToWorldViewers(world.get(), (int32_t)pos_.x, (int32_t)pos_.z, pk);

    world->addParticle(
        particle::HugeExplodeParticle(Position(pos_.x, pos_.y, pos_.z, world)));
    world->addSound(sound::ExplodeSound(Position(pos_.x, pos_.y, pos_.z, world)));
    return destroyed;
}
} // namespace cursestone::world
