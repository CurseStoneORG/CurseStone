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
#include "Player.h"
#include "entity/Human.h"
#include "item/Item.h"
#include "player/PlayerInternal.h"
#include "utils/TextColor.h"

#include "world/World.h"
#include "world/format/Chunk.h"
#include "block/Block.h"

#include "network/protocol/Info.h"
#include "network/protocol/LoginPacket.h"
#include "network/protocol/PlayStatusPacket.h"
#include "network/protocol/StartGamePacket.h"
#include "network/protocol/SetTimePacket.h"
#include "network/protocol/SetSpawnPositionPacket.h"
#include "network/protocol/SetDifficultyPacket.h"
#include "network/protocol/SetHealthPacket.h"
#include "network/protocol/AdventureSettingsPacket.h"
#include "network/protocol/PlayerListPacket.h"
#include "network/protocol/AddPlayerPacket.h"
#include "network/protocol/CraftingDataPacket.h"
#include "network/protocol/RespawnPacket.h"
#include "network/protocol/MovePlayerPacket.h"
#include "network/protocol/EntityEventPacket.h"
#include "network/protocol/SetEntityDataPacket.h"
#include "network/protocol/ResourcePacksInfoPacket.h"
#include "network/protocol/ResourcePackStackPacket.h"
#include "network/protocol/ResourcePackClientResponsePacket.h"
#include "network/protocol/ResourcePackDataInfoPacket.h"
#include "network/protocol/ResourcePackChunkDataPacket.h"
#include "network/protocol/ResourcePackChunkRequestPacket.h"
#include "resourcepacks/ResourcePackManager.h"
#include "network/protocol/LevelSoundEventPacket.h"
#include "network/protocol/AvailableCommandsPacket.h"
#include "network/protocol/CommandStepPacket.h"

#include "inventory/CraftingManager.h"
#include "inventory/PlayerInventory.h"
#include "command/Command.h"
#include "command/CommandMap.h"

#include "event/EventManager.h"
#include "event/player/PlayerJoinEvent.h"
#include "event/player/PlayerDeathEvent.h"
#include "event/player/PlayerPreLoginEvent.h"
#include "event/player/PlayerRespawnEvent.h"

#include "permission/BanList.h"

#include "nbt/NBT.h"
#include "nbt/tag/CompoundTag.h"
#include "nbt/tag/DoubleTag.h"
#include "nbt/tag/FloatTag.h"
#include "nbt/tag/ListTag.h"
#include "nbt/tag/Tag.h"
#include "block/BlockIds.h"

#include "item/ItemNbt.h"

#include "utils/MainLogger.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <climits>
#include <functional>

namespace cursestone {
namespace {

// Reads one double/float out of an NBT list; missing/out-of-range/
// wrong-type elements come back as the fallback so a truncated legacy
// list still decodes into the sanity clamps instead of crashing.
double listDouble(const nbt::Tag* list, size_t index, double fallback) {
    if (!list || nbt::type_of(list) != nbt::TAG_LIST || index >= nbt::size(list))
        return fallback;
    const nbt::Tag* e = nbt::at(list, index);
    if (!e || nbt::type_of(e) != nbt::TAG_DOUBLE)
        return fallback;
    return static_cast<const nbt::DoubleTag*>(e)->value;
}

float listFloat(const nbt::Tag* list, size_t index, float fallback) {
    if (!list || nbt::type_of(list) != nbt::TAG_LIST || index >= nbt::size(list))
        return fallback;
    const nbt::Tag* e = nbt::at(list, index);
    if (!e || nbt::type_of(e) != nbt::TAG_FLOAT)
        return fallback;
    return static_cast<const nbt::FloatTag*>(e)->value;
}

} // namespace

// Validate the login packet.
void Player::handleLogin(network::protocol::LoginPacket& pk) {
    if (logged_in_.load(std::memory_order_relaxed)) {
        return;
    }

    // Check protocol compatibility.
    if (!network::protocol::isAcceptedProtocol(pk.protocol)) {
        auto resp = std::make_shared<network::protocol::PlayStatusPacket>();

        if (pk.protocol < network::protocol::CURRENT_PROTOCOL) {
            resp->status = network::protocol::PlayStatusPacket::LOGIN_FAILED_CLIENT;
        } else {
            resp->status = network::protocol::PlayStatusPacket::LOGIN_FAILED_SERVER;
        }

        sendPacket(resp);

        // kick(), not close(): close() leaves the RakNet session open, so an
        // outdated client that answers keepalives keeps a session (and a
        // potential player slot) alive indefinitely.
        kick("disconnectionScreen.outdated" +
             std::string(pk.protocol < network::protocol::CURRENT_PROTOCOL ? "Client" : "Server"));

        return;
    }

    // Store login identity.
    cfg_.username = pk.username;
    cfg_.uuid = pk.clientUUID;
    cfg_.client_id = std::to_string(pk.clientId);

    // Store the client's skin for player-list entries.
    cfg_.skin_id = pk.skinId;
    // skinId is an arbitrary client string echoed to every player via
    // PlayerList/AddPlayer; clamp it so list packets stay well-formed.
    if (cfg_.skin_id.size() > 128)
        cfg_.skin_id.resize(128);
    cfg_.skin_data.assign(pk.skinData.begin(), pk.skinData.end());

    // The blob the player-list entry carries is the texture the client
    // parses to render the body: an empty or odd-sized one crashes the
    // 0.15.10 client (the era reference refused any skin under 64*32*4
    // bytes). Real clients always ship a skin; anything else normalizes
    // to the same canonical default the NPC spawn path uses.
    if (!entity::Human::isWireSafeSkinSize(cfg_.skin_data.size())) {
        cfg_.skin_id = entity::Human::defaultSkinId();
        cfg_.skin_data = entity::Human::defaultSkinData();
        utils::MainLogger::get().warn(
            cfg_.username + " sent no usable skin in its login packet — using the "
                            "default one (a bad skin blob crashes the 0.15.10 client)");
    }

    // Validate username length and allowed characters.
    if (cfg_.username.size() < 3 || cfg_.username.size() > 16) {
        kick("disconnectionScreen.invalidName");
        return;
    }

    for (char c : cfg_.username) {
        bool ok =
            (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';

        if (!ok) {
            kick("disconnectionScreen.invalidName");
            return;
        }
    }

    std::string lower = cfg_.username;

    // Convert safely to lowercase.
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) {
        return (char)::tolower(c);
    });

    if (lower == "rcon" || lower == "console") {
        kick("disconnectionScreen.invalidName");
        return;
    }

    // Reject connections when the server is full.
    if (srv_ && srv_->playersSnapshotRef().size() >= (size_t)srv_->maxPlayers()) {
        kick("disconnectionScreen.serverFull");
        return;
    }

    // Last plugin gate before the join pipeline: identity is on the player
    // (username, uuid, client id) but the session has NOT reached logged-in
    // state yet — a rejected connection never becomes a connected player.
    {
        auto ev = event::EventManager::get().fire<event::player::PlayerPreLoginEvent>(
            this, cfg_.ip, cfg_.port, cfg_.client_id);
        if (ev.isCancelled()) {
            kick(ev.kickMessage().empty() ? std::string("You were rejected by the server")
                                          : ev.kickMessage());
            return;
        }
    }

    // Continue with whitelist, bans, NBT, and spawning.
    logged_in_.store(true, std::memory_order_relaxed);

    // Check whitelist and bans.
    if (!isWhitelisted()) {
        kick("disconnectionScreen.notAllowed");
        return;
    }

    if (srv_ &&
        (srv_->getNameBans().isBanned(cfg_.username) || srv_->getIPBans().isBanned(cfg_.ip))) {
        kick("You are banned");
        return;
    }

    // Kick duplicate sessions by username or UUID.
    if (srv_) {
        for (auto& other : srv_->playersSnapshotRef()) {
            if (other.get() == this) {
                continue;
            }

            if (!other) {
                continue;
            }

            std::string on = other->getName();

            std::transform(on.begin(), on.end(), on.begin(), [](unsigned char c) {
                return (char)::tolower(c);
            });

            if (on == lower) {
                other->kick("disconnectionScreen.loggedinOtherLocation");
            } else if (other->loggedIn() && !other->config().uuid.empty() &&
                       other->config().uuid == cfg_.uuid) {
                other->kick("disconnectionScreen.loggedinOtherLocation");
            }
        }
    }

