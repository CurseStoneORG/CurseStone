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
#include "world/World.h"
#include "world/Position.h"
#include "network/protocol/BlockEntityDataPacket.h"
#include "network/protocol/BlockEventPacket.h"
#include "network/protocol/LevelSoundEventPacket.h"
#include "network/protocol/UpdateBlockPacket.h"
#include "network/protocol/ContainerOpenPacket.h"
#include "network/protocol/ContainerClosePacket.h"
#include "network/protocol/ContainerSetContentPacket.h"
#include "network/protocol/ContainerSetSlotPacket.h"
#include "utils/CRaii.h"
#include "tile/Tile.h"
#include "tile/TileChest.h"
#include "tile/TileFurnace.h"
#include "tile/TileSign.h"
#include "inventory/FurnaceInventory.h"
#include "inventory/DoubleChestInventory.h"
#include "inventory/Inventory.h"
#include "event/EventManager.h"
#include "event/inventory/InventoryCloseEvent.h"
#include "event/inventory/InventoryOpenEvent.h"
#include "event/block/SignChangeEvent.h"
#include "nbt/NBT.h"
#include "nbt/tag/CompoundTag.h"
#include "utils/MainLogger.hpp"
#include <array>
#include <cstdlib>
#include <string>

namespace cursestone {

// ============================================================
// broadcastChestBlockEvent — the chest lid animation. The 1.1 client
// moves the chest lid ONLY off a BlockEventPacket aimed at the chest's
// block coordinates carrying the chest-lid event the reference servers
// put on the wire:
//   case1 = 1   ALWAYS — the chest-lid event id ("it's always 1 for a
//               chest", the reference ChestInventory)
//   case2 = 2   lid UP   (open)
//   case2 = 0   lid DOWN (close)
// Anything else is not a chest event and the client drops it — the
// old (case1 1 open / 0 close) reading sent case2=0 on open, which the
// client parsed as "zero viewers", so the lid never moved. This packet
// does NOT carry the open/close sounds: on the 1.1 client the block
// event moves the lid silently, and the sounds ride the 1.1.x sound
// event channel instead (SOUND_CHEST_OPEN / SOUND_CHEST_CLOSED, see
// the open and close paths below). Sent to everyone who tracks the
// chest's chunk (including the acting player), mirroring how the
// reference server spreads block events to chunk viewers.
// ============================================================
static void broadcastChestBlockEvent(cursestone::Player* actor,
                                     const cursestone::tile::TileChest& chest,
                                     bool open) {
    if (!actor || !actor->server())
        return;
    const auto& pos = chest.position();
    int32_t x = (int32_t)pos.x;
    int32_t y = (int32_t)pos.y;
    int32_t z = (int32_t)pos.z;

    auto pk = std::make_shared<network::protocol::BlockEventPacket>();
    pk->x = x;
    pk->y = y;
    pk->z = z;
    pk->case1 = 1;            // the chest-lid event id — always 1 for chests
    pk->case2 = open ? 2 : 0; // 2 = lid up (+ open sound), 0 = lid down (+ close sound)

    int32_t cx = x >> 4;
    int32_t cz = z >> 4;
    for (auto& viewer : actor->server()->playersSnapshotRef()) {
        if (!viewer)
            continue;
        if (viewer->getWorld() != actor->getWorld())
            continue;
        if (viewer.get() != actor && !viewer->canSeeBlock(cx, cz))
            continue;
        viewer->sendPacket(pk);
    }
}

// ============================================================
// openChestAt / closeOpenChest — the actual chest flow.
//
// TileChest is the single source of truth for the chest's contents
// (see TileChest.h). World::getTile/setTile is what makes the SAME
// TileChest instance come back every time this position is opened,
// instead of a fresh empty one — so items survive a close+reopen for
// as long as the process keeps running (not disk persistence yet, see
// the comment on World::getTile in World.h).
// ============================================================
void Player::openChestAt(int x, int y, int z) {
    auto* lvl = getWorld();
    if (!lvl)
        return;

    // Only one container open at a time per player (see openContainerWindow).
    // The furnace counts too: both windows share the single container window
    // id, and leaving open_furnace_ set would keep a half-open window whose
    // clicks the server can no longer route.
    if (open_chest_ || open_furnace_) {
        closeOpenChest();
    }

    // Reuse the existing TileChest at this position, or create one the
    // first time this chest is opened. World::getTile returns to
    // shared_ptr<tile::tile> (the base type — the registry can hold any
    // tile kind), so it needs to dynamic_cast back down to TileChest.
    // to null result after to non-null getTile() would mean to different
    // kind of tile-entity is registered at this position, which
    // shouldn't happen for to block we've just confirmed is block::CHEST,
    // but we guard it anyway rather than dereferencing to null pointer.
    std::shared_ptr<tile::TileChest> chest;
    auto existing = lvl->getTile(x, y, z);
    if (existing) {
        chest = std::dynamic_pointer_cast<tile::TileChest>(existing);
        if (!chest)
            return;
    } else {
        chest = std::make_shared<tile::TileChest>(
            cursestone::world::Position((double)x, (double)y, (double)z));
        lvl->setTile(x, y, z, chest);
    }

    // Vanilla double chest: when this half is paired, the open window is
    // the 54-slot InventoryLargeChest shared by BOTH halves (TileChest::
    // getOrCreateDouble caches one wrapper per pair), so opening from
    // either side yields the same slot space and the same co-viewer sync.
    std::shared_ptr<tile::TileChest> chestPair = chest->pairTile(lvl);
    std::shared_ptr<inventory::DoubleChestInventory> doubleInv;
    if (chestPair)
        doubleInv = tile::TileChest::getOrCreateDouble(chest, chestPair);
    std::shared_ptr<inventory::Inventory> openInv =
        doubleInv ? std::static_pointer_cast<inventory::Inventory>(doubleInv)
                  : chest->inventory();
    const int slotCount = openInv->getSize();

    // InventoryOpenEvent — a listener can cancel (e.g. zone protection,
    // a chest mid-trade) to block opening even though PlayerInteractEvent
    // already passed. Nothing is sent to the client and no viewer is
    // registered if this is cancelled.
    auto ev = event::EventManager::get().fire<event::inventory::InventoryOpenEvent>(openInv,
                                                                                    this);
    if (ev.isCancelled())
        return;

    chest->addViewer();
    open_chest_ = chest;
    open_double_ = doubleInv;
    openContainerWindow(); // sets container_window_id_ for every packet below

    // Reference open flow (the era reference 1.6.2, ContainerInventory::onOpen,
    // the server software that drove real 0.15.10 clients): ContainerOpen
    // followed by the content dump — nothing else in the batch. The tile
    // NBT is NOT re-sent here: it already reached this client through the
    // chunk stream (Player::sendChunkTiles) and the place-time spawn
    // (PlayerBlocks) — both halves of a paired chest included, the pair
    // tags (pairx/pairz) ride the same spawn compound. Re-sending a
    // BlockEntityData inside the open batch is off-reference and the
    // 0.15.10 client is observed to swallow the whole open while it is
    // there (no UI, no crash).
    auto op = std::make_shared<network::protocol::ContainerOpenPacket>();
    op->windowid = container_window_id_;
    op->type = network::protocol::ContainerOpenPacket::TYPE_CONTAINER;
    op->slots = (int16_t)slotCount;
    op->x = x;
    op->y = y;
    op->z = z;
    sendPacket(op);

    // Full slot dump so the client actually shows the contents. Can't
    // reuse BaseInventory::sendContents() — it hardcodes windowid=0
    // (correct for the player's own inventory, wrong here: it would
    // collide with SPECIAL_INVENTORY and get treated as a hotbar/main
    // inventory update instead of the chest window).
    auto content = std::make_shared<network::protocol::ContainerSetContentPacket>();
    content->windowid = container_window_id_;
    content->slots.reserve(slotCount);
    for (int i = 0; i < slotCount; ++i) {
        content->slots.push_back(openInv->getItem(i));
    }
    sendPacket(content);

    // Lid up AFTER the content dump. The reference servers queue the lid
    // event behind the open batch (addChunkPacket flush), so the client
    // binds the window first and processes the block event last. Vanilla
    // animates both halves of a double chest, driven by the combined
    // viewer count of the pair: the lid opens once per open session and
    // stays up while ANY player still holds either half open. The open
    // sound rides the 1.1.x sound event channel at the half that was
    // opened — one sound per open session, like the reference
    // ChestInventory::onOpen.
    if (chest->viewerCount() + (chestPair ? chestPair->viewerCount() : 0) == 1) {
        lvl->broadcastLevelSoundEvent((float)x + 0.5f, (float)y + 0.5f, (float)z + 0.5f,
                                      network::protocol::LevelSoundEventPacket::SOUND_CHEST_OPEN);
        broadcastChestBlockEvent(this, *chest, true);
        if (chestPair)
            broadcastChestBlockEvent(this, *chestPair, true);
    }

    if (srv_ && srv_->debugMode()) {
        utils::MainLogger::get().info("[CHEST] " + cfg_.username + " opened chest at " +
                                      std::to_string(x) + "," + std::to_string(y) + "," +
                                      std::to_string(z));
    }
}

// broadcastChestSlotToViewers / broadcastFurnaceSlotToViewers — the
// vanilla co-viewer sync for open containers. Every player who has the
// SAME tile instance open (World::getTile hands everyone the identical
// shared_ptr, so a shared_ptr compare is the viewer check) receives a
// ContainerSetSlotPacket with the slot's current content, built with
// THAT viewer's own window id — window ids are per-player, reusing the
// sender's would hit a window the viewer never opened. Without this the
// second viewer keeps the stale content and its next click silently
// overwrites the first viewer's change (the placed item then "returns"
// through the cursor buffer when someone closes the container).
void Player::broadcastChestSlotToViewers(int slot) {
    if (!srv_ || !open_chest_)
        return;
    // The slot space the click went through: the 54-slot double window
    // for paired chests, the plain 27-slot inventory otherwise.
    std::shared_ptr<inventory::Inventory> openInv =
        open_double_ ? std::static_pointer_cast<inventory::Inventory>(open_double_)
                     : open_chest_->inventory();
    if (slot < 0 || slot >= openInv->getSize())
        return;
    auto cur = openInv->getItem(slot);
    for (auto& other : srv_->playersSnapshotRef()) {
        if (!other || other.get() == this)
            continue;
        // Co-viewer match: for a double chest the pair is the shared
        // window instance, so viewers who opened the OTHER half are
        // included (their open_chest_ differs but open_double_ matches).
        if (open_double_) {
            if (other->open_double_ != open_double_)
                continue;
        } else if (other->open_chest_ != open_chest_) {
            continue;
        }
        auto pk = std::make_shared<network::protocol::ContainerSetSlotPacket>();
        pk->windowid = other->container_window_id_;
        pk->slot = (int16_t)slot;
        pk->hotbarSlot = (int16_t)slot;
        pk->itemId = (int16_t)cur.id;
        pk->itemCount = cur.count;
        pk->itemDamage = (int16_t)cur.meta;
        pk->itemNbt = cur.nbt;
        other->sendPacket(pk);
    }
}

void Player::broadcastFurnaceSlotToViewers(int slot) {
    if (!srv_ || !open_furnace_ || slot < 0 || slot >= open_furnace_->size())
        return;
    auto cur = open_furnace_->getItem(slot);
    for (auto& other : srv_->playersSnapshotRef()) {
        if (!other || other.get() == this)
            continue;
        if (other->open_furnace_ != open_furnace_)
            continue;
        auto pk = std::make_shared<network::protocol::ContainerSetSlotPacket>();
        pk->windowid = other->container_window_id_;
        pk->slot = (int16_t)slot;
        pk->hotbarSlot = (int16_t)slot;
        pk->itemId = (int16_t)cur.id;
        pk->itemCount = cur.count;
        pk->itemDamage = (int16_t)cur.meta;
        pk->itemNbt = cur.nbt;
        other->sendPacket(pk);
    }
}

void Player::closeOpenChest() {
    // Covers both containers (chest or furnace) — only ONE can be
    // open at a time, so it suffices to close whichever is set.
    if (open_chest_) {
        // InventoryCloseEvent fires for every window teardown (client close,
        // replaced window, disconnect) — chest-UI plugins react here. A
        // double-chest window hands the shared 54-slot wrapper to the event.
        auto openInv = open_double_
                           ? std::static_pointer_cast<inventory::Inventory>(open_double_)
                           : open_chest_->inventory();
        event::EventManager::get().fire<event::inventory::InventoryCloseEvent>(openInv, this);
        auto cp = std::make_shared<network::protocol::ContainerClosePacket>();
        cp->windowid = container_window_id_;
        sendPacket(cp);

        open_chest_->removeViewer();
        // Lid down + close sound, but only for the LAST viewer leaving:
        // with another player still inside, the chest stays visibly open.
        // Vanilla drives both halves of a double chest from the combined
        // viewer count of the pair, and the close sound rides the 1.1.x
        // sound event channel like the open sound.
        auto chestPair = open_chest_->pairTile(getWorld());
        if (open_chest_->viewerCount() + (chestPair ? chestPair->viewerCount() : 0) == 0) {
            const auto& cp = open_chest_->position();
            if (getWorld()) {
                getWorld()->broadcastLevelSoundEvent(
                    (float)cp.x + 0.5f, (float)cp.y + 0.5f, (float)cp.z + 0.5f,
                    network::protocol::LevelSoundEventPacket::SOUND_CHEST_CLOSED);
            }
            broadcastChestBlockEvent(this, *open_chest_, false);
            if (chestPair)
                broadcastChestBlockEvent(this, *chestPair, false);
        }
        open_chest_.reset();
    }
    open_double_.reset();
    if (open_furnace_) {
        event::EventManager::get().fire<event::inventory::InventoryCloseEvent>(
            std::static_pointer_cast<inventory::Inventory>(open_furnace_->inventory()), this);
        auto cp = std::make_shared<network::protocol::ContainerClosePacket>();
        cp->windowid = container_window_id_;
        sendPacket(cp);

        open_furnace_->removeViewer(this);
        open_furnace_.reset();
    }
    container_window_id_ = 0;
}

// openFurnaceAt — exact mirror of openChestAt for the furnace:
// TileFurnace made persistent via World::getTile/setTile, viewers for
// the progress of the tick, a furnace-type ContainerOpenPacket and a dump of
// the 3 slots (input / fuel / output).
void Player::openFurnaceAt(int x, int y, int z) {
    auto* lvl = getWorld();
    if (!lvl)
        return;

    // only one container open per player.
    if (open_chest_ || open_furnace_) {
        closeOpenChest();
    }

    std::shared_ptr<tile::TileFurnace> furnace;
    auto existing = lvl->getTile(x, y, z);
    if (existing) {
        furnace = std::dynamic_pointer_cast<tile::TileFurnace>(existing);
        if (!furnace)
            return; // another kind of tile at that position
    } else {
        furnace = std::make_shared<tile::TileFurnace>(
            cursestone::world::Position((double)x, (double)y, (double)z));
        lvl->setTile(x, y, z, furnace);
    }

    // InventoryOpenEvent — cancellable (region protection etc.), just
    // that in openChestAt(). The shared_ptr is owning: listeners may outlive
    // this call and must never dangle on the tile's inventory.
    auto ev = event::EventManager::get().fire<event::inventory::InventoryOpenEvent>(
        std::static_pointer_cast<inventory::Inventory>(furnace->inventory()), this);
    if (ev.isCancelled())
        return;

    furnace->addViewer(this);
    open_furnace_ = furnace;
    openContainerWindow(); // sets container_window_id_ for every packet below

    // Same reference flow as the chest: ContainerOpen + content dump only
    // (the era reference 1.6.2 ContainerInventory::onOpen — the server that
    // drove real 0.15.10 clients). The furnace tile NBT already reached
    // this client with the chunk stream (Player::sendChunkTiles) or the
    // place-time spawn (PlayerBlocks) — no BlockEntityData re-send inside
    // the open batch: it is the only deviation left from the reference
    // flow, and the client is observed to swallow the whole open while
    // it is there (no UI, no crash).
    auto op = std::make_shared<network::protocol::ContainerOpenPacket>();
    op->windowid = container_window_id_;
    // TYPE_FURNACE (2) — the only window type that draws the actual
    // furnace screen. The old type=0 fallback opened nothing (the client
    // binds the generic container window to the block actor at the coords
    // and refuses when that actor is not a chest), which is why tapping a
    // furnace never showed a UI. The historical type=2 abort was the
    // spawn compound, not the open record: the screen null-read its
    // BurnTime/CookTime and found no Items list to bind its container
    // model to. The full reference compound (BurnTime/CookTime/
    // BurnDuration/Items[]) now rides the chunk stream, so the screen
    // binds before the open record arrives — the reference flow works.
    op->type = network::protocol::ContainerOpenPacket::TYPE_FURNACE;
    op->slots = 3;
    op->x = x;
    op->y = y;
    op->z = z;
    sendPacket(op);

    // dump complete of the 3 slots — same motivo that the chest:
    // BaseInventory::sendContents() hardcodea windowid=0.
    auto content = std::make_shared<network::protocol::ContainerSetContentPacket>();
    content->windowid = container_window_id_;
    content->slots.reserve(3);
    for (int i = 0; i < 3; ++i)
        content->slots.push_back(furnace->getItem(i));
    sendPacket(content);

    // NO immediate ContainerSetData here: the reference server pushes
    // furnace progress only from the tile update tick, in a batch the
    // client processes after the window is fully open. Firing the
    // property packets inside the same open batch is off-reference and
    // the tile tick delivers fresh values one tick later anyway.

    if (srv_ && srv_->debugMode()) {
        utils::MainLogger::get().info("[FURNACE] " + cfg_.username + " opened furnace at " +
                                      std::to_string(x) + "," + std::to_string(y) + "," +
                                      std::to_string(z));
    }
}

// ============================================================
// openContainerWindow — assign the next window id to the container this
// player just opened and return it.
//
// The reference server hands container ids out from 2 upward in to cycle
// (player::addWindow: max(2, ++windowCnt % 99)), because 0 is the
// client's own inventory and 0x78/0x79/0x7a are armor/creative/hotbar.
// We copy that range exactly: the old fixed id 1 is never sent by the
// reference server and the client can refuse to open to window it does
// not recognise.
// ============================================================
uint8_t Player::openContainerWindow() {
    container_window_id_ = next_container_window_id_;
    next_container_window_id_ =
        (next_container_window_id_ >= 98) ? 2 : (uint8_t)(next_container_window_id_ + 1);
    return container_window_id_;
}

// ============================================================
// handleSignEdit — port of the era reference player::handleDataPacket case
// BLOCK_ENTITY_DATA_PACKET (protocol 84): sign editing.
//   - rejects edits to more than 100 blocks away;
//   - requires the tile to be a Sign and the NBT "id" to be "Sign";
//   - only the creator (the player's UUID) can edit;
//   - fires SignChangeEvent (cancellable) and applies the lines.
// ============================================================
void Player::handleSignEdit(network::protocol::BlockEntityDataPacket& pk) {
    if (!spawned() || !srv_)
        return;
    world::World* lvl = getWorld();
    if (!lvl)
        return;

    double dx = (double)pk.x - pos_.x;
    double dy = (double)pk.y - pos_.y;
    double dz = (double)pk.z - pos_.z;
    if (dx * dx + dy * dy + dz * dz > 10000.0)
        return;

    auto tile = lvl->getTile(pk.x, pk.y, pk.z);
    auto sign = std::dynamic_pointer_cast<tile::TileSign>(tile);
    if (!sign)
        return;
    if (pk.namedtag.empty())
        return;

    // The 1.1.x client serializes this compound in the network flavor
    // (varint name/string lengths, fixed-width little-endian scalars).
    utils::TagGuard root(cursestone::nbt::read_network(pk.namedtag.data(), pk.namedtag.size()));
    if (!root)
        return;

    std::string id = cursestone::nbt::get_string(root.get(), "id", "");
    if (id != "Sign")
        return;

    std::array<std::string, 4> lines = {cursestone::nbt::get_string(root.get(), "Text1", ""),
                                        cursestone::nbt::get_string(root.get(), "Text2", ""),
                                        cursestone::nbt::get_string(root.get(), "Text3", ""),
                                        cursestone::nbt::get_string(root.get(), "Text4", "")};

    // The era reference compares the Creator against the server-side tile NBT
    // (the sign's stored creator), not against the packet — the client never
    // sends the Creator in its BlockEntityData, so reading it
    // from the packet would cancel every edit. The owner is whoever
    // placed the
    // sign (player::handleBlockPlace sets the tile's Creator).
    auto ev = event::EventManager::get().fire<event::block::SignChangeEvent>(pk.x, pk.y, pk.z, this,
                                                                             lines);
    const std::string& creator = sign->creator();
    if (creator.empty() || creator != cfg_.uuid)
        ev.setCancelled(true);
    if (ev.isCancelled()) {
        // The era reference: spawnTo(player) — forwards the sign's current NBT
        // to the editor to revert the text the client already showed.
        sendBlockEntityData(pk.x, pk.y, pk.z, *sign, this);
        return;
    }

    for (int i = 0; i < 4; ++i)
        sign->setLine(i, ev.getLine(i));
    // The era reference: Sign::setText() ends in spawnToAll() — the sign
    // is re-spawned to all its viewers so they see the new text without
    // reloading the chunk.
    sendBlockEntityData(pk.x, pk.y, pk.z, *sign, nullptr);
}

// ============================================================
// sendBlockEntityData — serializes a tile's NBT and sends it as a
// BlockEntityDataPacket. `only` selects a single recipient
// (the era reference tile::spawnTo), or everyone tracking the chunk
// (the era reference tile::spawnToAll). Reusable by any block entity.
// ============================================================
void Player::sendBlockEntityData(int32_t x, int32_t y, int32_t z, tile::Tile& t, Player* only) {
    if (!srv_)
        return;

    utils::TagGuard tag(new cursestone::nbt::CompoundTag());
    if (!tag)
        return;
    // Client compound, not the disk compound: tiles whose client reads
    // different keys than the save format (furnace BurnTime/CookTime)
    // override writeSpawnNBT — sending the disk layout instead is what
    // crashed the client on furnace open.
    t.writeSpawnNBT(tag.get());
    std::vector<uint8_t> bbuf;
    cursestone::nbt::write_network(tag.get(), bbuf);
    if (bbuf.empty())
        return;

    auto pk = std::make_shared<network::protocol::BlockEntityDataPacket>();
    pk->x = x;
    pk->y = y;
    pk->z = z;
    pk->namedtag.assign(bbuf.begin(), bbuf.end());

    if (only) {
        only->sendPacket(pk);
        return;
    }

    int32_t cx = x >> 4;
    int32_t cz = z >> 4;
    for (auto& other : srv_->playersSnapshotRef()) {
        if (!other)
            continue;
        if (other->getWorld() != getWorld())
            continue; // same world
        if (other.get() == this || other->canSeeBlock(cx, cz)) {
            other->sendPacket(pk);
        }
    }
}

// ============================================================
// sendTileBlockUpdate — the WorldEdit-route block write for one tile
// cell (chest, furnace): the SAME UpdateBlockPacket broadcastBlockUpdate
// builds for world.setBlock (live grid id + meta, FLAG_ALL_PRIORITY),
// pushed on the chunk stream so it is processed after the cell's chunk
// and before the tile NBT that follows it. The 0.15 client auto-creates
// the block actor from a block update — the /we set 54:0 and /we set
// 61:0 paths that render and open on the real device — while a
// BlockEntityData alone can only refresh an actor the client already
// holds. Pure wire announcement: no tile is created, moved or emptied;
// the TileChest/TileFurnace (official constructors) and their contents
// stay exactly as the hydration built them.
// ============================================================
void Player::sendTileBlockUpdate(int32_t x, int32_t y, int32_t z) {
    if (y < 0 || y > 255)
        return;
    auto* lvl = getWorld();
    if (!lvl)
        return;

    auto ubp = std::make_shared<network::protocol::UpdateBlockPacket>();
    ubp->x = x;
    ubp->z = z;
    ubp->y = (uint8_t)y;
    // The LIVE grid state — same reads broadcastBlockUpdate does, so this
    // packet is byte-identical to what a /we set 54:0 at this cell sends.
    ubp->blockId = lvl->getBlockId(x, y, z);
    ubp->blockData = lvl->getBlockData(x, y, z);
    ubp->flags = network::protocol::UpdateBlockPacket::FLAG_ALL_PRIORITY;
    if (ubp->blockId == 0)
        return; // Nothing to bind an actor against (cell already air).
    std::vector<uint8_t> body;
    ubp->writePacket(body);
    if (body.empty())
        return;
    // Chunk stream, not the caller-flag table: an UpdateBlock announced
    // beside its tile must be ordered AFTER the chunk payload that gave
    // the cell its block, on the same RELIABLE_ORDERED channel.
    sendEncodedBodyOnStream(std::move(body), ubp->pid(),
                            network::WireStream::ChunkOrdered);
}
} // namespace cursestone
