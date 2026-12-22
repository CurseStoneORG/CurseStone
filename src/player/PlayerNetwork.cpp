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
#include "item/Item.h"
#include "workbench/WorkbenchManager.h"
#include "diagnostics/Diagnostics.h"
#include "network/protocol/Info.h"
#include "network/protocol/PacketNames.h"
#include "network/protocol/PacketSanitizer.h"
#include "network/protocol/DataPacket.h"
#include "network/protocol/BatchPacket.h"
#include "network/protocol/TextPacket.h"
#include "network/protocol/SetTitlePacket.h"
#include "network/protocol/LoginPacket.h"
#include "network/protocol/PlayStatusPacket.h"
#include "network/protocol/MovePlayerPacket.h"
#include "network/protocol/RequestChunkRadiusPacket.h"
#include "network/protocol/ChunkRadiusUpdatedPacket.h"
#include "network/protocol/PlayerActionPacket.h"
#include "network/protocol/UseItemPacket.h"
#include "network/protocol/RemoveBlockPacket.h"
#include "network/protocol/MobEquipmentPacket.h"
#include "network/protocol/AnimatePacket.h"
#include "network/protocol/ContainerSetSlotPacket.h"
#include "event/EventManager.h"
#include "event/inventory/InventoryTransactionEvent.h"
#include "event/network/PacketReceiveEvent.h"
#include "event/network/PacketSendEvent.h"
#include "plugin/core/PluginRegistries.h"
#include "network/protocol/ContainerClosePacket.h"
#include "network/protocol/CraftingEventPacket.h"
#include "network/protocol/InteractPacket.h"
#include "network/protocol/EntityEventPacket.h"
#include "network/protocol/DropItemPacket.h"
#include "network/protocol/BlockEntityDataPacket.h"
#include "network/protocol/ItemFrameDropItemPacket.h"
#include "network/protocol/AdventureSettingsPacket.h"
#include "network/protocol/ResourcePackClientResponsePacket.h"
#include "network/protocol/ResourcePackChunkRequestPacket.h"
#include "network/protocol/LevelSoundEventPacket.h"
#include "network/protocol/CommandStepPacket.h"
#include "tile/TileChest.h"
#include "tile/TileFurnace.h"
#include "inventory/CreativeItems.h"
#include "inventory/DoubleChestInventory.h"
#include "inventory/FurnaceInventory.h"
#include "inventory/PlayerInventory.h"
#include "event/EventManager.h"
#include "event/inventory/InventoryClickEvent.h"
#include "event/player/PlayerAnimationEvent.h"
#include "event/player/PlayerItemHeldEvent.h"
#include "utils/MainLogger.hpp"
#include <chrono>
#include <cstdio>