    // Load player data from NBT.
    if (srv_) {
        named_tag_ = srv_->getOfflinePlayerData(cfg_.username);

        if (named_tag_) {
            int32_t gm =
                cursestone::nbt::get_int(named_tag_.get(), "playerGameType", srv_->gamemode());

            setGamemode(gm);

            int16_t hp = cursestone::nbt::get_short(named_tag_.get(), "Health", 20);

            int16_t mh = cursestone::nbt::get_short(named_tag_.get(), "MaxHealth", 20);

            setMaxHealth(mh > 0 ? mh : 20);
            setHealth(hp <= 0 ? 20 : hp);

            int16_t hunger = cursestone::nbt::get_short(named_tag_.get(), "Hunger", 20);

            setFoodLevel(hunger, event::player::HungerChangeReason::LOGIN);
            // Restore hunger saturation and exhaustion.
            food_saturation_ = cursestone::nbt::get_float(named_tag_.get(), "FoodSaturation", 5.0f);
            food_exhaustion_ = cursestone::nbt::get_float(named_tag_.get(), "FoodExhaustion", 0.0f);

            // Restore underwater air and the saved XP bar state.
            air_ticks_ = cursestone::nbt::get_short(named_tag_.get(), "Air", (int16_t)300);
            if (air_ticks_ < 0 || air_ticks_ > 300)
                air_ticks_ = 300;
            // legacy-era experience keys (lifetime total + level). That
            // layout has no progress tag, so the bar fill is re-derived
            // from the same cumulative level-cost curve the era reference uses; the
            // break keeps the sum bounded for hostile files. Files without
            // these keys keep the legacy XpLevel/XpP/XpTotal reading.
            int64_t experience = cursestone::nbt::get_long(named_tag_.get(), "Experience", -1);
            int64_t exp_level = cursestone::nbt::get_long(named_tag_.get(), "ExpLevel", -1);
            if (experience >= 0 && exp_level >= 0) {
                xp_level_ = (int)(exp_level > INT32_MAX ? INT32_MAX : exp_level);
                xp_total_ = (int)(experience > INT32_MAX ? INT32_MAX : experience);
                int64_t consumed = 0;
                for (int l = 0; l < xp_level_; ++l) {
                    consumed += Player::xpLevelCost(l);
                    if (consumed > xp_total_)
                        break;
                }
                int cost = Player::xpLevelCost(xp_level_);
                xp_progress_ =
                    cost > 0 ? (float)((double)(xp_total_ - consumed) / (double)cost) : 0.0f;
                if (xp_progress_ < 0.0f || xp_progress_ > 1.0f)
                    xp_progress_ = xp_progress_ < 0.0f ? 0.0f : 1.0f;
            } else {
                xp_level_ = cursestone::nbt::get_int(named_tag_.get(), "XpLevel", 0);
                if (xp_level_ < 0)
                    xp_level_ = 0;
                xp_progress_ = cursestone::nbt::get_float(named_tag_.get(), "XpP", 0.0f);
                if (xp_progress_ < 0.0f || xp_progress_ > 1.0f)
                    xp_progress_ = 0.0f;
                xp_total_ = cursestone::nbt::get_int(named_tag_.get(), "XpTotal", 0);
                if (xp_total_ < 0)
                    xp_total_ = 0;
            }
            // Restore the legacy entity-state tags: burn time, fall
            // distance, and the last client-reported ground state.
            fire_ticks_ = cursestone::nbt::get_short(named_tag_.get(), "Fire", 0);
            if (fire_ticks_ < 0)
                fire_ticks_ = 0;
            fall_distance_ = cursestone::nbt::get_float(named_tag_.get(), "FallDistance", 0.0f);
            if (fall_distance_ < 0.0f)
                fall_distance_ = 0.0f;
            on_ground_fall_check_ =
                cursestone::nbt::get_byte(named_tag_.get(), "OnGround", 1) != 0;
            (void)0;

            // Restore persisted potion effects (no packets yet — the client
            // gets them at first spawn via sendActiveEffects()).
            const cursestone::nbt::Tag* fx_tag = cursestone::nbt::get(named_tag_.get(), "ActiveEffects");
            if (fx_tag && cursestone::nbt::type_of(fx_tag) == cursestone::nbt::TAG_LIST) {
                for (size_t i = 0, n = cursestone::nbt::size(fx_tag); i < n; ++i) {
                    const cursestone::nbt::Tag* entry = cursestone::nbt::at(fx_tag, i);
                    if (!entry || cursestone::nbt::type_of(entry) != cursestone::nbt::TAG_COMPOUND)
                        continue;
                    int8_t id = cursestone::nbt::get_byte(entry, "Id", 0);
                    int8_t amp = cursestone::nbt::get_byte(entry, "Amplifier", 0);
                    int32_t dur = cursestone::nbt::get_int(entry, "Duration", 0);
                    if (id <= 0 || dur <= 0)
                        continue;
                    addEffect(std::make_shared<entity::Effect>(
                        entity::Effect::create((uint8_t)id, dur, amp)));
                }
            }

            // Restore the last position or use the saved spawn. The
            // the legacy layout carries Pos/Rotation lists; the scalar PosX
            // keys stay as the legacy fallback.
            bool pos_restored = false;
            {
                const cursestone::nbt::Tag* pos_tag =
                    cursestone::nbt::get(named_tag_.get(), "Pos");
                if (pos_tag && cursestone::nbt::type_of(pos_tag) == cursestone::nbt::TAG_LIST &&
                    cursestone::nbt::size(pos_tag) >= 3) {
                    pos_.x = listDouble(pos_tag, 0, 0.0);
                    pos_.y = listDouble(pos_tag, 1, 64.0);
                    pos_.z = listDouble(pos_tag, 2, 0.0);
                    const cursestone::nbt::Tag* rot_tag =
                        cursestone::nbt::get(named_tag_.get(), "Rotation");
                    if (rot_tag && cursestone::nbt::type_of(rot_tag) == cursestone::nbt::TAG_LIST &&
                        cursestone::nbt::size(rot_tag) >= 2) {
                        yaw_ = listFloat(rot_tag, 0, 0.0f);
                        pitch_ = listFloat(rot_tag, 1, 0.0f);
                    }
                    pos_restored = true;
                }
            }

            const double sentinel = -99999.999;

            if (!pos_restored) {
                double px = cursestone::nbt::get_double(named_tag_.get(), "PosX",
                                                        sentinel);

                if (px != sentinel) {
                    pos_.x = px;

                    pos_.y = cursestone::nbt::get_double(named_tag_.get(), "PosY", 64.0);

                    pos_.z = cursestone::nbt::get_double(named_tag_.get(), "PosZ", 0.0);

                    yaw_ = cursestone::nbt::get_float(named_tag_.get(), "Yaw", 0.0f);

                    pitch_ = cursestone::nbt::get_float(named_tag_.get(), "Pitch", 0.0f);
                } else {
                    int32_t sx = cursestone::nbt::get_int(named_tag_.get(), "SpawnX", INT32_MIN);

                    int32_t sy = cursestone::nbt::get_int(named_tag_.get(), "SpawnY", INT32_MIN);

                    int32_t sz = cursestone::nbt::get_int(named_tag_.get(), "SpawnZ", INT32_MIN);

                    if (sx != INT32_MIN || sy != INT32_MIN || sz != INT32_MIN) {
                        pos_.x = (double)sx + 0.5;
                        pos_.y = (double)sy;
                        pos_.z = (double)sz + 0.5;
                    }

                    // Use the safe world spawn when no position is saved.
                    if (getWorld()) {
                        pos_ = getServerSpawnSafe();
                    }
                }
            }

            // Restore the personal spawn point.
            {
                int32_t sx = cursestone::nbt::get_int(named_tag_.get(), "SpawnX", INT32_MIN);

                int32_t sy = cursestone::nbt::get_int(named_tag_.get(), "SpawnY", INT32_MIN);

                int32_t sz = cursestone::nbt::get_int(named_tag_.get(), "SpawnZ", INT32_MIN);

                if (sx != INT32_MIN && sy != INT32_MIN && sz != INT32_MIN) {
                    has_spawn_override_ = true;
                    spawn_x_ = sx;
                    spawn_y_ = sy;
                    spawn_z_ = sz;
                }
            }

            // Restore inventory items from NBT.
            const cursestone::nbt::Tag* inv_tag = cursestone::nbt::get(named_tag_.get(), "Inventory");

            if (inv_tag && cursestone::nbt::type_of(inv_tag) == cursestone::nbt::TAG_LIST) {
                int loaded = 0;

                // TrueSlot on any entry marks the legacy layout; legacy
                // CurseStone files never carry that tag.
                bool genisys_layout = false;
                for (size_t i = 0, n = cursestone::nbt::size(inv_tag); i < n; ++i) {
                    const cursestone::nbt::Tag* entry = cursestone::nbt::at(inv_tag, i);
                    if (entry && cursestone::nbt::type_of(entry) == cursestone::nbt::TAG_COMPOUND &&
                        cursestone::nbt::contains(entry, "TrueSlot")) {
                        genisys_layout = true;
                        break;
                    }
                }

                for (size_t i = 0, n = cursestone::nbt::size(inv_tag); i < n; ++i) {
                    const cursestone::nbt::Tag* entry = cursestone::nbt::at(inv_tag, i);

                    if (!entry || cursestone::nbt::type_of(entry) != cursestone::nbt::TAG_COMPOUND) {
                        continue;
                    }

                    int8_t nbt_slot = cursestone::nbt::get_byte(entry, "Slot", -1);

                    item::ItemStack it;

                    if (!item::itemStackFromNbt(entry, it)) {
                        continue;
                    }

                    int dest_slot = -1;

                    if (genisys_layout) {
                        if (nbt_slot >= 9 && nbt_slot <= 44) {
                            // legacy normal-entry range: entry 9+k holds
                            // inventory slot k.
                            dest_slot = nbt_slot - 9;
                        } else if (nbt_slot >= 100 && nbt_slot <= 103) {
                            // Map legacy armor entries to inventory slots.
                            dest_slot = inventory::PlayerInventory::ARMOR_OFFSET + (nbt_slot - 100);
                        }
                        // Hotbar link entries (0-8) repeat items the
                        // normal range already carried; the hotbar is
                        // fixed to slots 0-8 on this server, so the link
                        // itself is redundant here.
                    } else if (nbt_slot >= 0 && nbt_slot < 36) {
                        // Main inventory and hotbar slots.
                        dest_slot = nbt_slot;
                    } else if (nbt_slot >= 100 && nbt_slot <= 103) {
                        // Map legacy armor slots to inventory slots.
                        dest_slot = inventory::PlayerInventory::ARMOR_OFFSET + (nbt_slot - 100);
                    } else if (nbt_slot >= 36 && nbt_slot < 45) {
                        // Support legacy CurseStone inventory slots.
                        dest_slot = nbt_slot;
                    }

                    // Validate the destination inventory slot.
                    if (dest_slot >= 0 && dest_slot < inventory::PLAYER_INV_TOTAL) {
                        // Clamp legacy stacks to the item's own max stack
                        // size. A player file written before the max-stack
                        // fix can carry a count=2 bow — feeding it into the
                        // inventory unclamped would re-seed the illegal
                        // stack that broke held-item rendering and shooting.
                        {
                            const item::Item* def = item::Item::get(it.id);
                            int itemMax = def ? def->maxStackSize() : 64;
                            if (itemMax < 1)
                                itemMax = 1;
                            if (it.count > itemMax)
                                it.count = itemMax;
                        }
                        inv_->setItem(dest_slot, it);
                        ++loaded;
                    }
                }

                utils::MainLogger::get().debug("Loaded inventory for " + cfg_.username + " (" +
                                              std::to_string(loaded) + " items)");
            }

            // Restore the selected hotbar slot.
            int32_t held = cursestone::nbt::get_int(named_tag_.get(), "SelectedItemSlot", -1);

            if (held >= 0 && held <= 8) {
                inv_->setHeldSlot(held);
            }
        }
    }

