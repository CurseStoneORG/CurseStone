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
// TileFurnace.cpp — full furnace (reference Tile/Furnace): consumes
// fuel, smelts the input through CraftingManager, writes the result to
// slot 2 and syncs progress/content with the client while anyone is
// viewing it.
#include "TileFurnace.h"
#include "event/EventManager.h"
#include "event/inventory/FurnaceBurnEvent.h"
#include "event/inventory/FurnaceSmeltEvent.h"
#include "Player.h"
#include "inventory/FurnaceInventory.h"
#include "inventory/CraftingManager.h"
#include "world/World.h"
#include "block/BlockIds.h"
#include "network/protocol/UpdateBlockPacket.h"
#include "Server.h"
#include "network/protocol/ContainerSetContentPacket.h"
#include "network/protocol/ContainerSetDataPacket.h"
#include "nbt/tag/CompoundTag.h"
#include "nbt/tag/ListTag.h"
#include "item/ItemNbt.h"
#include "utils/CRaii.h"
#include <algorithm>
namespace cursestone::tile {
TileFurnace::TileFurnace(cursestone::world::Position pos,
                         const cursestone::inventory::CraftingManager* recipes)
    : Tile("Furnace", pos), recipes_(recipes),
      inv_(std::make_shared<cursestone::inventory::FurnaceInventory>()) {
}
TileFurnace::~TileFurnace() = default;
void TileFurnace::setItem(int slot, const cursestone::item::ItemStack& it) {
    if (slot < 0 || slot >= 3)
        return;
    inv_->setItem(slot, it);
    dirty_ = true;
}
cursestone::item::ItemStack TileFurnace::getItem(int slot) const {
    if (slot < 0 || slot >= 3)
        return cursestone::item::ItemStack::EMPTY();
    return inv_->getItem(slot);
}
void TileFurnace::removeItem(int slot) {
    if (slot < 0 || slot >= 3)
        return;
    inv_->clear(slot);
    dirty_ = true;
}
void TileFurnace::addViewer(void* player) {
    if (player && std::find(viewers_.begin(), viewers_.end(), player) == viewers_.end())
        viewers_.push_back(player);
}
void TileFurnace::removeViewer(void* player) {
    viewers_.erase(std::remove(viewers_.begin(), viewers_.end(), player), viewers_.end());
}
// ============================================================
// Fuel — valores vanilla del servidor de referencia/la referencia de la era (Fuel).
// MCPE 0.15 note: lava bucket = id 327 (ItemIds::LAVA_BUCKET); empty
// bucket = 325. Lava fuel lasts 20000 ticks and leaves an empty bucket
// in the fuel slot when consumed.
// ============================================================
namespace {
constexpr int COAL_BURN = 1600;         // coal/charcoal (id 263, any meta)
constexpr int LAVA_BUCKET_BURN = 20000; // lava bucket (id 327)
constexpr int BLAZE_ROD_BURN = 2400;    // blaze rod (id 369)
constexpr int SAPLING_BURN = 100;       // sapling (id 6, any meta)
} // namespace

int TileFurnace::fuelBurnTicks(uint16_t id) {
    switch (id) {
    case 263:
        return COAL_BURN;
    case 327:
        return LAVA_BUCKET_BURN;
    case 369:
        return BLAZE_ROD_BURN;
    case 6:
        return SAPLING_BURN;
    default:
        return 0;
    }
}
// ============================================================
// Smelting — delegated to CraftingManager (RECIPE_FURNACE recipes).
// ============================================================
bool TileFurnace::smeltResult(const cursestone::item::ItemStack& in,
                              cursestone::item::ItemStack& out) const {
    const cursestone::inventory::CraftingManager* mgr = recipes_;
    if (!mgr)
        mgr = cursestone::Server::getInstance().craftingManager();
    if (!mgr || in.isEmpty())
        return false;
    const inventory::Recipe* r = mgr->matchFurnaceWithMeta(in.id, in.meta);
    if (!r)
        r = mgr->matchFurnace(in.id);
    if (!r)
        return false;
    out = r->result();
    if (out.count <= 0)
        out.count = 1;
    return true;
}

// setFlame — el fuego se ve cambiando el bloque (vanilla: 61 apagado /
// 62 encendido), no solo la barra de la UI. El cambio de id se hace en
// el World (sin broadcast) y el UpdateBlock solo se manda si el bloque
// actually changed.
void TileFurnace::setFlame(bool lit) {
    if (lit == lit_)
        return;
    lit_ = lit;
    const int x = (int)pos_.x, y = (int)pos_.y, z = (int)pos_.z;
    auto* lvl = cursestone::Server::getInstance().getDefaultWorld();
    if (!lvl)
        return;
    if (!lvl->setFurnaceFlame(x, y, z, lit))
        return;
    auto pk = std::make_shared<network::protocol::UpdateBlockPacket>();
    pk->x = x;
    pk->y = (uint8_t)y;
    pk->z = z;
    pk->blockId =
        lit ? (uint16_t)cursestone::block::BURNING_FURNACE : (uint16_t)cursestone::block::FURNACE;
    pk->blockData = lvl->getBlockData(x, y, z);
    pk->flags = network::protocol::UpdateBlockPacket::FLAG_ALL_PRIORITY;
    for (auto& p : cursestone::Server::getInstance().playersSnapshotRef())
        if (p && p->canSeeBlock(x >> 4, z >> 4))
            p->sendPacket(pk);
}
// ============================================================
// tick — the heart of the furnace.
// ============================================================
void TileFurnace::tick(uint64_t) {
    auto input = inv_->getItem(SLOT_INPUT);
    auto fuel = inv_->getItem(SLOT_FUEL);
    auto result = inv_->getItem(SLOT_RESULT);
    cursestone::item::ItemStack smelted;
    const bool canSmelt =
        !input.isEmpty() && smeltResult(input, smelted) &&
        (result.isEmpty() || (result.id == smelted.id && result.meta == smelted.meta &&
                              result.count + smelted.count <= 64));
    if (burn_time_ > 0) {
        --burn_time_;
    }
    // La llama del bloque sigue al fuego real.
    setFlame(burn_time_ > 0);
    // Encender fuel si: no hay burn activo, se puede fundir, y hay
    // fuel consumible (the reference server: checkUsedFuel).
    if (burn_time_ <= 0 && canSmelt && !fuel.isEmpty()) {
        int ticks = fuelBurnTicks(fuel.id);
        if (ticks > 0) {
            // Cancellable ignition (F4): cancelling leaves the furnace
            // unlit and the fuel stack untouched this tick.
            {
                const auto& p = position();
                event::inventory::FurnaceBurnEvent bev(
                    inv_, (int32_t)p.x, (int32_t)p.y, (int32_t)p.z, (int32_t)fuel.id, ticks);
                event::EventManager::get().call(bev);
                if (bev.isCancelled())
                    return;
            }
            burn_time_ = ticks;
            max_burn_time_ = ticks;
            fuel.count -= 1;
            if (fuel.count <= 0) {
                // A lava bucket leaves an empty bucket behind
                // (reference Furnace: "checkUsedFuel").
                if (fuel.id == 327) {
                    fuel.id = 325;
                    fuel.count = 1;
                    inv_->setItem(SLOT_FUEL, fuel);
                } else {
                    inv_->setItem(SLOT_FUEL, cursestone::item::ItemStack::EMPTY());
                }
            } else {
                inv_->setItem(SLOT_FUEL, fuel);
            }
            dirty_ = true;
        }
    }
    // The smelting itself.
    if (burn_time_ > 0 && canSmelt) {
        ++cook_time_;
        if (cook_time_ >= maxCookTime()) {
            // Cancellable smelt (F4): cancelling consumes nothing and the
            // cook timer restarts from zero.
            {
                const auto& p = position();
                event::inventory::FurnaceSmeltEvent sev(
                    inv_, (int32_t)p.x, (int32_t)p.y, (int32_t)p.z, (int32_t)input.id,
                    (int32_t)input.meta, (int32_t)smelted.id, (int32_t)smelted.meta,
                    (int32_t)smelted.count);
                event::EventManager::get().call(sev);
                if (sev.isCancelled()) {
                    cook_time_ = 0;
                    dirty_ = true;
                    return;
                }
            }
            cook_time_ = 0;
            // 1 input → 1 result (the reference server: onContentsChange).
            input.count -= 1;
            if (input.count <= 0)
                input = cursestone::item::ItemStack::EMPTY();
            inv_->setItem(SLOT_INPUT, input);
            if (result.isEmpty()) {
                result = smelted;
            } else {
                result.count += smelted.count;
            }
            inv_->setItem(SLOT_RESULT, result);
            dirty_inventory_ = true;
            dirty_ = true;
        }
    } else {
        cook_time_ = 0;
    }
    // Resend content only when it changed and viewers exist.
    if (dirty_inventory_ && !viewers_.empty()) {
        auto content = std::make_shared<network::protocol::ContainerSetContentPacket>();
        content->slots.resize(3);
        for (int i = 0; i < 3; ++i)
            content->slots[i] = inv_->getItem(i);
        for (void* v : viewers_) {
            // v is a Player* — the static cast is valid because only
            // Player::openFurnaceAt registers viewers. sendPacket is
            // virtual via Player.
            auto* p = static_cast<cursestone::Player*>(v);
            content->windowid = p->containerWindowId();
            p->sendPacket(content);
        }
    }
    dirty_inventory_ = false;
    // Progreso de UI — solo mientras el fuego está vivo, como el tile
    // de referencia: su Level solo re-tickea los tiles cuyo update
    // devuelve true, así que un horno apagado sale de la lista y deja
    // de mandar 0x2D. Repetir (0,0) cada tick sobre la ventana abierta
    // es un flood de ~40 paquetes/s que el cliente 0.15.10 procesa
    // hasta morir (el crash del horno de aldea). Al apagarse se manda
    // UN par final en ceros para que la UI se reinicie y después
    // silencio hasta que vuelva a arder.
    if (burn_time_ > 0 || progress_active_)
        sendProgressToViewers();
}
void TileFurnace::sendProgressToViewers() {
    // Los viewers son Player* crudos: un jugador puede desconectarse
    // (window cerrado via closeOpenChest en Player::close) sin que este
    // tile lo sepa — filtrar muertos antes de mandar nada.
    viewers_.erase(std::remove_if(viewers_.begin(), viewers_.end(),
                                  [](void* v) {
                                      auto* p = static_cast<cursestone::Player*>(v);
                                      return !p || !p->isConnected();
                                  }),
                   viewers_.end());
    if (viewers_.empty())
        return;

    const int cook = std::clamp(cook_time_, 0, 200);
    const int fuel =
        max_burn_time_ > 0 ? std::clamp((burn_time_ * 200) / max_burn_time_, 0, 200) : 0;
    // Silencio mientras nada se haya movido desde el ultimo envio: el
    // tile de referencia solo emite valores que acaban de cambiar, asi
    // que un horno idle no genera trafico aunque alguien lo mire.
    if (progress_active_ && cook == last_sent_cook_ && fuel == last_sent_fuel_)
        return;
    progress_active_ = true;
    last_sent_cook_ = cook;
    last_sent_fuel_ = fuel;

    auto pk = std::make_shared<network::protocol::ContainerSetDataPacket>();
    pk->property = network::protocol::ContainerSetDataPacket::PROPERTY_FURNACE_TICKS;
    pk->value = cook;
    auto pk2 = std::make_shared<network::protocol::ContainerSetDataPacket>();
    pk2->property = network::protocol::ContainerSetDataPacket::PROPERTY_FURNACE_FUEL;
    pk2->value = fuel;
    // Un paquete por viewer: cada jugador tiene SU propio window id de
    // contenedor (Player::openContainerWindow), asi que un paquete
    // compartido llevaria el id equivocado al segundo que mire. Como el
    // servidor de referencia, saltar cualquier viewer sin window real
    // (>0): un 0x2D con windowid 0 aplicaria propiedades de horno sobre
    // la ventana de inventario propia del cliente.
    for (void* v : viewers_) {
        auto* p = static_cast<cursestone::Player*>(v);
        if (p->containerWindowId() == 0)
            continue;
        pk->windowid = p->containerWindowId();
        p->sendPacket(pk);
        pk2->windowid = p->containerWindowId();
        p->sendPacket(pk2);
    }
}
// ============================================================
// Persistencia — formato legacy de la referencia de la era {BurnDuration, BurnTicks,
// CookTicks, Items:[{Slot,id,Damage,Count}]}.
// ============================================================
void TileFurnace::writeNBT(cursestone::nbt::Tag* tag) const {
    if (!tag)
        return;
    Tile::writeNBT(tag); // id/x/y/z
    cursestone::nbt::set_short(tag, "BurnDuration", static_cast<int16_t>(max_burn_time_));
    cursestone::nbt::set_short(tag, "BurnTicks", static_cast<int16_t>(burn_time_));
    cursestone::nbt::set_short(tag, "CookTicks", static_cast<int16_t>(cook_time_));
    utils::TagGuard items(new cursestone::nbt::ListTag("Items", cursestone::nbt::TAG_COMPOUND));
    if (!items)
        return;
    for (int slot = 0; slot < 3; ++slot) {
        auto stack = inv_->getItem(slot);
        if (stack.isEmpty())
            continue;
        utils::TagGuard entry(new cursestone::nbt::CompoundTag());
        if (!entry)
            continue;
        cursestone::nbt::set_byte(entry.get(), "Slot", static_cast<int8_t>(slot));
        item::itemStackToNbt(stack, entry.get());
        if (cursestone::nbt::append(items.get(), entry.get()))
            entry.release();
    }
    if (cursestone::nbt::set(tag, "Items", items.get()))
        items.release();
}
// ============================================================
// Client spawn compound — FULL furnace NBT, the era reference
// reference layout: id/x/y/z + BurnTime + CookTime + BurnDuration +
// Items[] (+CustomName when the tile has one). The 0.15.10 furnace
// screen binds BurnTime/CookTime when the BlockEntityData lands (a
// compound without them is a null read inside the client and takes the
// game down the moment the window opens — the village-furnace crash)
// and the screen's container model needs the Items list to exist at
// bind time: without it the window silently refuses to open and the
// block just sits there no matter how long the player taps it. The
// pure disk spellings BurnTicks/CookTicks stay off the wire — the
// client only knows the BurnTime/CookTime names.
// ============================================================
void TileFurnace::writeSpawnNBT(cursestone::nbt::Tag* tag) const {
    if (!tag)
        return;
    Tile::writeNBT(tag); // id/x/y/z
    cursestone::nbt::set_short(tag, "BurnTime", static_cast<int16_t>(burn_time_));
    cursestone::nbt::set_short(tag, "CookTime", static_cast<int16_t>(cook_time_));
    cursestone::nbt::set_short(tag, "BurnDuration", static_cast<int16_t>(max_burn_time_));
    utils::TagGuard items(new cursestone::nbt::ListTag("Items", cursestone::nbt::TAG_COMPOUND));
    if (items) {
        for (int slot = 0; slot < 3; ++slot) {
            auto stack = inv_->getItem(slot);
            if (stack.isEmpty())
                continue;
            utils::TagGuard entry(new cursestone::nbt::CompoundTag());
            if (!entry)
                continue;
            cursestone::nbt::set_byte(entry.get(), "Slot", static_cast<int8_t>(slot));
            item::itemStackToNbt(stack, entry.get());
            if (cursestone::nbt::append(items.get(), entry.get()))
                entry.release();
        }
        if (cursestone::nbt::set(tag, "Items", items.get()))
            items.release();
    }
    if (!getName().empty())
        cursestone::nbt::set_string(tag, "CustomName", getName().c_str());
}
void TileFurnace::readNBT(const cursestone::nbt::Tag* tag) {
    if (!tag)
        return;
    Tile::readNBT(tag);
    burn_time_ = cursestone::nbt::get_short(tag, "BurnTicks", 0);
    max_burn_time_ = cursestone::nbt::get_short(tag, "BurnDuration", 0);
    cook_time_ = cursestone::nbt::get_short(tag, "CookTicks", 0);
    const cursestone::nbt::Tag* items = cursestone::nbt::get(tag, "Items");
    if (!items || cursestone::nbt::type_of(items) != cursestone::nbt::TAG_LIST)
        return;
    size_t count = cursestone::nbt::size(items);
    for (size_t i = 0; i < count; ++i) {
        const cursestone::nbt::Tag* entry = cursestone::nbt::at(items, i);
        if (!entry || cursestone::nbt::type_of(entry) != cursestone::nbt::TAG_COMPOUND)
            continue;
        int slot = cursestone::nbt::get_byte(entry, "Slot", -1);
        if (slot < 0 || slot >= 3)
            continue;
        // id / Count / Damage + enchantments, shared with every other
        // container (src/item/ItemNbt.h) — a smelted/kept enchanted item
        // now survives a restart like it does in a chest.
        item::ItemStack stack;
        if (!item::itemStackFromNbt(entry, stack))
            continue;
        inv_->setItem(slot, stack);
    }
    dirty_ = false;
}
} // namespace