namespace cursestone {

namespace {

// Sends all subpackets in one compressed BatchPacket over the given wire
// stream (reliability + ordering channel picked by the RakLib layer).
void sendBatchWire(cursestone::network::AdvancedSourceInterface* iface, const std::string& ip,
                   uint16_t port, std::vector<std::vector<uint8_t>>& subs,
                   cursestone::network::WireStream stream) {
    if (!iface || subs.empty())
        return;

    network::protocol::BatchPacket batch;
    for (auto& sub : subs)
        batch.addSubPacket(sub);

    // The batch envelope is written straight into the wire buffer: the 1.1.x
    // wire frame is [0xfe][zlib stream], nothing else. The old path
    // compressed into an intermediate vector and then copied the whole
    // compressed payload twice more (batchBody -> wire) before the socket.
    std::vector<uint8_t> wire;
    batch.writePacket(wire);
    if (wire.size() <= 1)
        return;

    iface->sendRawPacket(ip, port, std::move(wire), stream);
}

} // namespace

void Player::sendPacket(const std::shared_ptr<network::protocol::DataPacket>& p,
                        bool ordered) {
    if (!p)
        return;
    if (!connected_.load(std::memory_order_relaxed))
        return;
    // OPTIONAL packet hook (F6): one relaxed atomic load when nobody is
    // armed; cancellable, and a cancelled send is dropped for this
    // player only.
    if (registry::PluginRegistries::get().packetHooksArmed()) {
        event::network::PacketSendEvent sev(this, p.get());
        event::EventManager::get().call(sev);
        if (sev.isCancelled())
            return;
    }
    if (!adv_iface_) {
        utils::MainLogger::get().warn("sendPacket: no interface for " + cfg_.username);
        return;
    }

    // Serialize the packet as [1-byte ID][body], then hand the bytes to the
    // shared queue path below.
    std::vector<uint8_t> body;
    p->writePacket(body);
    if (body.empty())
        return;
    sendEncodedBody(std::move(body), p->pid(), ordered);
}

// Broadcast fast path: the caller encodes once (e.g. one chat TextPacket)
// and passes a copy of the encoded [pid][body] bytes per player, so the
// tick thread stops re-serializing the same payload for every recipient.
void Player::sendEncodedBody(std::vector<uint8_t> body, uint8_t pid, bool ordered) {
    if (body.empty())
        return;
    if (!connected_.load(std::memory_order_relaxed))
        return;
    if (!adv_iface_)
        return;

    // Wire-order resolution — ONE table for every outbound packet:
    //   * FullChunkData and BlockEntityData ALWAYS ride the chunk stream
    //     (RELIABLE_ORDERED, channel 2), whatever the caller asked for.
    //     The 0.15 client wipes a chunk's block actors when the chunk
    //     payload arrives, so tile NBT must never overtake its chunk on
    //     the wire — a rule the batching layer owns, not one every call
    //     site has to remember to pass a flag for. Tile broadcasts, chunk
    //     tails and sign reverts all get it by construction.
    //   * everything else follows the caller's flag: true → login stream
    //     (channel 0), false → unordered RELIABLE (channel 1).
    const network::WireStream stream =
        (pid == network::protocol::FULL_CHUNK_DATA_PACKET ||
         pid == network::protocol::BLOCK_ENTITY_DATA_PACKET)
            ? network::WireStream::ChunkOrdered
            : (ordered ? network::WireStream::LoginOrdered : network::WireStream::Unordered);
    sendEncodedBodyOnStream(std::move(body), pid, stream);
}

// The queue path with the stream already resolved: sanitization, the
// per-packet diagnostics hooks and the per-stream batching queue. Every
// sendPacket/sendEncodedBody entry point funnels through here.
void Player::sendEncodedBodyOnStream(std::vector<uint8_t> body, uint8_t pid,
                                     network::WireStream stream) {
    if (body.empty())
        return;
    if (!connected_.load(std::memory_order_relaxed))
        return;
    if (!adv_iface_)
        return;

    // body[0] is the wire pid byte; sanitizer and forensics both look at
    // the payload after it.
    const uint8_t* payload = body.data() + 1;
    const size_t payload_len = body.size() - 1;

    // Outbound byte validation: drop the payload classes that crash real
    // 0.15.10 clients (NaN/Inf floats, parser-desyncing walks, absurd
    // counts) BEFORE they reach the wire. Fail-safe by design — every
    // check mirrors the matching encoder, see PacketSanitizer.h. One lost
    // movement broadcast beats one dead client every time.
    const network::protocol::SanitizeViolation violation =
        network::protocol::sanitizeOutbound(pid, payload, payload_len);
    if (violation.violated) {
        handleOutboundViolation(pid, body, violation);
        return;
    }

    // Wire-order resolution — see sendEncodedBody for the ONE-table rule;
    // this variant carries a stream the caller already resolved.
    const network::WireStream resolved =
        (pid == network::protocol::FULL_CHUNK_DATA_PACKET ||
         pid == network::protocol::BLOCK_ENTITY_DATA_PACKET)
            ? network::WireStream::ChunkOrdered
            : stream;

    // Per-client wire forensics (always on; this is what a client-loss
    // dump replays). 16-byte preview copy, no allocation.
    net_trace_.recordOut(pid, payload, payload_len,
                         resolved != network::WireStream::Unordered);
    // Client-debug: full per-packet wire log for the operator
    // (settings.client-debug).
    if (srv_ && srv_->clientDebug())
        utils::MainLogger::get().debug(
            std::string("[CLIENT-DEBUG] -> ") + cfg_.username + " " +
            network::protocol::packetName(pid) + " " + std::to_string(payload_len) + " B" +
            (resolved != network::WireStream::Unordered ? " ordered" : " unordered"));

    // Record the outgoing packet in Workbench.
    WorkbenchManager::get().onPacketOut(cfg_.username, pid, 0);

    // Record recent outgoing packets for diagnostics.
    diagnostics::Diagnostics::get().recordPacket(
        /*out=*/true, cfg_.username, pid, body.size());

    bool flush_now = false;
    {
        std::lock_guard<std::mutex> lk(batch_mtx_);
        std::vector<std::vector<uint8_t>>* queue;
        switch (resolved) {
        case network::WireStream::LoginOrdered:
            queue = &batch_login_;
            break;
        case network::WireStream::ChunkOrdered:
            queue = &batch_chunks_;
            break;
        default:
            queue = &batch_unordered_;
            break;
        }
        batch_bytes_ += body.size();
        queue->push_back(std::move(body));
        flush_now = batch_bytes_ >= BATCH_FLUSH_BYTES;
    }
    // Flush immediately when the batch threshold is reached, outside the buffer lock.
    if (flush_now)
        flushPendingPackets();
}

void Player::flushPendingPackets() {
    if (!connected_.load(std::memory_order_relaxed))
        return;
    if (!adv_iface_)
        return;

    std::vector<std::vector<uint8_t>> take_unordered;
    std::vector<std::vector<uint8_t>> take_login;
    std::vector<std::vector<uint8_t>> take_chunks;
    {
        std::lock_guard<std::mutex> lk(batch_mtx_);
        if (batch_unordered_.empty() && batch_login_.empty() && batch_chunks_.empty())
            return;
        take_unordered.swap(batch_unordered_);
        take_login.swap(batch_login_);
        take_chunks.swap(batch_chunks_);
        batch_bytes_ = 0;
    }
    // Handshake first, then the chunk stream (chunks + their tile NBT in
    // FIFO order), then the rest. Each rides its own RakNet channel, so
    // this order is UDP pacing, not a correctness dependency — the
    // client's ordering guarantees live inside each channel.
    sendBatchWire(adv_iface_, cfg_.ip, cfg_.port, take_login, network::WireStream::LoginOrdered);
    sendBatchWire(adv_iface_, cfg_.ip, cfg_.port, take_chunks, network::WireStream::ChunkOrdered);
    sendBatchWire(adv_iface_, cfg_.ip, cfg_.port, take_unordered, network::WireStream::Unordered);
    // Hand the drained buffers' capacity back so the next flush starts from
    // the size this one reached instead of re-growing from zero on every
    // flush. Only safe while the queues stayed empty during the send; if new
    // packets arrived, they own their queue and the drained capacity is
    // simply dropped.
    {
        std::lock_guard<std::mutex> lk(batch_mtx_);
        if (batch_login_.empty()) {
            take_login.clear();
            batch_login_.swap(take_login);
        }
        if (batch_chunks_.empty()) {
            take_chunks.clear();
            batch_chunks_.swap(take_chunks);
        }
        if (batch_unordered_.empty()) {
            take_unordered.clear();
            batch_unordered_.swap(take_unordered);
        }
    }
}

void Player::flushUnorderedNow() {
    if (!connected_.load(std::memory_order_relaxed))
        return;
    if (!adv_iface_)
        return;

    // Same take-send-refill shape as flushPendingPackets, narrowed to the
    // unordered stream: everything else keeps its end-of-tick cadence, so
    // a mid-tick combat flush neither reorders the login/chunk streams nor
    // drags their payloads out ahead of schedule.
    std::vector<std::vector<uint8_t>> take_unordered;
    {
        std::lock_guard<std::mutex> lk(batch_mtx_);
        if (batch_unordered_.empty())
            return;
        take_unordered.swap(batch_unordered_);
    }
    sendBatchWire(adv_iface_, cfg_.ip, cfg_.port, take_unordered,
                  network::WireStream::Unordered);
    {
        std::lock_guard<std::mutex> lk(batch_mtx_);
        if (batch_unordered_.empty()) {
            take_unordered.clear();
            batch_unordered_.swap(take_unordered);
        }
    }
}

void Player::sendMessage(const std::string& msg) {
    auto pk = std::make_shared<network::protocol::TextPacket>();
    pk->type = network::protocol::TextPacket::TYPE_RAW;
    pk->message = msg;
    sendPacket(pk);
}

// Gives a creative item and echoes the client's original slot fields for confirmation.
static void giveCreativeItem(cursestone::Player* player,
                             std::shared_ptr<cursestone::inventory::PlayerInventory> inv,
                             const network::protocol::ContainerSetSlotPacket& cs,
                             cursestone::item::ItemStack it) {
    if (!player || !inv)
        return;
    // Resolve missing item data from the creative catalog using the client's slot index.
    if (it.id == 0) {
        const auto& catalog = cursestone::inventory::getCreativeItems();
        if (cs.slot >= 0 && (size_t)cs.slot < catalog.size()) {
            it = catalog[(size_t)cs.slot];
        }
    }
    if (it.id == 0)
        return;
    auto leftover = inv->addItem({it});
    bool given = leftover.empty() || leftover[0].count < it.count;

    auto confirm = std::make_shared<network::protocol::ContainerSetSlotPacket>();
    confirm->windowid = cs.windowid;
    confirm->slot = cs.slot;
    confirm->hotbarSlot = cs.hotbarSlot;
    if (given) {
        confirm->itemId = (int16_t)it.id;
        confirm->itemCount = it.count;
        confirm->itemDamage = (int16_t)it.meta;
        // Catalog entries can carry item NBT (the enchanted books ship
        // their ench list prebuilt); the confirmation must echo the
        // exact stack that was handed out.
        confirm->itemNbt = it.nbt;
    } else {
        confirm->itemId = 0; // Main inventory is full.
    }
    player->sendPacket(confirm);
}

// Handles incoming packets by packet ID.
void Player::handleDataPacket(network::protocol::DataPacket& p) {
    if (!connected_.load(std::memory_order_relaxed))
        return;
    // OPTIONAL packet hook (F6): fires BEFORE the server applies the
    // packet; cancelling drops it silently.
    if (registry::PluginRegistries::get().packetHooksArmed()) {
        event::network::PacketReceiveEvent rev(this, &p);
        event::EventManager::get().call(rev);
        if (rev.isCancelled())
            return;
    }
    uint8_t pid = p.pid();

    // Update activity time (the connection-alive clock the timeout sweep
    // checks) and record the incoming packet in Workbench. The ip:port
    // concatenation (and its allocation) only happens once Workbench is
    // actually recording.
    last_activity_ms_ = (uint64_t)std::chrono::duration_cast<std::chrono::milliseconds>(
                            std::chrono::system_clock::now().time_since_epoch())
                            .count();
    WorkbenchManager::get().onPacketIn(cfg_.ip, cfg_.port, pid, 0);

    // Record the incoming packet for diagnostics.
    diagnostics::Diagnostics::get().recordPacket(
        /*out=*/false, cfg_.username, pid, 0);

    // Catch handler errors, generate diagnostics, and disconnect the affected player.
    try {
        switch (pid) {
        case network::protocol::LOGIN_PACKET:
            if (auto* lp = dynamic_cast<network::protocol::LoginPacket*>(&p)) {
                handleLogin(*lp);
            }
            break;
        case network::protocol::PLAY_STATUS_PACKET:
            // Wait for the client's spawn acknowledgment before resending chunks.
            if (auto* ps = dynamic_cast<network::protocol::PlayStatusPacket*>(&p);
                ps && ps->status == network::protocol::PlayStatusPacket::PLAYER_SPAWN) {
                handleClientSpawnAck();
            }
            break;
        case network::protocol::MOVE_PLAYER_PACKET:
            if (auto* mp = dynamic_cast<network::protocol::MovePlayerPacket*>(&p)) {
                handleMovePlayer(mp->x, mp->y, mp->z, mp->yaw, mp->pitch, mp->onGround);
            }
            break;
        case network::protocol::TEXT_PACKET:
            if (auto* tp = dynamic_cast<network::protocol::TextPacket*>(&p)) {
                if (tp->type == network::protocol::TextPacket::TYPE_CHAT) {
                    handleChat(tp->message);
                }
            }
            break;
        case network::protocol::REQUEST_CHUNK_RADIUS_PACKET:
            // Clamp the requested view distance to the server's configured maximum.
            if (auto* rp = dynamic_cast<network::protocol::RequestChunkRadiusPacket*>(&p)) {
                int32_t r = rp->radius;
                if (r < 1)
                    r = 1;
                if (r > cfg_.view_distance)
                    r = cfg_.view_distance;
                client_chunk_radius_.store(r, std::memory_order_relaxed);
                auto resp = std::make_shared<network::protocol::ChunkRadiusUpdatedPacket>();
                resp->radius = r;
                sendPacket(resp);

                // The client applies the new radius immediately and discards
                // every stored chunk beyond it, while this side keeps marking
                // them as sent. A later radius increase would then find
                // nothing to re-stream and the terrain would stay invisible
                // until relogin. Drop the out-of-radius chunks here so the
                // streaming loop in onUpdate() re-sends them when the radius
                // comes back. The retention criterion is the client's
                // circular radius — the same shape the streaming loop uses —
                // so anything the client unloaded is outside this side's
                // keep-set too and gets re-streamed on re-entry.
                int32_t pcx = (int32_t)pos_.x >> 4;
                int32_t pcz = (int32_t)pos_.z >> 4;
                const int64_t radius_sq = (int64_t)r * (int64_t)r;
                {
                    std::lock_guard<std::mutex> lk(chunks_mtx_);
                    for (auto it = used_chunks_.begin(); it != used_chunks_.end();) {
                        int64_t h = *it;
                        int64_t dx = (int64_t)(int32_t)(h >> 32) - pcx;
                        int64_t dz = (int64_t)(int32_t)(h & 0xffffffffLL) - pcz;
                        if (dx * dx + dz * dz > radius_sq)
                            it = used_chunks_.erase(it);
                        else
                            ++it;
                    }
                }
            }
            break;
        case network::protocol::PLAYER_ACTION_PACKET:
            if (auto* pa = dynamic_cast<network::protocol::PlayerActionPacket*>(&p)) {
                handlePlayerAction(pa->action, pa->x, pa->y, pa->z, pa->face);
            }
            break;
        case network::protocol::USE_ITEM_PACKET:
            if (auto* ui = dynamic_cast<network::protocol::UseItemPacket*>(&p)) {
                // Pass the full held item ID, count, and damage to the block-placement handler.
                handleBlockPlace(ui->x, ui->y, ui->z, ui->face, ui->itemId, ui->itemCount,
                                 ui->itemDamage, ui->fx, ui->fy, ui->fz);
            }
            break;
        case network::protocol::REMOVE_BLOCK_PACKET:
            if (auto* rb = dynamic_cast<network::protocol::RemoveBlockPacket*>(&p)) {
                handleBlockBreak(rb->x, rb->y, rb->z);
            }
            break;
        case network::protocol::MOB_EQUIPMENT_PACKET:
            // The client reports its held hotbar slot; inventory-screen packets may use a different slot field.
            if (auto* me = dynamic_cast<network::protocol::MobEquipmentPacket*>(&p)) {
                if (inv_) {
                    // Wire byte order (the 0.15 reference server / the reference server):
                    // byte 1 (hotbarSlot) is the PADDED ABSOLUTE inventory
                    // slot the position now links to (position + 9; 255 =
                    // blank selection), byte 2 (selectedSlot) is the hotbar
                    // position 0..8. The reference applies the link remap
                    // exactly here: setHeldItemIndex(selectedSlot, false,
                    // slot) — "the only time and place hotbar mapping should
                    // ever be changed".
                    int selected = (int)me->selectedSlot;
                    if (selected > 8)
                        selected = (int)me->hotbarSlot;
                    if (selected >= 0 && selected <= 8) {
                        int mapping =
                            (int)me->hotbarSlot - inventory::PLAYER_INV_HOTBAR_SIZE;
                        if (mapping < 0 || mapping >= inventory::PlayerInventory::SIZE)
                            mapping = -1; // blank/invalid: link the position's own slot
                        // A creative take re-sends MobEquipment with the SAME
                        // position only to push the new link, so the remap
                        // must also fire when the link alone changed.
                        bool positionChanged = selected != inv_->getHeldItemIndex();
                        bool linkChanged = mapping != inv_->getHotbarSlotIndex(selected);
                        if (positionChanged || linkChanged) {
                            // Plugins see the item the player will hold AFTER
                            // the remap (the reference resolves it from the
                            // incoming mapping before applying the change).
                            item::ItemStack heldAfter;
                            if (mapping >= 0)
                                heldAfter = inv_->getItem(mapping);
                            // Plugins can cancel the hotbar change and trigger an inventory resync.
                            auto ev =
                                event::EventManager::get().fire<event::player::PlayerItemHeldEvent>(
                                    this, heldAfter, selected, (int)me->hotbarSlot);
                            if (ev.isCancelled()) {
                                sendInventory();
                            } else {
                                inv_->setHeldItemIndex(selected, mapping);
                                // Switching items cancels an in-progress bow pose for
                                // viewers (the reference clears DATA_FLAG_ACTION on equip).
                                if (positionChanged && bow_pose_active_)
                                    broadcastBowPose(false);
                                // Remote clients only render the hand item from
                                // MobEquipmentPacket — re-broadcast it after every equip.
                                broadcastHeldItemToViewers();
                            }
                        }
                        if (srv_ && srv_->debugMode()) {
                            utils::MainLogger::get().info(
                                "[INV] " + cfg_.username + " switched to hotbar slot " +
                                std::to_string(inv_->getHeldItemIndex()) +
                                " (inventory slot " +
                                std::to_string(inv_->heldSlot()) + ")");
                        }
                    }
                }
            }
            break;
        case network::protocol::ANIMATE_PACKET:
            // Broadcast arm swings to nearby players, excluding the player who performed them.
            if (auto* an = dynamic_cast<network::protocol::AnimatePacket*>(&p)) {
                // Visual-only event: cancelling stops the relay to other
                // viewers, combat logic never consults this path.
                auto anim_ev =
                    event::EventManager::get().fire<event::player::PlayerAnimationEvent>(
                        this, an->action);
                if (anim_ev.isCancelled())
                    break;
                an->eid = runtimeId();
                auto fwd = std::make_shared<network::protocol::AnimatePacket>(*an);
                if (srv_) {
                    const auto& pos = position();
                    int32_t an_cx = (int32_t)pos.x >> 4;
                    int32_t an_cz = (int32_t)pos.z >> 4;
                    for (auto& other : srv_->playersSnapshotRef()) {
                        if (!other || other.get() == this)
                            continue;
                        if (other->isPendingRemoval() || !other->spawned())
                            continue;
                        if (other->getWorld() != getWorld())
                            continue; // isTrackingChunk matches chunk
                                      // coordinates, which repeat across
                                      // worlds — the world match comes
                                      // first.
                        if (!other->isTrackingChunk(an_cx, an_cz))
                            continue;
                        other->sendPacket(fwd);
                    }
                }
            }
            break;
        case network::protocol::MOB_ARMOR_EQUIPMENT_PACKET:
            // Armor updates arrive through ContainerSetSlotPacket with window ID 0x78.
            break;
        case network::protocol::CONTAINER_SET_SLOT_PACKET:
            // Handle player inventory, armor, hotbar, creative, chest, and furnace slot updates.
            if (auto* cs = dynamic_cast<network::protocol::ContainerSetSlotPacket*>(&p)) {
                if (inv_) {
                    // Cancellable transaction (F4): the client's slot write
                    // is rejected wholesale and the sender's inventory is
                    // resynced, so a refused transaction leaves no trace.
                    {
                        event::inventory::InventoryTransactionEvent ev(
                            this, inv_, "player", (int32_t)cs->slot,
                            (int32_t)cs->hotbarSlot);
                        event::EventManager::get().call(ev);
                        if (ev.isCancelled()) {
                            inv_->sendContents(this);
                            break;
                        }
                    }
                    cursestone::item::ItemStack it;
                    it.id = static_cast<uint16_t>(cs->itemId);
                    it.count = cs->itemCount;
                    it.meta = static_cast<uint16_t>(cs->itemDamage & 0xFFFF);
                    // Preserve item NBT so custom names survive inventory updates.
                    it.nbt = cs->itemNbt;

                    // Default valid creative items with a zero count to one.
                    if (it.id != 0 && it.count == 0) {
                        it.count = 1;
                    }

                    // Clamp every client-sent stack to the item's own max
                    // stack size. A client that picked up a legacy oversized
                    // drop (two bows fused into count=2 before the max-stack
                    // fix) would otherwise write the illegal stack straight
                    // into the server's inventory — the state that made the
                    // bow invisible to viewers and unshootable for the holder.
                    int raw_count = it.count;
                    if (it.id != 0) {
                        const item::Item* itDef = item::Item::get(it.id);
                        int itemMax = itDef ? itDef->maxStackSize() : 64;
                        if (itemMax < 1)
                            itemMax = 1;
                        if (it.count > itemMax)
                            it.count = itemMax;
                    }

                    // Log inventory slot updates when advanced logging is enabled.
                    if (srv_ && srv_->debugMode()) {
                        utils::MainLogger::get().info("[INV] " + cfg_.username +
                                                      " ContainerSetSlot: wid=0x" + ([](uint8_t v) {
                                                          char b[4];
                                                          snprintf(b, 4, "%02x", v);
                                                          return std::string(b);
                                                      })(cs->windowid) +
                                                      " slot=" + std::to_string(cs->slot) +
                                                      " hotbar=" + std::to_string(cs->hotbarSlot) +
                                                      " id=" + std::to_string(it.id) +
                                                      " count=" + std::to_string((int)it.count));
                    }

                    // Route clicks in the open chest to its inventory and confirm the resulting slot.
                    // A paired chest routes through the shared 54-slot double window
                    // (slots 0-26 = left half, 27-53 = right half) — the writes land
                    // in the underlying TileChest halves, so persistence and the
                    // survival floating-buffer check keep working unchanged.
                    if (cs->windowid == container_window_id_ && open_chest_) {
                        std::shared_ptr<inventory::Inventory> chestInv =
                            open_double_
                                ? std::static_pointer_cast<inventory::Inventory>(open_double_)
                                : open_chest_->inventory();
                        if (cs->slot >= 0 && cs->slot < chestInv->getSize()) {
                            auto cev =
                                event::EventManager::get()
                                    .fire<event::inventory::InventoryClickEvent>(chestInv, this,
                                                                                 (int)cs->slot, it);
                            if (!cev.isCancelled()) {
                                // Validate survival writes against the floating inventory buffer.
                                if (isCreative() ||
                                    beginSurvivalSlotWrite(chestInv.get(), cs->slot, it)) {
                                    chestInv->setItem(cs->slot, it);
                                    // Vanilla co-viewer sync: everyone else with
                                    // this chest open sees the new slot content.
                                    broadcastChestSlotToViewers(cs->slot);
                                }
                            }
                            // Confirm the chest slot even when the event cancels the change.
                            auto confirm =
                                std::make_shared<network::protocol::ContainerSetSlotPacket>();
                            confirm->windowid = container_window_id_;
                            confirm->slot = cs->slot;
                            confirm->hotbarSlot = cs->slot;
                            auto cur = chestInv->getItem(cs->slot);
                            confirm->itemId = (int16_t)cur.id;
                            confirm->itemCount = cur.count;
                            confirm->itemDamage = (int16_t)cur.meta;
                            // Preserve NBT when confirming named item stacks.
                            confirm->itemNbt = cur.nbt;
                            sendPacket(confirm);
                        }
                        break;
                    }

                    // Route furnace clicks to its three slots and confirm the resulting item.
                    if (cs->windowid == container_window_id_ && open_furnace_) {
                        if (open_furnace_ && cs->slot >= 0 && cs->slot < 3) {
                            auto f = open_furnace_;
                            auto cev = event::EventManager::get()
                                           .fire<event::inventory::InventoryClickEvent>(
                                               std::static_pointer_cast<inventory::Inventory>(
                                                   f->inventory()),
                                               this, (int)cs->slot, it);
                            if (!cev.isCancelled()) {
                                // Apply the same floating-buffer validation used for chests.
                                if (isCreative() ||
                                    beginSurvivalSlotWrite(f->inventory().get(), cs->slot, it)) {
                                    f->setItem(cs->slot, it);
                                    // Same co-viewer sync as the chest.
                                    broadcastFurnaceSlotToViewers(cs->slot);
                                }
                            }
                            auto confirm =
                                std::make_shared<network::protocol::ContainerSetSlotPacket>();
                            confirm->windowid = container_window_id_;
                            confirm->slot = cs->slot;
                            confirm->hotbarSlot = cs->slot;
                            auto cur = f->getItem(cs->slot);
                            confirm->itemId = (int16_t)cur.id;
                            confirm->itemCount = cur.count;
                            confirm->itemDamage = (int16_t)cur.meta;
                            // Preserve NBT when confirming named item stacks.
                            confirm->itemNbt = cur.nbt;
                            sendPacket(confirm);
                        }
                        break;
                    }

                    // Fire InventoryClickEvent for player inventory, armor, hotbar, and creative slots.
                    bool clickCancelled = false;
                    {
                        auto ev =
                            event::EventManager::get().fire<event::inventory::InventoryClickEvent>(
                                std::static_pointer_cast<inventory::Inventory>(inv_), this,
                                (int)cs->slot, it);
                        clickCancelled = ev.isCancelled();
                    }
                    if (clickCancelled) {
                        // Resync the affected player inventory slot when a plugin cancels the click.
                        using CSS = network::protocol::ContainerSetSlotPacket;
                        if (cs->windowid == CSS::SPECIAL_ARMOR) {
                            sendSlot(inventory::PlayerInventory::ARMOR_OFFSET + cs->slot);
                        } else if (cs->windowid == CSS::SPECIAL_INVENTORY ||
                                   cs->windowid == CSS::SPECIAL_HOTBAR) {
                            sendSlot(cs->slot);
                        }
                        break;
                    }

                    if (cs->windowid ==
                        network::protocol::ContainerSetSlotPacket::SPECIAL_INVENTORY) {
                        // Handle main inventory slots using the absolute slot index sent by the client.
                        if (cs->slot >= 0 && cs->slot < inventory::PlayerInventory::SIZE) {
                            if ((cfg_.gamemode & 1) != 0) {
                                // Creative mode applies the item directly.
                                inv_->setItem(cs->slot, it);
                                // A content write must never move the held
                                // position: the 0.15.10 client reports its
                                // selection ONLY through MobEquipmentPacket
                                // (the era rule that also owns the link
                                // remap), and the same packet carries the
                                // ground-pickup prediction — the pickup
                                // write landed in the first free slot, and
                                // selecting that position here made
                                // releaseBow() read the picked stack as the
                                // held item (the bow stopped firing until
                                // the holder re-selected a slot). The old
                                // setHeldSlot() form had the same symptom
                                // through the link instead of the index.
                                // For a creative-take the write already
                                // lands in the SELECTED position, so the
                                // item appears in hand without this.
                                // A clamped write (legacy oversized stack)
                                // keeps its overflow instead of deleting it.
                                if (raw_count > it.count && it.id != 0) {
                                    item::ItemStack extra = it;
                                    extra.count = raw_count - it.count;
                                    inv_->addItem({extra});
                                }
                            } else if (beginSurvivalSlotWrite(inv_.get(), cs->slot, it)) {
                                inv_->setItem(cs->slot, it);
                            } else if (inv_->getItem(cs->slot).isEmpty() &&
                                       tryClaimNearbyDrop(it)) {
                                // The client picked a dropped item up locally
                                // before the server's pickup scan allowed it
                                // (2s drop delay) and reported the new slot.
                                // The drop is now claimed, so honor the write
                                // instead of wiping the slot back to empty —
                                // the wipe is what made the client re-pick the
                                // still-visible drop in a loop and restart the
                                // drink/eat animation forever.
                                inv_->setItem(cs->slot, it);
                                // A claimed legacy oversized drop keeps its
                                // overflow bows in separate slots.
                                if (raw_count > it.count && it.id != 0) {
                                    item::ItemStack extra = it;
                                    extra.count = raw_count - it.count;
                                    inv_->addItem({extra});
                                }
                            } else {
                                // Reject invalid writes and resync the affected slot.
                                sendSlot(cs->slot);
                            }
                            // setItem() already sends the slot confirmation through onSlotChange().
                        }
                    } else if (cs->windowid ==
                               network::protocol::ContainerSetSlotPacket::SPECIAL_ARMOR) {
                        // Map armor slots 0–3 to inventory slots 36–39.
                        if (cs->slot >= 0 && cs->slot < 4) {
                            int dest = inventory::PlayerInventory::ARMOR_OFFSET + cs->slot;
                            if ((cfg_.gamemode & 1) != 0) {
                                inv_->setItem(dest, it);
                            } else if (beginSurvivalSlotWrite(inv_.get(), dest, it)) {
                                inv_->setItem(dest, it);
                            } else {
                                sendSlot(dest);
                            }
                        }
                    } else if (cs->windowid ==
                               network::protocol::ContainerSetSlotPacket::SPECIAL_HOTBAR) {
                        // Ignore hotbar-link packets as item writes; actual creative selections use window ID 0x00.
                    } else if (cs->windowid ==
                               network::protocol::ContainerSetSlotPacket::SPECIAL_CREATIVE) {
                        // Keep creative-window handling as a fallback for clients that send this packet.
                        giveCreativeItem(this, inv_, *cs, it);
                    }
                }
            }
            break;
        // Acknowledge these packets without further processing.
        case network::protocol::BATCH_PACKET:
        case network::protocol::PLAYER_INPUT_PACKET:
        // the era reference ignores this health confirmation packet.
        case network::protocol::SET_HEALTH_PACKET:
            break;
        case network::protocol::CONTAINER_CLOSE_PACKET: {
            // Vanilla honors the closing window id: window 0 (the player's
            // own inventory screen) and unknown ids never tear a container
            // window down, so a stale or bogus close cannot rip an open
            // chest/furnace away from a chest-UI flow.
            bool container_open = open_chest_ || open_furnace_;
            uint8_t close_wid = container_window_id_;
            if (auto* cc = dynamic_cast<network::protocol::ContainerClosePacket*>(&p))
                close_wid = cc->windowid;
            bool matched = container_open && close_wid == container_window_id_;
            if (matched) {
                // InventoryCloseEvent + the window close echo to the client.
                closeOpenChest();
            } else if (!container_open) {
                handleInventoryCraft();
            }
            // Return cursor items only when a window actually ended.
            if (matched || !container_open)
                returnFloatingItems();
            break;
        }
        case network::protocol::CRAFTING_EVENT_PACKET: {
            // Validate crafting requests, consume ingredients, and grant the recipe output.
            if (auto* ce = dynamic_cast<network::protocol::CraftingEventPacket*>(&p)) {
                handleCraftingEvent(ce->id, ce->input, ce->output, ce->windowId);
            }
            break;
        }
        case network::protocol::INTERACT_PACKET:
            if (auto* ip = dynamic_cast<network::protocol::InteractPacket*>(&p)) {
                handleInteract(ip->action, ip->target);
            }
            break;
        case network::protocol::ENTITY_EVENT_PACKET:
            // Consume the held item when the spawned player sends the eating event.
            if (auto* ee = dynamic_cast<network::protocol::EntityEventPacket*>(&p)) {
                // The reference clears the ACTION pose on EVERY client
                // entity event, not only on the eat-complete one: any
                // client-side event ends the current bow draw / eating
                // gesture, so the pose must go down for viewers too.
                if (spawned() && bow_pose_active_)
                    broadcastBowPose(false);
                if (spawned() && ee->event == 9 /*Eating*/) {
                    consumeHeldItem();
                }
            }
            break;
        case network::protocol::DROP_ITEM_PACKET:
            if (auto* dp = dynamic_cast<network::protocol::DropItemPacket*>(&p)) {
                handleDropItem(*dp);
            }
            break;
        case network::protocol::BLOCK_ENTITY_DATA_PACKET:
            // Validate sign edits and dispatch the cancellable SignChangeEvent.
            if (auto* be = dynamic_cast<network::protocol::BlockEntityDataPacket*>(&p)) {
                handleSignEdit(*be);
            }
            break;
        case network::protocol::ITEM_FRAME_DROP_ITEM_PACKET:
            // Item frames are not implemented yet, so this packet is recognized but ignored.
            if (auto* ifr = dynamic_cast<network::protocol::ItemFrameDropItemPacket*>(&p)) {
                // Silence the unused-variable warning until item frames are implemented.
                (void)ifr;
            }
            break;
        case network::protocol::RESOURCE_PACK_CLIENT_RESPONSE_PACKET:
            // Second leg of the 1.1.x login: the client acknowledges the pack stack.
            if (auto* rp = dynamic_cast<network::protocol::ResourcePackClientResponsePacket*>(&p)) {
                handleResourcePackClientResponse(*rp);
            }
            break;
        case network::protocol::RESOURCE_PACK_CHUNK_REQUEST_PACKET:
            // Download leg of the 1.1.x login: slice answers keep the client's
            // pack import running.
            if (auto* cr = dynamic_cast<network::protocol::ResourcePackChunkRequestPacket*>(&p)) {
                handleResourcePackChunkRequest(*cr);
            }
            break;
        case network::protocol::COMMAND_STEP_PACKET:
            // A 1.1.x client routes typed commands here once the command
            // registry has been delivered.
            if (auto* cs = dynamic_cast<network::protocol::CommandStepPacket*>(&p)) {
                handleCommandStep(*cs);
            }
            break;
        case network::protocol::LEVEL_SOUND_EVENT_PACKET:
            // Clients emit sounds locally; relay each event to the neighbors.
            if (auto* ls = dynamic_cast<network::protocol::LevelSoundEventPacket*>(&p)) {
                relaySoundEvent(*ls);
            }
            break;
        default: {
            // Log unknown packet IDs at debug level.
            char hex[8];
            std::snprintf(hex, sizeof(hex), "%02x", pid);
            utils::MainLogger::get().debug("Player " + cfg_.username +
                                           " sent unhandled packet id=0x" + hex);
            break;
        }
        }
    } catch (const std::exception& e) {
        handlePacketError(pid, std::string("std::exception: ") + e.what());
    } catch (...) {
        handlePacketError(pid, "unknown exception (non-std) while handling packet");
    }
}

// Forensics-style reveal for a dropped outbound packet: the sanitizer caught
// bytes that would crash the client, so name the packet, the offending
// field, the exact value and offset, and the first payload bytes — on the
// console every time (this is a bug condition), and as a self-contained
// report file at most once per 5 s burst so disk cannot be flooded.
void Player::handleOutboundViolation(uint8_t pid, const std::vector<uint8_t>& body,
                                     const network::protocol::SanitizeViolation& v) {
    using network::protocol::formatSuspectFloat;
    using network::protocol::hexPreview;
    using network::protocol::packetName;

    char head[224];
    std::snprintf(head, sizeof(head),
                  "[BAD-BYTES] dropped outbound %s (pid 0x%02x) to %s — field '%s': %s "
                  "at payload offset %zu",
                  packetName(pid), pid, cfg_.username.c_str(), v.field, v.problem, v.offset);

    std::string detail = head;
    if (v.bits != 0) {
        detail += "; value=";
        detail += formatSuspectFloat(v.value, v.bits);
    }
    detail += "; payload (";
    detail += std::to_string(body.size() > 0 ? body.size() - 1 : 0);
    detail += " B): ";
    // Preview the payload WITHOUT the leading pid byte, matching the
    // offset semantics of the violation record.
    detail += hexPreview(body.data() + 1, body.size() > 0 ? body.size() - 1 : 0, 64);

    utils::MainLogger::get().error(detail);

    // Always land in the global error ring (a later crashdump shows the
    // lead-up), without a second console line.
    try {
        diagnostics::Diagnostics::get().report(
            "bad-bytes",
            std::string("dropped outbound ") + packetName(pid) + " to " + cfg_.username,
            std::string(v.field) + ": " + v.problem + " at offset " + std::to_string(v.offset),
            /*console=*/false);
    } catch (...) {
    }

    // Self-contained report per violation burst (5 s rate limit).
    const uint64_t now_ms = (uint64_t)std::chrono::duration_cast<std::chrono::milliseconds>(
                                std::chrono::system_clock::now().time_since_epoch())
                                .count();
    if (last_violation_report_ms_ == 0 || now_ms - last_violation_report_ms_ >= 5000) {
        last_violation_report_ms_ = now_ms;
        try {
            diagnostics::Diagnostics::get().writeReport(
                "bad-bytes",
                "Outbound packet to " + cfg_.username + " failed byte validation and was "
                "dropped (a desynced payload here crashes the 0.15.10 client)",
                detail);
        } catch (...) {
        }
    }
}

// Logs packet-handler exceptions, writes a diagnostic report, and disconnects the affected player.
void Player::handlePacketError(uint8_t pid, const std::string& what) {
    char hex[8];
    std::snprintf(hex, sizeof(hex), "%02x", pid);
    const std::string summary = "Internal server error handling packet 0x" + std::string(hex) +
                                " from " + cfg_.username + ": " + what;

    // Prevent diagnostics failures from escaping the exception handler.
    try {
        diagnostics::Diagnostics::get().writeReport(
            "exception", summary, "class=Player::handleDataPacket pid=0x" + std::string(hex));
    } catch (...) {}

    // Show the error details to the player before disconnecting.
    try {
        kick("Internal server error",
             "The server hit an error while processing your action and the "
             "error was logged. Details: " +
                 what);
    } catch (...) {
        close("server error");
    }
}

void Player::sendPopup(const std::string& msg) {
    auto pk = std::make_shared<network::protocol::TextPacket>();
    pk->type = network::protocol::TextPacket::TYPE_POPUP;
    pk->message = msg;
    sendPacket(pk);
}
void Player::sendTip(const std::string& msg) {
    auto pk = std::make_shared<network::protocol::TextPacket>();
    pk->type = network::protocol::TextPacket::TYPE_TIP;
    pk->message = msg;
    sendPacket(pk);
}

// ----- Titles (the 1.1.x SetTitlePacket channel, the reference
// Player::addTitle / addActionBarMessage / removeTitles /
// setTitleDuration surface) -----

void Player::sendTitle(const std::string& title, const std::string& subtitle,
                       int fadeIn, int stay, int fadeOut) {
    // The duration packet rides first, then the subtitle, then the title
    // itself — the reference sendTitle order.
    setTitleDuration(fadeIn, stay, fadeOut);
    if (!subtitle.empty())
        sendTitleText(subtitle, network::protocol::SetTitlePacket::TYPE_SUB_TITLE);
    sendTitleText(title, network::protocol::SetTitlePacket::TYPE_TITLE);
}

void Player::addActionBarMessage(const std::string& msg) {
    sendTitleText(msg, network::protocol::SetTitlePacket::TYPE_ACTION_BAR);
}

void Player::removeTitles() {
    sendTitleText("", network::protocol::SetTitlePacket::TYPE_CLEAR);
}

void Player::setTitleDuration(int fadeIn, int stay, int fadeOut) {
    // Negative values keep the client-side defaults; the reference skips
    // the packet entirely unless every duration is non-negative.
    if (fadeIn < 0 || stay < 0 || fadeOut < 0)
        return;
    auto pk = std::make_shared<network::protocol::SetTitlePacket>();
    pk->type = network::protocol::SetTitlePacket::TYPE_TIMES;
    pk->fadeInDuration = fadeIn;
    pk->duration = stay;
    pk->fadeOutDuration = fadeOut;
    sendPacket(pk);
}

// One text layer of the title channel (title, subtitle, action bar, or a
// clear/reset whose text stays empty); the fade durations ride only the
// TYPE_TIMES packet.
void Player::sendTitleText(const std::string& text, int32_t type) {
    auto pk = std::make_shared<network::protocol::SetTitlePacket>();
    pk->type = type;
    pk->title = text;
    sendPacket(pk);
}

// TYPE_TRANSLATION text packet: the client looks `key` up in its own
// language table and substitutes the positional parameters into the found
// template (%1$s..%9$s), so every player reads the line in the language
// their game is set to — the server never ships localized strings.
void Player::sendTranslation(const std::string& key,
                             const std::vector<std::string>& parameters,
                             const std::string& prefix) {
    auto pk = std::make_shared<network::protocol::TextPacket>();
    pk->type = network::protocol::TextPacket::TYPE_TRANSLATION;
    pk->message = key; // never prefixed: the client resolves the exact key only
    pk->parameters = parameters;
    network::protocol::TextPacket::colorFirstParam(pk->parameters, prefix);
    sendPacket(pk);
}

// CommandSender bridge: a connected client always carries a language table,
// so the English fallback is dead weight here — the key + parameters are all
// the client needs to render the localized line.
void Player::sendTranslatable(const std::string& key, const std::string& fallback,
                              const std::vector<std::string>& parameters,
                              const std::string& prefix) {
    // A colored line with no parameter has nothing to carry the color, and a
    // prefixed key would be drawn raw: send the colored English line instead.
    if (!prefix.empty() && parameters.empty()) {
        sendMessage(prefix + fallback);
        return;
    }
    sendTranslation(key, parameters, prefix);
}

void Player::sendSettings() {
    using AS = network::protocol::AdventureSettingsPacket;
    auto as = std::make_shared<network::protocol::AdventureSettingsPacket>();
    uint32_t flags = 0;
    // The 1.1.x client steps up single blocks only when the server
    // advertises the auto-jump bit here.
    flags |= AS::FLAG_AUTO_JUMP;
    flags |= AS::FLAG_NO_PVP;
    flags |= AS::FLAG_NO_PVM;
    flags |= AS::FLAG_NO_MVP;
    if ((cfg_.gamemode & 1) != 0)
        flags |= AS::FLAG_ALLOW_FLIGHT;
    as->flags = flags;
    as->userPermission = isOp() ? AS::PERMISSION_OPERATOR : AS::PERMISSION_NORMAL;
    sendPacket(as);
}
bool Player::batchDataPacket(const std::vector<uint8_t>& data) {
    (void)data;
    return true;
}
} // namespace cursestone