    // Confirm successful login.
    auto ps = std::make_shared<network::protocol::PlayStatusPacket>();

    ps->status = network::protocol::PlayStatusPacket::LOGIN_SUCCESS;
    sendPacket(ps, true);

    // The 1.1.x client blocks on the resource pack announcement before it
    // accepts any world content; the session stays parked here until the
    // client answers ResourcePackClientResponsePacket (handled in
    // handleResourcePackClientResponse). The exchange walks info ->
    // (DataInfo/ChunkData download legs when the client lacks a pack) ->
    // HAVE_ALL_PACKS -> stack -> COMPLETED -> completeLoginSequence().
    auto rpi = std::make_shared<network::protocol::ResourcePacksInfoPacket>();
    if (srv_) {
        if (auto* rpm = srv_->resourcePackManager()) {
            rpi->mustAccept = rpm->resourcePacksRequired();
            for (const auto& pack : rpm->getResourceStack()) {
                network::protocol::ResourcePacksInfoPacket::Entry e;
                e.packId = pack->packId();
                e.version = pack->version();
                e.sizeBytes = pack->sizeBytes();
                rpi->resourcePackEntries.push_back(std::move(e));
            }
        }
    }
    sendPacket(rpi, true);
    pack_info_sent_ = true;
}

// The second half of the login: everything from StartGame to the first
// chunk batch. Runs once the client acknowledges the (empty) pack stack.
void Player::completeLoginSequence() {
    // Initialize the game session.
    auto sg = std::make_shared<network::protocol::StartGamePacket>();

    if (getWorld()) {
        auto* lvl = getWorld();

        sg->seed = (int32_t)lvl->seed();
        sg->dimension = lvl->dimension();
        sg->generator = 1;
        sg->playerGamemode = cfg_.gamemode;
        sg->worldGamemode = cfg_.gamemode;
        sg->entityUniqueId = static_cast<int64_t>(runtimeId());
        sg->entityRuntimeId = sg->entityUniqueId;

        auto sp = lvl->spawn();

        sg->spawnX = (int32_t)sp.x;
        sg->spawnY = (int32_t)sp.y;
        sg->spawnZ = (int32_t)sp.z;

        sg->x = (float)pos_.x;
        // On the wire the client's OWN entity rides at eye height — the
        // same convention the MovePlayer resets (teleport, respawn,
        // dimension switch) already use. Feeding the StartGame packet the
        // feet Y made the client interpret it as the eye line and spawn
        // every joining player 1.62 blocks INSIDE the terrain they had
        // been standing on (the "buried on join" report).
        sg->y = (float)(pos_.y + kEyeHeight);
        sg->z = (float)pos_.z;

        sg->pitch = pitch_;
        sg->yaw = yaw_;
        sg->levelId = lvl->name();
        sg->worldName = lvl->name();
    }

    sendPacket(sg, true);

    // Synchronize world time.
    if (getWorld()) {
        auto st = std::make_shared<network::protocol::SetTimePacket>();

        st->time = getWorld()->time();

        sendPacket(st, true);
    }

    // Synchronize weather.
    if (getWorld()) {
        getWorld()->sendWeatherTo(this);
    }

    // Send the world spawn position.
    if (getWorld()) {
        auto sp = getWorld()->spawn();

        auto ssp = std::make_shared<network::protocol::SetSpawnPositionPacket>();

        ssp->spawnType = network::protocol::SetSpawnPositionPacket::TYPE_WORLD_SPAWN;
        ssp->x = (int32_t)sp.x;
        ssp->y = (int32_t)sp.y;
        ssp->z = (int32_t)sp.z;

        sendPacket(ssp, true);
    }

    // Synchronize server difficulty.
    if (srv_) {
        auto sd = std::make_shared<network::protocol::SetDifficultyPacket>();

        sd->difficulty = srv_->difficulty();

        sendPacket(sd, true);
    }

    // Synchronize player health.
    {
        auto sh = std::make_shared<network::protocol::SetHealthPacket>();

        sh->health = (int32_t)health();

        sendPacket(sh, true);
    }

    // The 1.1.x client only sends typed commands when the command registry
    // (AvailableCommandsPacket) has been delivered.
    sendCommandData();

    // Login line: name, world and IP:port — the one user-facing join event
    // before the join broadcast fires at first spawn.
    const std::string worldPart =
        getWorld() ? " world \"" + getWorld()->name() + "\"" : "";
    utils::MainLogger::get().info("Player " + cfg_.username + " logged in" + worldPart +
                                  " with IP (" + cfg_.ip + ":" + std::to_string(cfg_.port) + ")");

    // Load chunks around the spawn point.
    sendChunksAroundSpawn();
}

// Drives the resource pack handshake in the era reference order: REFUSED
// ends the session, SEND_PACKS opens one DataInfo leg per requested uuid,
// HAVE_ALL_PACKS gets the stack, COMPLETED releases the play sequence.
void Player::handleResourcePackClientResponse(
    network::protocol::ResourcePackClientResponsePacket& pk) {
    using RPR = network::protocol::ResourcePackClientResponsePacket;
    if (!pack_info_sent_)
        return;
    auto* rpm = srv_ ? srv_->resourcePackManager() : nullptr;
    switch (pk.status) {
    case RPR::STATUS_SEND_PACKS: {
        if (pack_data_sent_ || !rpm)
            break;
        pack_data_sent_ = true;
        for (const auto& uuid : pk.packEntries) {
            auto pack = rpm->getPackById(uuid);
            if (!pack) {
                // The client asked for a pack the server cannot serve.
                kick("disconnectionScreen.unavailableResourcePack");
                return;
            }
            auto di = std::make_shared<network::protocol::ResourcePackDataInfoPacket>();
            di->packId = pack->packId();
            di->maxChunkSize = (uint32_t)resourcepacks::ResourcePack::STREAM_CHUNK_BYTES;
            di->chunkCount = pack->chunkCount();
            di->compressedPackSize = (uint64_t)pack->sizeBytes();
            di->sha256 = pack->sha256();
            sendPacket(di, true);
        }
        break;
    }
    case RPR::STATUS_HAVE_ALL_PACKS: {
        if (pack_stack_sent_)
            break;
        pack_stack_sent_ = true;
        auto stack = std::make_shared<network::protocol::ResourcePackStackPacket>();
        // The stack stays non-forcing: a forced stack makes the client
        // drop its own locally selected packs, an effect the info leg
        // already covers.
        stack->mustAccept = false;
        if (rpm) {
            for (const auto& pack : rpm->getResourceStack()) {
                network::protocol::ResourcePackStackPacket::Entry e;
                e.packId = pack->packId();
                e.version = pack->version();
                stack->resourcePackStack.push_back(std::move(e));
            }
        }
        sendPacket(stack, true);
        break;
    }
    case RPR::STATUS_COMPLETED:
        if (pack_stack_sent_)
            completeLoginSequence();
        break;
    case RPR::STATUS_REFUSED:
        kick("disconnectionScreen.refusedResourcePack");
        break;
    default:
        break;
    }
}

// Answers one slice of the pack download stream; the client keeps asking
// until its reassembled copy matches the digest the DataInfo leg
// announced.
void Player::handleResourcePackChunkRequest(
    network::protocol::ResourcePackChunkRequestPacket& pk) {
    if (!pack_info_sent_)
        return;
    auto* rpm = srv_ ? srv_->resourcePackManager() : nullptr;
    auto pack = rpm ? rpm->getPackById(pk.packId) : nullptr;
    if (!pack || pk.chunkIndex >= pack->chunkCount()) {
        kick("disconnectionScreen.resourcePack");
        return;
    }

    const int64_t offset =
        (int64_t)pk.chunkIndex * (int64_t)resourcepacks::ResourcePack::STREAM_CHUNK_BYTES;
    auto cd = std::make_shared<network::protocol::ResourcePackChunkDataPacket>();
    cd->packId = pack->packId();
    cd->chunkIndex = pk.chunkIndex;
    cd->progress = offset;
    cd->data = pack->readChunk(offset, resourcepacks::ResourcePack::STREAM_CHUNK_BYTES);
    sendPacket(cd, true);
}

// Walks a JSON document and appends every scalar value to @p out. The
// 1.1.x client serializes CommandStepPacket input as a JSON array of the
// typed arguments (["survival"]) or as an object keyed by template
// argument name ({"mode":"survival"}); both shapes arrive on this walk.
// Strings honor the standard JSON escapes, number and boolean literals
// ride their raw text, null and nested containers contribute nothing —
// only the top-level document's own members are arguments. Input that is
// not a JSON document (empty string, bare text) collects nothing, like
// the era reference's decode, which iterates nothing on a failed parse.
static void collectJsonArgumentValues(const std::string& json,
                                      std::vector<std::string>& out) {
    auto skipWs = [&json](size_t& i) {
        while (i < json.size() &&
               (json[i] == ' ' || json[i] == '\t' || json[i] == '\r' || json[i] == '\n'))
            ++i;
    };
    // Advances past one quoted string (opening quote already at @p i);
    // escape sequences are skipped two bytes at a time.
    auto skipString = [&json](size_t& i) {
        ++i;
        while (i < json.size() && json[i] != '"') {
            if (json[i] == '\\' && i + 1 < json.size())
                i += 2;
            else
                ++i;
        }
        if (i < json.size())
            ++i;
    };
    // Walks one JSON value. @p depth counts open containers, so a scalar
    // only becomes an argument when it sits directly inside the top-level
    // document (depth 1): members of nested containers are structure, not
    // typed arguments.
    int depth = 0;
    std::function<void(size_t&)> walk = [&](size_t& i) {
        skipWs(i);
        if (i >= json.size())
            return;
        const char c = json[i];
        if (c == '[' || c == '{') {
            const char close = c == '[' ? ']' : '}';
            ++i;
            ++depth;
            skipWs(i);
            while (i < json.size() && json[i] != close) {
                if (c == '{') {
                    // Object member: only the value matters, the key name
                    // (a quoted string) is skipped before the colon.
                    if (json[i] != '"') {
                        --depth;
                        return; // Malformed: stop rather than guess.
                    }
                    skipString(i);
                    skipWs(i);
                    if (i >= json.size() || json[i] != ':') {
                        --depth;
                        return;
                    }
                    ++i;
                    skipWs(i);
                }
                walk(i);
                skipWs(i);
                if (i < json.size() && json[i] == ',') {
                    ++i;
                    skipWs(i);
                }
            }
            --depth;
            if (i < json.size())
                ++i; // Consume the closing bracket.
        } else if (c == '"') {
            ++i;
            std::string s;
            while (i < json.size() && json[i] != '"') {
                if (json[i] == '\\' && i + 1 < json.size()) {
                    ++i;
                    switch (json[i]) {
                    case 'n':
                        s += '\n';
                        break;
                    case 't':
                        s += '\t';
                        break;
                    case 'r':
                        s += '\r';
                        break;
                    default:
                        s += json[i];
                        break;
                    }
                    ++i;
                } else {
                    s += json[i++];
                }
            }
            if (i < json.size())
                ++i; // Consume the closing quote.
            if (depth == 1)
                out.push_back(std::move(s));
        } else {
            const size_t start = i;
            while (i < json.size() && json[i] != ',' && json[i] != ']' && json[i] != '}' &&
                   json[i] != ' ' && json[i] != '\t' && json[i] != '\r' && json[i] != '\n')
                ++i;
            if (depth == 1 && i > start) {
                std::string lit = json.substr(start, i - start);
                if (lit != "null")
                    out.push_back(std::move(lit));
            }
        }
    };
    size_t i = 0;
    skipWs(i);
    if (i >= json.size() || (json[i] != '[' && json[i] != '{'))
        return;
    walk(i);
}

// Executes a command typed on a 1.1.x client. The client routes typed
// commands here once the AvailableCommandsPacket registry is delivered:
// command carries the command word and inputJson the typed arguments, so
// every scalar the JSON walk collects is appended in document order and
// the dispatch receives the full line regardless of the template the
// client used to collect it.
void Player::handleCommandStep(network::protocol::CommandStepPacket& pk) {
    if (!srv_ || !srv_->getCommandMap())
        return;
    std::vector<std::string> args;
    collectJsonArgumentValues(pk.inputJson, args);
    std::string line = pk.command;
    for (const auto& a : args)
        line += " " + a;
    if (line.empty())
        return;
    srv_->getCommandMap()->dispatch(this, line);
}

// Relays a client-triggered sound event to nearby players; every client
// plays its own sounds locally, so the sender is excluded.
void Player::relaySoundEvent(network::protocol::LevelSoundEventPacket& pk) {
    if (!srv_)
        return;
    std::vector<uint8_t> body;
    pk.writePacket(body);
    if (body.empty())
        return;
    for (auto& other : srv_->playersSnapshotRef()) {
        if (!other || other.get() == this)
            continue;
        if (other->isPendingRemoval() || !other->spawned())
            continue;
        if (other->getWorld() != getWorld())
            continue;
        const math::Vector3 otherPos = other->getNextPosition();
        const double dx = otherPos.x - pos_.x;
        const double dz = otherPos.z - pos_.z;
        if (dx * dx + dz * dz > 32.0 * 32.0)
            continue;
        other->sendEncodedBody(body, pk.pid(), false);
    }
}

// Builds and sends the 1.1.x command registry JSON: one object keyed by
// command name, each carrying a single "versions" entry with a rawtext
// argument overload. Permission enforcement stays server-side on dispatch.
void Player::sendCommandData() {
    if (!srv_ || !srv_->getCommandMap())
        return;
    const auto commands = srv_->getCommandMap()->allCommands();
    if (commands.empty())
        return;
    auto escapeJson = [](const std::string& in) {
        std::string out;
        out.reserve(in.size() + 8);
        for (char c : in) {
            switch (c) {
            case '"':
                out += "\\\"";
                break;
            case '\\':
                out += "\\\\";
                break;
            case '\n':
                out += "\\n";
                break;
            case '\r':
                out += "\\r";
                break;
            case '\t':
                out += "\\t";
                break;
            default:
                if ((unsigned char)c < 0x20)
                    out += ' ';
                else
                    out += c;
                break;
            }
        }
        return out;
    };
    std::string json = "{";
    bool first = true;
    for (const Command* cmd : commands) {
        if (!cmd)
            continue;
        if (!first)
            json += ',';
        first = false;
        std::string aliasList = "[";
        for (const auto& alias : srv_->getCommandMap()->aliasesOf(cmd->name())) {
            if (aliasList.size() > 1)
                aliasList += ',';
            aliasList += '"' + escapeJson(alias) + '"';
        }
        aliasList += ']';
        json += '"' + escapeJson(cmd->name()) + "\":{\"versions\":[{\"aliases\":" + aliasList +
                ",\"description\":\"" +
                escapeJson(cmd->description()) +
                "\",\"overloads\":{\"default\":{\"input\":{\"parameters\":["
                "{\"name\":\"args\",\"type\":\"rawtext\",\"optional\":true}]},"
                "\"output\":{}}},\"permission\":\"any\"}]}";
    }
    json += '}';
    auto pk = std::make_shared<network::protocol::AvailableCommandsPacket>();
    pk->commands = std::move(json);
    sendPacket(pk, true);
}

void Player::doFirstSpawn() {
    if (spawned_.exchange(true)) {
        return;
    }

    start_time_ms_ = (uint64_t)std::chrono::duration_cast<std::chrono::milliseconds>(
                         std::chrono::system_clock::now().time_since_epoch())
                         .count();

    last_activity_ms_ = start_time_ms_;

    // Terrain fit check before any spawn packet uses the position: a
    // saved spot the regenerated terrain no longer fits would otherwise
    // pin the client into blocks. The spawn chunk is resident by now
    // (the threshold gate above fired on streamed chunks), so this never
    // generates and never blocks.
    settleJoinPosition();

    // Configure adventure settings and permissions (1.1.x bit layout).
    // The auto-jump bit is part of the same word: the 1.1.x client only
    // steps up single blocks when the server advertises it.
    {
        using AS = network::protocol::AdventureSettingsPacket;
        auto as = std::make_shared<network::protocol::AdventureSettingsPacket>();

        uint32_t flags = 0;

        if (cfg_.gamemode == 2 || cfg_.gamemode == 3) {
            flags |= AS::FLAG_WORLD_IMMUTABLE;
        }

        flags |= AS::FLAG_AUTO_JUMP;
        flags |= AS::FLAG_NO_PVP;
        flags |= AS::FLAG_NO_PVM;
        flags |= AS::FLAG_NO_MVP;

        if (cfg_.gamemode == 1 || cfg_.gamemode == 3) {
            flags |= AS::FLAG_ALLOW_FLIGHT;
        }

        if (cfg_.gamemode == 3) {
            flags |= AS::FLAG_NO_CLIP;
        }

        as->flags = flags;
        as->userPermission = isOp() ? AS::PERMISSION_OPERATOR : AS::PERMISSION_NORMAL;

        sendPacket(as);
    }

    // Send available crafting recipes.
    if (srv_) {
        auto cd = std::make_shared<network::protocol::CraftingDataPacket>();

        if (auto* mgr = srv_->craftingManager()) {
            cd->addAllRecipes(*mgr);

            // Recipe sync is protocol machinery, not console material: the
            // count rides DEBUG (the functional send below is untouched).
            utils::MainLogger::get().debug("Sent " + std::to_string(mgr->size()) + " recipes to " +
                                           cfg_.username);
        }

        sendPacket(cd);
    }

    // Time re-anchor in the spawn batch. The login-time SetTime (sent
    // right after StartGame, reference login order) reaches the client
    // BEFORE its world exists, and the real 0.15.10 client does not bind
    // its clock to it — every join then started from the client's day
    // default and the reported "leave at night, rejoin, it is day again".
    // doFirstSpawn is the moment the world is actually live client-side,
    // so this is where the clock gets pinned to server truth.
    if (getWorld()) {
        auto st = std::make_shared<network::protocol::SetTimePacket>();
        st->time = getWorld()->time();
        sendPacket(st);
    }

    // Notify the client that the player spawned.
    {
        auto ps = std::make_shared<network::protocol::PlayStatusPacket>();

        ps->status = network::protocol::PlayStatusPacket::PLAYER_SPAWN;

        sendPacket(ps);
    }

    // Final position reset — the exact packet the respawn and dimension
    // flows use. The StartGame Y carries the eye line now, but this reset
    // is the packet that actually pins the client to the server position
    // the moment the world is live, immune to whatever spawn adjustment
    // the client applies to its own Y while the loading screen runs.
    // Without it the join flow was the ONLY player-positioning flow that
    // ended without a reset, and it was the only one that landed buried.
    {
        auto mp = std::make_shared<network::protocol::MovePlayerPacket>();
        mp->eid = runtimeId();
        mp->x = (float)pos_.x;
        mp->y = (float)(pos_.y + kEyeHeight);
        mp->z = (float)pos_.z;
        mp->yaw = yaw_;
        mp->bodyYaw = yaw_;
        mp->pitch = pitch_;
        mp->mode = network::protocol::MovePlayerPacket::MODE_RESET;
        mp->onGround = onGround();
        sendPacket(mp);
    }

    sendCreativeInventory();
    sendAllAttributes();
    // Reference parity: after login the client receives its own complete
    // metadata (the reference login sendData($this)) — the leash-holder
    // clear rides the same set. The flag word binds the BREATHING bit at
    // spawn: the 1.1.x client draws the oxygen bar while that bit sits at
    // 0, so a self client that never learns the word renders bubbles until
    // the first pose change resyncs it. The real runtime id is the packet
    // the client applies; the eid 0 alias rides along for clients that
    // special-case it.
    sendPacket(buildFullEntityData(runtimeId()));
    sendPacket(buildFullEntityData(0));
    // Re-sync effects restored from the .dat so the client shows them.
    sendActiveEffects();
    sendInventory();

    // Send player-list entries for online players.
    if (srv_) {
        auto plp = std::make_shared<network::protocol::PlayerListPacket>();

        plp->type = network::protocol::PlayerListPacket::TYPE_ADD;

        for (auto& other : srv_->playersSnapshotRef()) {
            if (!other) {
                continue;
            }

            if (other.get() != this && !other->spawned()) {
                continue;
            }

            network::protocol::PlayerListPacket::Entry e;

            parseUuidBytes(other->config().uuid, e.uuid);

            e.eid = other->runtimeId();
            e.name = other->getNameTag();
            e.skinId = other->skinId();
            e.skinData = other->skinData();

            plp->entries.push_back(std::move(e));
        }

        sendPacket(plp);
    }

    // Spawn other online players for this client.
    if (srv_) {
        for (auto& other : srv_->playersSnapshotRef()) {
            if (other.get() == this) {
                continue;
            }

            if (!other || !other->spawned()) {
                continue;
            }

            if (other->getWorld() != getWorld()) {
                continue;
            }

            auto ap = std::make_shared<network::protocol::AddPlayerPacket>();

            parseUuidBytes(other->config().uuid, ap->uuid);

            ap->username = other->getNameTag();
            ap->eid = other->runtimeId();

            ap->x = (float)other->position().x;
            ap->y = (float)other->position().y;
            ap->z = (float)other->position().z;

            ap->yaw = other->yaw();
            ap->headYaw = other->yaw();
            ap->pitch = other->pitch();

            // Carry the other player's held item so this client renders it
            // from the first spawn packet.
            if (auto oinv = other->getInventory()) {
                auto oheld = oinv->getHeldItem();
                ap->itemId = (int16_t)oheld.id;
                ap->itemCount = oheld.count;
                ap->itemDamage = (int16_t)oheld.meta;
                ap->itemNbt = oheld.nbt;
            }

            sendPacket(ap);

            // Full spawn metadata from the other player (flags, air,
            // nametag, leash, tint, sleep) — the reference spawn packet
            // carries the complete dataProperties.
            other->sendFullEntityData(this);
        }
    }

    announceSelfToOthers();

    // Mobs of the chunks that streamed BEFORE the spawn completed: the
    // per-chunk stream path skips the mob send while the client is still
    // loading (sendMobsInChunk gates on spawned()) and those chunks never
    // re-stream, so mobs registered before the join — eggs, plugins, the
    // previous session — stay invisible in the innermost view ring. Send
    // their mobs now that the world is live client-side; the per-viewer
    // dedup makes the call free for chunks whose mobs already arrived.
    // The used-chunk set is snapshotted under the lock and processed
    // without it: sendMobsInChunk takes the mob lock and re-enters
    // chunks_mtx_ in rememberMob (same lock order as the stream path).
    if (getWorld()) {
        std::vector<std::pair<int32_t, int32_t>> streamed;
        {
            std::lock_guard<std::mutex> lk(chunks_mtx_);
            streamed.reserve(used_chunks_.size());
            for (int64_t h : used_chunks_) {
                streamed.emplace_back((int32_t)(h >> 32),
                                      (int32_t)(h & 0xFFFFFFFFLL));
            }
        }
        for (const auto& [scx, scz] : streamed) {
            getWorld()->sendMobsInChunk(scx, scz, this);
            // Dropped items of the pre-spawn chunks (drops from other
            // players, mob loot, previous sessions) — same reason as the
            // mob pass, no dedup needed (client putEntity replaces).
            getWorld()->sendDroppedItemsInChunk(scx, scz, this);
        }
    }

    // Arm the post-spawn tile resync (fires one tick later, from the
    // stream loop). Same story as the mob pass above, one layer deeper:
    // the chest tiles of the chunks that streamed while the loading
    // screen was up reached a client that cannot bind block actors yet,
    // and those chunks never re-stream in a normal 0.15 session — the
    // spawn acknowledgment this side once waited for does not exist in
    // the 0.15.10 protocol, so nothing would ever re-send them and the
    // chests rendered invisible. One tick of delay keeps the tile NBT
    // behind PLAYER_SPAWN on the wire: the resync rides the chunk
    // channel, the spawn status the login channel, and cross-channel
    // order is not guaranteed.
    tile_resync_pending_ = true;

    // Broadcast the join event message.
    if (srv_) {
        const std::string english = cfg_.username + " joined the game";
        auto ev = event::EventManager::get().fire<event::player::PlayerJoinEvent>(this, english);

        if (!ev.isCancelled() && !ev.message.empty()) {
            // Unchanged default: the client renders multiplayer.player.joined
            // in its own language. A listener that rewrote the message keeps
            // the raw-text path.
            if (ev.message == english)
                srv_->broadcastTranslation("multiplayer.player.joined", {cfg_.username}, english,
                                           TC::YELLOW);
            else
                srv_->broadcastMessage(ev.message);
        }
    }

    utils::MainLogger::get().info("First spawn for " + cfg_.username);
}

// Lifts a join position the terrain no longer fits. A saved spot whose
// feet or head cell is solid (terrain regenerated differently across
// versions, blocks placed over the logout spot) would leave the player
// pinned inside blocks once the position reset pins the client to the
// server coordinates. The walk goes straight up looking for the classic
// landing shape — solid floor, two free cells — and keeps the position
// untouched when the current one already fits, when the chunk is not
// resident (defensive; doFirstSpawn guarantees it is) or when nothing
// above fits before the world height ends.
void Player::settleJoinPosition() {
    auto* lvl = getWorld();
    if (!lvl)
        return;
    const int bx = (int)std::floor(pos_.x);
    const int bz = (int)std::floor(pos_.z);
    const int lx = bx & 15, lz = bz & 15;
    int feetY = (int)std::floor(pos_.y);
    if (feetY < 0 || feetY > 255)
        return;
    mcp_chunk_t* c = lvl->chunks().getChunkIfLoaded(bx >> 4, bz >> 4);
    if (!c)
        return;

    auto solidAt = [&](int y) {
        if (y < 0 || y > 255)
            return false;
        uint8_t id = mcp_chunk_get_block_id(c, lx, y, lz);
        return id != 0 && block::Block::get(id)->isSolid();
    };

    if (!solidAt(feetY) && !solidAt(feetY + 1))
        return; // The saved position still fits — nothing to do.

    for (int y = std::max(feetY, 1); y < 255; ++y) {
        if (solidAt(y) || solidAt(y + 1))
            continue;
        if (!solidAt(y - 1))
            continue; // Two free cells, but nothing to stand on yet.
        pos_.y = (double)y;
        if (srv_ && srv_->debugMode()) {
            utils::MainLogger::get().info(
                "[SPAWN] " + cfg_.username + " join position lifted to " +
                std::to_string(bx) + "," + std::to_string(y) + "," + std::to_string(bz));
        }
        return;
    }
}

// Manage player visibility and spawn packets.
void Player::announceSelfToOthers() {
    if (!srv_) {
        return;
    }

    auto plp_add = std::make_shared<network::protocol::PlayerListPacket>();

    plp_add->type = network::protocol::PlayerListPacket::TYPE_ADD;

    {
        network::protocol::PlayerListPacket::Entry e;

        parseUuidBytes(cfg_.uuid, e.uuid);

        e.eid = runtimeId();
        e.name = getNameTag();
        e.skinId = skinId();
        e.skinData = skinData();

        plp_add->entries.push_back(std::move(e));
    }

    auto ap_self = std::make_shared<network::protocol::AddPlayerPacket>();

    parseUuidBytes(cfg_.uuid, ap_self->uuid);

    ap_self->username = getNameTag();
    ap_self->eid = runtimeId();

    ap_self->x = (float)pos_.x;
    ap_self->y = (float)pos_.y;
    ap_self->z = (float)pos_.z;

    ap_self->yaw = yaw_;
    ap_self->headYaw = yaw_;
    ap_self->pitch = pitch_;

    // Carry the held item so existing players render it on first view.
    if (inv_) {
        auto held = inv_->getHeldItem();
        ap_self->itemId = (int16_t)held.id;
        ap_self->itemCount = held.count;
        ap_self->itemDamage = (int16_t)held.meta;
        ap_self->itemNbt = held.nbt;
    }

    for (auto& other : srv_->playersSnapshotRef()) {
        if (!other || other.get() == this) {
            continue;
        }

        if (other->isPendingRemoval()) {
            continue;
        }

        if (!other->spawned()) {
            continue;
        }

        other->sendPacket(plp_add);

        if (other->getWorld() != getWorld()) {
            continue;
        }

        other->sendPacket(ap_self);

        // Existing players also get the full metadata, exactly like the
        // reference spawn packet carries the complete dataProperties.
        sendFullEntityData(other.get());
    }
}

// Composes the complete wire metadata for a player body: the pose flag
// word (nametag-show bits 14/15 included — a named body must carry them,
// or the 1.1.x client hides the tag), the air counter, the nametag string,
// the leash holder and the potion tint (the zero color of an empty effect
// list clears a lingering swirl, the reference recalculateEffectColor
// write). Every player SetEntityDataPacket travels as this complete set,
// so a partial broadcast can never drop a sibling key.
std::shared_ptr<network::protocol::SetEntityDataPacket>
Player::buildFullEntityData(int64_t eid) const {
    using Set = network::protocol::SetEntityDataPacket;

    auto pk = std::make_shared<Set>();
    pk->eid = eid;

    const int64_t nametagBits =
        getNameTag().empty() ? 0 : ((int64_t)1 << 14 | (int64_t)1 << 15);
    pk->entries.push_back(makePoseFlagEntry(sneaking_, sprinting_, bow_pose_active_,
                                            isOnFire(), invisible_, breathing_, nametagBits));

    Set::Entry air;
    air.index = Set::PROP_AIR;
    air.type = Set::TYPE_SHORT;
    air.ival = air_ticks_;
    pk->entries.push_back(air);

    Set::Entry nametag;
    nametag.index = Set::PROP_NAMETAG;
    nametag.type = Set::TYPE_STRING;
    nametag.sval = getNameTag();
    pk->entries.push_back(nametag);

    Set::Entry leadHolder;
    leadHolder.index = Set::PROP_LEAD_HOLDER;
    leadHolder.type = Set::TYPE_LONG;
    leadHolder.ival = -1;
    pk->entries.push_back(leadHolder);

    Set::Entry col;
    col.index = Set::PROP_POTION_COLOR;
    col.type = Set::TYPE_INT;
    col.ival = (int32_t)blendedEffectColor();
    pk->entries.push_back(col);

    Set::Entry amb;
    amb.index = Set::PROP_POTION_AMBIENT;
    amb.type = Set::TYPE_BYTE;
    amb.ival = 0;
    pk->entries.push_back(amb);

    return pk;
}

// Sends the complete spawn metadata for this player to one viewer: the
// shared baseline plus the sleeping state (bed position key 29 and the
// sleep flag byte key 27) when the body is in a bed. Mirrors the reference
// spawn dataProperties, so a viewer that spawns an already-affected player
// renders it exactly like players that were present when the state changed.
void Player::sendFullEntityData(Player* viewer) {
    if (!viewer || viewer == this)
        return;

    auto pose = buildFullEntityData(runtimeId());

    if (sleeping_) {
        network::protocol::SetEntityDataPacket::Entry bedPos;
        bedPos.index = network::protocol::SetEntityDataPacket::PROP_PLAYER_BED_POSITION;
        bedPos.type = network::protocol::SetEntityDataPacket::TYPE_POS;
        bedPos.px = sleep_x_;
        bedPos.py = sleep_y_;
        bedPos.pz = sleep_z_;
        pose->entries.push_back(bedPos);

        network::protocol::SetEntityDataPacket::Entry flags;
        flags.index = network::protocol::SetEntityDataPacket::PROP_PLAYER_FLAGS;
        flags.type = network::protocol::SetEntityDataPacket::TYPE_BYTE;
        flags.ival = network::protocol::SetEntityDataPacket::PLAYER_FLAG_SLEEP;
        pose->entries.push_back(flags);
    }

    viewer->sendPacket(pose);
}

void Player::announceTo(Player* viewer) {
    if (!viewer || viewer == this) {
        return;
    }

    if (!viewer->spawned()) {
        return;
    }

    auto plp = std::make_shared<network::protocol::PlayerListPacket>();

    plp->type = network::protocol::PlayerListPacket::TYPE_ADD;

    {
        network::protocol::PlayerListPacket::Entry e;

        parseUuidBytes(cfg_.uuid, e.uuid);

        e.eid = runtimeId();
        e.name = getName();
        e.skinId = skinId();
        e.skinData = skinData();

        plp->entries.push_back(std::move(e));
    }

    viewer->sendPacket(plp);

    auto ap = std::make_shared<network::protocol::AddPlayerPacket>();

    parseUuidBytes(cfg_.uuid, ap->uuid);

    ap->username = getNameTag();
    ap->eid = runtimeId();

    ap->x = (float)pos_.x;
    ap->y = (float)pos_.y;
    ap->z = (float)pos_.z;

    ap->yaw = yaw_;
    ap->headYaw = yaw_;
    ap->pitch = pitch_;

    // Carry the held item so the viewer renders it on first sight.
    if (inv_) {
        auto held = inv_->getHeldItem();
        ap->itemId = (int16_t)held.id;
        ap->itemCount = held.count;
        ap->itemDamage = (int16_t)held.meta;
        ap->itemNbt = held.nbt;
    }

    viewer->sendPacket(ap);

    // Send the player's complete spawn metadata (flags, air, tint, sleep).
    sendFullEntityData(viewer);
}

// Respawn a dead player.
void Player::respawn() {
    if (!isDead()) {
        return;
    }

    // A saved bed spawn only survives while the bed still exists: the
    // stored point is the bed head, so anything that is not a bed block
    // there (broken, replaced) falls back to the world spawn.
    if (has_spawn_override_) {
        if ((srv_ && !srv_->bedSpawnEnabled()) ||
            !getWorld() ||
            getWorld()->getBlockId(spawn_x_, spawn_y_, spawn_z_) != block::BED_BLOCK) {
            resetSpawnToDefault();
        }
    }

    math::Vector3 sp = getSpawn();

    auto ev =
        event::EventManager::get().fire<event::player::PlayerRespawnEvent>(this, sp.x, sp.y, sp.z);

    entity::Living::setHealth((float)maxHealth());

    if (getWorld()) {
        math::Vector3 safe = getServerSpawnSafe();

        ev.respawnX = safe.x;
        ev.respawnY = safe.y;
        ev.respawnZ = safe.z;
    }

    setFoodLevel(20, event::player::HungerChangeReason::RESPAWN);
    food_saturation_ = 5.0f;
    food_exhaustion_ = 0.0f;
    last_eat_ms_ = 0;

    pos_.x = ev.respawnX;
    pos_.y = ev.respawnY;
    pos_.z = ev.respawnZ;

    // Reset state for the new life.
    air_ticks_ = 300;
    fall_distance_ = 0.0f;
    extinguishFire(); // Drop any residual burn and its overlay flag.
    was_in_lava_ = false;
    starve_ticks_ = 0;

    sneaking_ = false;
    sprinting_ = false;

    // Defensive pose reset for the new life (a draw in progress when the
    // previous life ended must not leak into this one).
    bow_start_action_ = -1;
    if (bow_pose_active_)
        broadcastBowPose(false);

    if (spawned_.load(std::memory_order_relaxed)) {
        spawn_ack_done_.store(false, std::memory_order_relaxed);

        auto rp = std::make_shared<network::protocol::RespawnPacket>();

        rp->x = (float)pos_.x;
        rp->y = (float)pos_.y;
        rp->z = (float)pos_.z;

        sendPacket(rp);

        auto sh = std::make_shared<network::protocol::SetHealthPacket>();

        sh->health = (int32_t)health();

        sendPacket(sh);

        sendAllAttributes();

        // Reference respawn parity: the reference respawn() resends the
        // complete dataProperties to the player itself after the state
        // reset (the viewers receive theirs through announceSelfToOthers()
        // below), so the flag word keeps the BREATHING and nametag-show
        // bits bound on the new life.
        sendPacket(buildFullEntityData(runtimeId()));
        sendPacket(buildFullEntityData(0));

        // Authoritative inventory resync: the client clears its local
        // inventory on death, so keep-inventory runs need the push to
        // see their items again (and drop deaths confirm the empty state).
        sendInventory();

        auto mp = std::make_shared<network::protocol::MovePlayerPacket>();

        mp->eid = runtimeId();

        mp->x = (float)pos_.x;
        mp->y = (float)(pos_.y + kEyeHeight);
        mp->z = (float)pos_.z;

        mp->yaw = yaw_;
        mp->bodyYaw = yaw_;
        mp->pitch = pitch_;

        mp->mode = network::protocol::MovePlayerPacket::MODE_RESET;

        sendPacket(mp);

        announceSelfToOthers();

        if (srv_) {
            for (auto& other : srv_->playersSnapshotRef()) {
                if (!other || other.get() == this) {
                    continue;
                }

                if (other->isPendingRemoval()) {
                    continue;
                }

                if (!other->spawned()) {
                    continue;
                }

                if (other->isDead()) {
                    continue;
                }

                other->announceTo(this);
            }
        }

        auto ps = std::make_shared<network::protocol::PlayStatusPacket>();

        ps->status = network::protocol::PlayStatusPacket::PLAYER_SPAWN;

        sendPacket(ps);
    }

    if (srv_ && srv_->debugMode()) {
        utils::MainLogger::get().info(
            "[RESPAWN] " + cfg_.username + " respawned at " + std::to_string((int)pos_.x) + "," +
            std::to_string((int)pos_.y) + "," + std::to_string((int)pos_.z));
    }
}

// Handle player death.
void Player::onDeath() {
    // Vanilla closes the open container on death (the container GUI dies
    // with the player). Without this the chest/furnace tile keeps its
    // viewer registered: the lid would stay up for the other viewers and
    // the NEXT open of that chest would skip its lid-open event (the
    // viewer count never reached 0), so the chest would animate only
    // once and then go silent again. Fires InventoryCloseEvent like
    // every other teardown path.
    closeOpenChest();

    // Vanilla clears potion effects on death (before the death flow so
    // the removal packets reach a still-connected client).
    removeAllEffects();

    // Client-translatable death message. The 0.15.10 client carries the
    // whole vanilla language table, so instead of a hardcoded English
    // "<name> died" the server broadcasts the death.attack.<cause> key with
    // the victim as %1$s and, when the death carries one, the killer as
    // %2$s — every client renders it in its own language. The key comes
    // from the last-damage stamp (set by the killing hit); a stamp outside
    // the fight window (e.g. /kill via setHealth(0)) degrades to the
    // vanilla generic text, and a fresh killer upgrades environmental
    // deaths to their ".player" variant ("... while trying to escape X").
    // The event's `message` stays the plain-English line for the console
    // mirror and plugin listeners: a listener that rewrites it broadcasts
    // its raw text instead, exactly like before.
    const uint64_t nowTick = srv_ ? srv_->getCurrentTick() : 0;
    constexpr uint64_t kFightWindowTicks = 100; // 5 s at 20 TPS.
    const bool freshCause = last_damage_tick_ != 0 &&
                            nowTick - last_damage_tick_ <= kFightWindowTicks;
    const bool freshKiller = !last_attacker_name_.empty() && last_attacker_tick_ != 0 &&
                             nowTick - last_attacker_tick_ <= kFightWindowTicks;
    const event::entity::DamageCause cause =
        freshCause ? last_damage_cause_ : event::entity::DamageCause::CUSTOM;
    // Table index guard (cannot trigger — the enum ends at MAGIC): clamp to
    // the generic row instead of skipping the death flow.
    const size_t causeIdx =
        (size_t)cause <= (size_t)event::entity::DamageCause::MAGIC
            ? (size_t)cause
            : (size_t)event::entity::DamageCause::CUSTOM;
    static_assert((size_t)event::entity::DamageCause::MAGIC == 12,
                  "kDeathKeys/kDeathEnglish/kHasEscapeVariant mirror DamageCause");

    static constexpr const char* kDeathKeys[] = {
        "generic",    // CUSTOM — vanilla fallback (incl. /kill).
        "generic",    // ENTITY_ATTACK — resolved to player/mob by the killer.
        "inWall",     // CONTACT (suffocation).
        "fall",       // FALL.
        "lava",       // LAVA.
        "inFire",     // FIRE (fire block contact).
        "onFire",     // FIRE_TICK (burning).
        "drown",      // DROWNING.
        "cactus",     // CACTUS.
        "starve",     // STARVATION.
        "outOfWorld", // VOID.
        "arrow",      // PROJECTILE.
        "magic",      // MAGIC.
    };
    static constexpr const char* kDeathEnglish[] = {
        "died",                    // CUSTOM.
        "died",                    // ENTITY_ATTACK (killer-specific wording below).
        "suffocated in a wall",    // CONTACT.
        "hit the ground too hard", // FALL.
        "tried to swim in lava",   // LAVA.
        "went up in flames",       // FIRE.
        "burned to death",         // FIRE_TICK.
        "drowned",                 // DROWNING.
        "was pricked to death",    // CACTUS.
        "starved to death",        // STARVATION.
        "fell out of the world",   // VOID.
        "was shot",                // PROJECTILE.
        "died by magic",           // MAGIC.
    };
    static constexpr bool kHasEscapeVariant[] = {false, false, false, false, true,  true,
                                                 true,  true,  true,  false, false, false,
                                                 false}; // LAVA, FIRE, FIRE_TICK,
                                                         // DROWNING, CACTUS only.

    std::string key = std::string("death.attack.") + kDeathKeys[causeIdx];
    std::string english = std::string(cfg_.username) + " " + kDeathEnglish[causeIdx];
    std::vector<std::string> params{cfg_.username};
    if (freshKiller) {
        if (cause == event::entity::DamageCause::ENTITY_ATTACK) {
            // Players murder, mobs assassinate (client lang keys).
            key = last_attacker_player_ ? "death.attack.player" : "death.attack.mob";
            english += " was slain by " + last_attacker_name_;
            params.push_back(last_attacker_name_);
        } else if (cause == event::entity::DamageCause::PROJECTILE) {
            key = "death.attack.arrow";
            english += " was shot by " + last_attacker_name_;
            params.push_back(last_attacker_name_);
        } else if (kHasEscapeVariant[causeIdx]) {
            // ".player" fight variant of the environmental death key
            // (death.attack.lava.player, death.attack.inFire.player, ...).
            key += ".player";
            english += " while fighting " + last_attacker_name_;
            params.push_back(last_attacker_name_);
        }
    }

    auto ev = event::EventManager::get().fire<event::player::PlayerDeathEvent>(this, english);

    if (!ev.isCancelled() && !ev.message.empty() && srv_) {
        // Unchanged event default: the translatable key goes on the wire.
        // A listener that rewrote the message keeps the old raw-text path.
        if (ev.message == english)
            srv_->broadcastTranslation(key, params, english);
        else
            srv_->broadcastMessage(ev.message);
    }

    // Send the death animation and health update.
    {
        auto ee = std::make_shared<network::protocol::EntityEventPacket>();

        ee->eid = runtimeId();
        ee->event = network::protocol::EntityEventPacket::DEATH_ANIMATION;

        sendPacket(ee);

        if (srv_) {
            for (auto& other : srv_->playersSnapshotRef()) {
                if (!other || other.get() == this || !other->spawned()) {
                    continue;
                }

                other->sendPacket(ee);
            }
        }

        auto sh = std::make_shared<network::protocol::SetHealthPacket>();

        sh->health = 0;

        sendPacket(sh);

        sendHealthAttribute();

        // Send the respawn position.
        {
            math::Vector3 sp = getSpawn();

            auto rp = std::make_shared<network::protocol::RespawnPacket>();

            rp->x = (float)sp.x;
            rp->y = (float)sp.y;
            rp->z = (float)sp.z;

            sendPacket(rp);
        }
    }

    // Drop inventory items outside creative mode unless keep-inventory is on.
    if (inv_ && !isCreative()) {
        returnFloatingItems();
        if (srv_ && srv_->keepInventory()) {
            // Cursor items were returned above; the whole inventory stays.
        } else {
            for (int i = 0; i < inv_->getSize(); ++i) {
                item::ItemStack it = inv_->getItem(i);

                if (it.isEmpty() || it.id == 0 || it.count <= 0) {
                    continue;
                }

                // Split oversized stacks per the item's max stack size and
                // carry the stack's NBT (custom names) into the drop — the
                // missing nbt argument here is what made a named item hit
                // the ground nameless after death.
                const item::Item* dropDef = item::Item::get(it.id);
                int itemMax = dropDef ? dropDef->maxStackSize() : 64;
                if (itemMax < 1)
                    itemMax = 1;
                int remaining = it.count;
                while (remaining > 0) {
                    int chunk = remaining > itemMax ? itemMax : remaining;
                    remaining -= chunk;
                    dropItem(pos_.x, pos_.y, pos_.z, it.id, (uint8_t)chunk, it.meta, 0.0, 0.0,
                             0.0, 10, it.nbt);
                }
            }

            // Drop armor items.
            for (int i = inv_->getSize(); i < inv_->getSize() + 4; ++i) {
                item::ItemStack it = inv_->getItem(i);

                if (it.isEmpty() || it.id == 0 || it.count <= 0) {
                    continue;
                }

                const item::Item* dropDef = item::Item::get(it.id);
                int itemMax = dropDef ? dropDef->maxStackSize() : 64;
                if (itemMax < 1)
                    itemMax = 1;
                int remaining = it.count;
                while (remaining > 0) {
                    int chunk = remaining > itemMax ? itemMax : remaining;
                    remaining -= chunk;
                    dropItem(pos_.x, pos_.y, pos_.z, it.id, (uint8_t)chunk, it.meta, 0.0, 0.0,
                             0.0, 10, it.nbt);
                }
            }

            inv_->clearAll();
        }
    }

    // Reset state after death.
    extinguishFire(); // Drop the on-fire overlay flag from every client.
    was_in_lava_ = false;
    fall_distance_ = 0.0f;
    food_saturation_ = 5.0f;
    food_exhaustion_ = 0.0f;
    last_eat_ms_ = 0;
    starve_ticks_ = 0;
    air_ticks_ = 300;

    // Expire the death-message stamps: the next life starts with no fight
    // history, so a stale cause or killer can never surface in a later
    // death message. Stamping the tick with the current one (instead of 0)
    // keeps the "now - stamp" window arithmetic monotonic.
    last_damage_cause_ = event::entity::DamageCause::CUSTOM;
    last_damage_tick_ = nowTick;
    last_attacker_name_.clear();
    last_attacker_player_ = false;
    last_attacker_tick_ = nowTick;

    // A death mid-draw (very common while shooting) must not leave the
    // drawing pose up for viewers nor a stale draw-start tick behind:
    // the next release would otherwise fire from a tick counted before
    // the death, or the stuck flag would swallow the next draw.
    bow_start_action_ = -1;
    if (bow_pose_active_)
        broadcastBowPose(false);
}

void Player::spawnTo(Player* player) {
    if (!player || player == this) {
        return;
    }

    auto ap = std::make_shared<network::protocol::AddPlayerPacket>();

    parseUuidBytes(cfg_.uuid, ap->uuid);

    ap->username = cfg_.username;
    ap->eid = runtimeId();

    ap->x = (float)pos_.x;
    ap->y = (float)pos_.y;
    ap->z = (float)pos_.z;

    ap->yaw = yaw_;
    ap->headYaw = yaw_;
    ap->pitch = pitch_;

    // Carry the held item so the viewer renders it on first sight.
    if (inv_) {
        auto held = inv_->getHeldItem();
        ap->itemId = (int16_t)held.id;
        ap->itemCount = held.count;
        ap->itemDamage = (int16_t)held.meta;
        ap->itemNbt = held.nbt;
    }

    player->sendPacket(ap);

    sendFullEntityData(player);
}

} // namespace cursestone