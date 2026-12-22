// SPDX-License-Identifier: LGPL-3.0-or-later
/*
 _____                     _____ _
/  __ \                   /  ___| |
| |   | | | '__/ __|/ _ \`--. \ __/ _ \| '_ \ /  ___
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
// CApiServer — the CsServerApi table and the trampolines behind it. See
// CApiServer.h for the handle and ownership model.
#include "plugin/backends/sdk/CApiServer.h"
#include "CurseStone.h" // CURSESTONE_API — the table's versionMajor/versionMinor
#include "Player.h"
#include "Server.h"
#include "command/Command.h"
#include "command/CommandMap.h"
#include "cursestone/Logger.h"
#include "event/Cancellable.h"
#include "event/EventManager.h"
#include "event/EventPriority.h"
#include "event/block/BlockBreakEvent.h"
#include "event/block/BlockPlaceEvent.h"
#include "event/entity/EntityDamageEvent.h"
#include "event/player/PlayerChatEvent.h"
#include "event/player/PlayerJoinEvent.h"
#include "event/player/PlayerQuitEvent.h"
#include "item/ItemDurability.h"
#include "plugin/PluginManager.h"
#include "plugin/api/BindRuntime.h" // plugin::Handles<T> — the generation registry
#include "plugin/backends/sdk/SdkPlugin.h"
#include "scheduler/CallbackTask.h"
#include "scheduler/ServerScheduler.h"
#include "utils/MainLogger.hpp"
#include "world/World.h"
#include <cstddef>
#include <cstring>
#include <exception>
#include <type_traits>

namespace cursestone::plugin {

namespace {

utils::MainLogger& log() {
    return utils::MainLogger::get();
}

// ---- versioned table header -------------------------------------------------

// CURSESTONE_API is a "major.minor.patch" string literal; the table
// carries the major/minor pair plugins compare against.
constexpr uint32_t csApiField(const char* s) {
    uint32_t v = 0;
    for (; *s && *s != '.'; ++s)
        v = v * 10 + static_cast<uint32_t>(*s - '0');
    return v;
}

constexpr uint32_t csApiMajor(const char* s) {
    return csApiField(s);
}

constexpr uint32_t csApiMinor(const char* s) {
    while (*s && *s != '.')
        ++s;
    if (*s)
        ++s;
    return csApiField(s);
}

// ---- dispatch-scoped event handle -------------------------------------------

// The CsEvent* a plugin callback receives during dispatch. The typed
// thunks below are captured per event type, so cancel()/isCancelled()
// reach the real event object without the callback knowing its C++
// type. Pointers stay valid only for the dispatch that passed them.
struct CsEventRef {
    void* event;
    void (*cancel)(void* event);
    int (*isCancelled)(void* event);
};

// ---- invocation-scoped command sender ---------------------------------------

// The CsCommandSender* a command callback receives. CommandSender*
// cannot be kept (the console sender is a CommandReader thread local),
// so the dispatch copies what a reply needs: the sender name and
// whether it was the console. Valid only inside the callback.
struct CsSenderRef {
    std::string name;
    bool isConsole;
};

void replyToSender(const CsSenderRef& sender, const char* message) {
    if (sender.isConsole) {
        // The console "reply" goes to the log, like the Lua surface.
        log().info(message);
        return;
    }
    Player* p = Server::getInstance().getPlayerExact(sender.name);
    if (p)
        p->sendMessage(message);
}

// ---- generic trampoline helpers ---------------------------------------------

// Resolves the context behind a CsPlugin* handle. The server creates it
// and hands it out, so a null owner is the only invalid state.
CApiContext* contextOf(CsPlugin* plugin) {
    return reinterpret_cast<CApiContext*>(plugin);
}

// Validates one handle box against the object's CURRENT generation: a
// player that quit or a world that unloaded bumped its generation in
// the shared registry, so every box recorded earlier reads as expired.
template <typename T>
T* liveObject(CsHandleBox<T>* box) {
    if (!box || !box->raw)
        return nullptr;
    if (plugin::Handles<T>::get().generation(box->raw) != box->generation)
        return nullptr;
    return box->raw;
}

uint32_t copyString(const std::string& value, char* out, uint32_t cap) {
    if (cap > 0 && out) {
        uint32_t n = cap - 1;
        if (n > value.size())
            n = static_cast<uint32_t>(value.size());
        if (n > 0)
            std::memcpy(out, value.data(), n);
        out[n] = '\0';
    }
    return static_cast<uint32_t>(value.size());
}

// ---- event subscription -----------------------------------------------------

// One listener registration per accepted event name. The dispatch
// lambda wraps the event into a CsEventRef typed for Ev, so cancel and
// cancellation state reach the plugin without exposing C++ types.
template <typename Ev>
uint64_t listenCEvent(CApiContext* ctx, void (*callback)(CsEvent*, void*), void* userData,
                      event::EventPriority priority, bool ignoreCancelled) {
    return event::EventManager::get().listen<Ev>(
        ctx,
        [ctx, callback, userData](Ev& ev) {
            if (!ctx->owner()->isEnabled())
                return;
            CsEventRef ref;
            ref.event = &ev;
            if constexpr (std::is_base_of_v<event::Cancellable, Ev>) {
                ref.cancel = +[](void* e) {
                    static_cast<Ev*>(e)->setCancelled(true);
                };
                ref.isCancelled = +[](void* e) -> int {
                    return static_cast<Ev*>(e)->isCancelled() ? 1 : 0;
                };
            } else {
                // Non-cancellable event types: cancel() is a no-op and
                // isCancelled() stays false.
                ref.cancel = nullptr;
                ref.isCancelled = +[](void*) -> int {
                    return 0;
                };
            }
            try {
                callback(reinterpret_cast<CsEvent*>(&ref), userData);
            } catch (const std::exception& e) {
                log().warn("[" + ctx->name() + "] event callback threw an exception: " + e.what());
            } catch (...) {
                log().warn("[" + ctx->name() + "] event callback threw an unknown exception");
            }
        },
        priority, ignoreCancelled);
}

uint64_t subscribeByName(CApiContext* ctx, const char* type, event::EventPriority priority,
                         bool ignoreCancelled, void (*callback)(CsEvent*, void*), void* userData) {
    const std::string name = type ? type : "";
    if (name == "PlayerJoin")
        return listenCEvent<event::player::PlayerJoinEvent>(ctx, callback, userData, priority,
                                                            ignoreCancelled);
    if (name == "PlayerQuit")
        return listenCEvent<event::player::PlayerQuitEvent>(ctx, callback, userData, priority,
                                                            ignoreCancelled);
    if (name == "PlayerChat")
        return listenCEvent<event::player::PlayerChatEvent>(ctx, callback, userData, priority,
                                                            ignoreCancelled);
    if (name == "BlockBreak")
        return listenCEvent<event::block::BlockBreakEvent>(ctx, callback, userData, priority,
                                                           ignoreCancelled);
    if (name == "BlockPlace")
        return listenCEvent<event::block::BlockPlaceEvent>(ctx, callback, userData, priority,
                                                           ignoreCancelled);
    if (name == "EntityDamage")
        return listenCEvent<event::entity::EntityDamageEvent>(ctx, callback, userData, priority,
                                                              ignoreCancelled);
    return 0; // unknown event type
}

// ---- plugin-owned command ----------------------------------------------------

// The command a C plugin registers. Like the Lua backend, execute()
// never runs plugin code directly: it can fire on the CommandReader
// thread (console), so the sender data is copied and the callback is
// deferred to the next tick, on the main thread.
class CApiCommand : public Command {
  public:
    using ExecuteFn = void (*)(CsCommandSender* sender, const char* args, void* userData);

    CApiCommand(SdkPlugin* owner, std::string name, std::string description, ExecuteFn fn,
                void* userData)
        : Command(std::move(name), std::move(description), "", ""), owner_(owner), fn_(fn),
          userData_(userData) {
    }

    // Owner for SimpleCommandMap::unregisterByOwner: the plugin's
    // PluginBase pointer, the same tag PluginManager cleans up by.
    void* owner() const override {
        return owner_;
    }

    bool execute(CommandSender* sender, const std::string&,
                 const std::vector<std::string>& args) override {
        std::string senderName = sender->getName();
        bool isConsole = (senderName == "CONSOLE");
        if (!owner_->isEnabled()) {
            sender->sendMessage("That plugin is disabled.");
            return true;
        }
        std::string joined;
        for (const std::string& a : args) {
            if (!joined.empty())
                joined += ' ';
            joined += a;
        }
        std::string pluginName = owner_->name();
        ExecuteFn fn = fn_;
        void* userData = userData_;
        auto task = std::make_shared<scheduler::CallbackTask>([pluginName, fn, userData, senderName,
                                                               isConsole, joined]() {
            // Re-resolve the plugin by name: between dispatch and this
            // tick a /plugins reload may have destroyed the context the
            // captured fn and userData belong to.
            auto* base = PluginManager::get().find(pluginName);
            auto* sdk = base ? dynamic_cast<SdkPlugin*>(base) : nullptr;
            if (!sdk || !sdk->isEnabled())
                return;
            CsSenderRef ref{senderName, isConsole};
            try {
                fn(reinterpret_cast<CsCommandSender*>(&ref), joined.c_str(), userData);
            } catch (const std::exception& e) {
                log().warn("[" + pluginName + "] command callback threw an exception: " + e.what());
            } catch (...) {
                log().warn("[" + pluginName + "] command callback threw an unknown exception");
            }
        });
        scheduler::ServerScheduler::get().scheduleSync(std::move(task), 0, 0);
        return true;
    }

  private:
    SdkPlugin* owner_;
    ExecuteFn fn_;
    void* userData_;
};

} // namespace

// ---- CApiContext -------------------------------------------------------------

CApiContext::CApiContext(SdkPlugin* owner, std::string name)
    : owner_(owner), name_(std::move(name)), logger_(std::make_unique<cs::Logger>(name_.c_str())) {
}

CApiContext::~CApiContext() = default;

CApiEntryResult CApiContext::invokeEntry(void* entrySym) {
    if (!entrySym)
        return CApiEntryResult::Failed;
    using EntryFn = int (*)(const CsServerApi*, CsPlugin*, CsPluginCallbacks*);
    auto entry = reinterpret_cast<EntryFn>(entrySym);
    cb_ = CsPluginCallbacks{};
    cb_.size = sizeof(CsPluginCallbacks);
    try {
        return entry(cApiServerTable(), reinterpret_cast<CsPlugin*>(this), &cb_) == 1
                   ? CApiEntryResult::Accepted
                   : CApiEntryResult::MajorMismatch;
    } catch (const std::exception& e) {
        log().error("[" + name_ + "] plugin entry threw an exception: " + e.what());
        return CApiEntryResult::Failed;
    } catch (...) {
        log().error("[" + name_ + "] plugin entry threw an unknown exception");
        return CApiEntryResult::Failed;
    }
}

bool CApiContext::runOnLoad() {
    if (!cb_.onLoad)
        return true;
    try {
        return cb_.onLoad(reinterpret_cast<CsPlugin*>(this)) == 1;
    } catch (const std::exception& e) {
        log().error("[" + name_ + "] onLoad threw an exception: " + e.what());
        return false;
    } catch (...) {
        log().error("[" + name_ + "] onLoad threw an unknown exception");
        return false;
    }
}

bool CApiContext::runOnEnable() {
    if (!cb_.onEnable)
        return true;
    try {
        return cb_.onEnable(reinterpret_cast<CsPlugin*>(this)) == 1;
    } catch (const std::exception& e) {
        log().error("[" + name_ + "] onEnable threw an exception: " + e.what());
        return false;
    } catch (...) {
        log().error("[" + name_ + "] onEnable threw an unknown exception");
        return false;
    }
}

void CApiContext::runOnDisable() {
    if (cb_.onDisable) {
        try {
            cb_.onDisable(reinterpret_cast<CsPlugin*>(this));
        } catch (const std::exception& e) {
            log().error("[" + name_ + "] onDisable threw an exception: " + e.what());
        } catch (...) {
            log().error("[" + name_ + "] onDisable threw an unknown exception");
        }
    }
    for (uint64_t id : tasks_)
        scheduler::ServerScheduler::get().cancel(id);
    tasks_.clear();
}

void CApiContext::addTask(uint64_t id) {
    tasks_.insert(id);
}

void CApiContext::cancelTask(uint64_t id) {
    scheduler::ServerScheduler::get().cancel(id);
    tasks_.erase(id);
}

// One box per (object, generation) pair: a live object keeps the same
// generation, so repeated hand-outs share one box; an object that died
// and whose address was reused gets a NEW box, and the old one stays
// expired forever instead of silently retargeting.
CsHandleBox<Player>* CApiContext::playerHandle(Player* raw) {
    const uint64_t gen = plugin::Handles<Player>::get().generation(raw);
    for (auto& box : players_)
        if (box->raw == raw && box->generation == gen)
            return box.get();
    players_.push_back(std::make_unique<CsHandleBox<Player>>());
    CsHandleBox<Player>* box = players_.back().get();
    box->raw = raw;
    box->generation = gen;
    return box;
}

CsHandleBox<cursestone::world::World>* CApiContext::worldHandle(cursestone::world::World* raw) {
    const uint64_t gen = plugin::Handles<World>::get().generation(raw);
    for (auto& box : worlds_)
        if (box->raw == raw && box->generation == gen)
            return box.get();
    worlds_.push_back(std::make_unique<CsHandleBox<World>>());
    CsHandleBox<World>* box = worlds_.back().get();
    box->raw = raw;
    box->generation = gen;
    return box;
}

// ---- the function table --------------------------------------------------------

// Frozen field offsets of CsServerApi: the header fields sit first, the
// table only ever grows at the end, and every field below pins the
// append-only contract at compile time.
static_assert(offsetof(CsServerApi, size) == 0, "CsServerApi::size must stay first");
static_assert(offsetof(CsServerApi, versionMajor) == sizeof(uint32_t),
              "CsServerApi::versionMajor must follow size");
static_assert(offsetof(CsServerApi, versionMinor) == 2 * sizeof(uint32_t),
              "CsServerApi::versionMinor must follow versionMajor");
static_assert(offsetof(CsServerApi, logInfo) ==
                  ((3 * sizeof(uint32_t) + alignof(void*) - 1) / alignof(void*)) * alignof(void*),
              "CsServerApi::logInfo must stay the first table field");

#define CS_API_FIELD_ORDER(prev, cur)                                                          \
    static_assert(offsetof(CsServerApi, cur) > offsetof(CsServerApi, prev),                    \
                  "CsServerApi field order is frozen: " #cur " must stay after " #prev)
CS_API_FIELD_ORDER(logInfo, logWarn);
CS_API_FIELD_ORDER(logWarn, logError);
CS_API_FIELD_ORDER(logError, dataFolder);
CS_API_FIELD_ORDER(dataFolder, broadcast);
CS_API_FIELD_ORDER(broadcast, findPlayer);
CS_API_FIELD_ORDER(findPlayer, playerCount);
CS_API_FIELD_ORDER(playerCount, listPlayers);
CS_API_FIELD_ORDER(listPlayers, playerName);
CS_API_FIELD_ORDER(playerName, playerMessage);
CS_API_FIELD_ORDER(playerMessage, playerKick);
CS_API_FIELD_ORDER(playerKick, playerTeleport);
CS_API_FIELD_ORDER(playerTeleport, playerPosition);
CS_API_FIELD_ORDER(playerPosition, playerHealth);
CS_API_FIELD_ORDER(playerHealth, playerIsOp);
CS_API_FIELD_ORDER(playerIsOp, playerHasPermission);
CS_API_FIELD_ORDER(playerHasPermission, defaultWorld);
CS_API_FIELD_ORDER(defaultWorld, findWorld);
CS_API_FIELD_ORDER(findWorld, worldName);
CS_API_FIELD_ORDER(worldName, worldGetBlock);
CS_API_FIELD_ORDER(worldGetBlock, worldSetBlock);
CS_API_FIELD_ORDER(worldSetBlock, subscribeEvent);
CS_API_FIELD_ORDER(subscribeEvent, eventCancel);
CS_API_FIELD_ORDER(eventCancel, eventIsCancelled);
CS_API_FIELD_ORDER(eventIsCancelled, registerCommand);
CS_API_FIELD_ORDER(registerCommand, commandReply);
CS_API_FIELD_ORDER(commandReply, scheduleLater);
CS_API_FIELD_ORDER(scheduleLater, scheduleEvery);
CS_API_FIELD_ORDER(scheduleEvery, cancelTask);
CS_API_FIELD_ORDER(cancelTask, playerGetDurability);
CS_API_FIELD_ORDER(playerGetDurability, playerGetMaxDurability);
CS_API_FIELD_ORDER(playerGetMaxDurability, playerSetDurability);
#undef CS_API_FIELD_ORDER

namespace {

// The trampolines. Every one runs on the main thread, resolves its
// handles through the generation registries and swallows plugin
// exceptions so nothing escapes into the server.
void trampolineLogInfo(CsPlugin* plugin, const char* message) {
    auto* ctx = contextOf(plugin);
    if (!ctx || !message)
        return;
    try {
        ctx->logger()->info("%s", message);
    } catch (...) {
    }
}

void trampolineLogWarn(CsPlugin* plugin, const char* message) {
    auto* ctx = contextOf(plugin);
    if (!ctx || !message)
        return;
    try {
        ctx->logger()->warn("%s", message);
    } catch (...) {
    }
}

void trampolineLogError(CsPlugin* plugin, const char* message) {
    auto* ctx = contextOf(plugin);
    if (!ctx || !message)
        return;
    try {
        ctx->logger()->error("%s", message);
    } catch (...) {
    }
}

const char* trampolineDataFolder(CsPlugin* plugin) {
    auto* ctx = contextOf(plugin);
    if (!ctx)
        return "";
    try {
        return ctx->owner()->dataDir().c_str();
    } catch (...) {
        return "";
    }
}

void trampolineBroadcast(const char* message) {
    if (!message)
        return;
    try {
        Server::getInstance().broadcastMessage(message);
    } catch (...) {
    }
}

CsPlayer* trampolineFindPlayer(CsPlugin* plugin, const char* name) {
    auto* ctx = contextOf(plugin);
    if (!ctx || !name)
        return nullptr;
    try {
        Player* p = Server::getInstance().getPlayer(name);
        return p ? reinterpret_cast<CsPlayer*>(ctx->playerHandle(p)) : nullptr;
    } catch (...) {
        return nullptr;
    }
}

uint32_t trampolinePlayerCount() {
    try {
        return static_cast<uint32_t>(Server::getInstance().playersSnapshot().size());
    } catch (...) {
        return 0;
    }
}

uint32_t trampolineListPlayers(CsPlugin* plugin, CsPlayer** out, uint32_t max) {
    auto* ctx = contextOf(plugin);
    if (!ctx || !out || max == 0)
        return 0;
    try {
        auto owned = Server::getInstance().playersSnapshot();
        uint32_t n = 0;
        for (const auto& p : owned) {
            if (n >= max)
                break;
            out[n++] = reinterpret_cast<CsPlayer*>(ctx->playerHandle(p.get()));
        }
        return n;
    } catch (...) {
        return 0;
    }
}

uint32_t trampolinePlayerName(CsPlayer* player, char* out, uint32_t cap) {
    try {
        auto* p = liveObject(reinterpret_cast<CsHandleBox<Player>*>(player));
        if (!p) {
            if (out && cap > 0)
                out[0] = '\0';
            return 0;
        }
        return copyString(p->getName(), out, cap);
    } catch (...) {
        if (out && cap > 0)
            out[0] = '\0';
        return 0;
    }
}

void trampolinePlayerMessage(CsPlayer* player, const char* message) {
    if (!message)
        return;
    try {
        auto* p = liveObject(reinterpret_cast<CsHandleBox<Player>*>(player));
        if (!p)
            return;
        p->sendMessage(message);
    } catch (...) {
    }
}

void trampolinePlayerKick(CsPlayer* player, const char* reason) {
    try {
        auto* p = liveObject(reinterpret_cast<CsHandleBox<Player>*>(player));
        if (!p)
            return;
        p->kick(reason ? reason : "");
    } catch (...) {
    }
}

int trampolinePlayerTeleport(CsPlayer* player, double x, double y, double z) {
    try {
        auto* p = liveObject(reinterpret_cast<CsHandleBox<Player>*>(player));
        if (!p)
            return 0;
        p->teleport(x, y, z);
        return 1;
    } catch (...) {
        return 0;
    }
}

int trampolinePlayerPosition(CsPlayer* player, CsVec3* out) {
    try {
        auto* p = liveObject(reinterpret_cast<CsHandleBox<Player>*>(player));
        if (!p)
            return 0;
        if (out) {
            const auto& pos = p->position();
            out->x = pos.x;
            out->y = pos.y;
            out->z = pos.z;
        }
        return 1;
    } catch (...) {
        return 0;
    }
}

float trampolinePlayerHealth(CsPlayer* player) {
    try {
        auto* p = liveObject(reinterpret_cast<CsHandleBox<Player>*>(player));
        return p ? p->health() : 0.0f;
    } catch (...) {
        return 0.0f;
    }
}

int trampolinePlayerIsOp(CsPlayer* player) {
    try {
        auto* p = liveObject(reinterpret_cast<CsHandleBox<Player>*>(player));
        return p && p->isOp() ? 1 : 0;
    } catch (...) {
        return 0;
    }
}

int trampolinePlayerHasPermission(CsPlayer* player, const char* node) {
    if (!node)
        return 0;
    try {
        auto* p = liveObject(reinterpret_cast<CsHandleBox<Player>*>(player));
        return p && p->hasPermission(node) ? 1 : 0;
    } catch (...) {
        return 0;
    }
}

int trampolinePlayerGetDurability(CsPlayer* player) {
    try {
        auto* p = liveObject(reinterpret_cast<CsHandleBox<Player>*>(player));
        return p ? item::heldDurability(p) : -1;
    } catch (...) {
        return -1;
    }
}

int trampolinePlayerGetMaxDurability(CsPlayer* player) {
    try {
        auto* p = liveObject(reinterpret_cast<CsHandleBox<Player>*>(player));
        return p ? item::heldMaxDurability(p) : 0;
    } catch (...) {
        return 0;
    }
}

int trampolinePlayerSetDurability(CsPlayer* player, int durability) {
    try {
        auto* p = liveObject(reinterpret_cast<CsHandleBox<Player>*>(player));
        return p && item::setHeldDurability(p, durability) ? 1 : 0;
    } catch (...) {
        return 0;
    }
}

CsWorld* trampolineDefaultWorld(CsPlugin* plugin) {
    auto* ctx = contextOf(plugin);
    if (!ctx)
        return nullptr;
    try {
        World* w = Server::getInstance().getDefaultWorld();
        return w ? reinterpret_cast<CsWorld*>(ctx->worldHandle(w)) : nullptr;
    } catch (...) {
        return nullptr;
    }
}

CsWorld* trampolineFindWorld(CsPlugin* plugin, const char* name) {
    auto* ctx = contextOf(plugin);
    if (!ctx || !name)
        return nullptr;
    try {
        World* w = Server::getInstance().getWorldByName(name);
        return w ? reinterpret_cast<CsWorld*>(ctx->worldHandle(w)) : nullptr;
    } catch (...) {
        return nullptr;
    }
}

uint32_t trampolineWorldName(CsWorld* world, char* out, uint32_t cap) {
    try {
        auto* w = liveObject(reinterpret_cast<CsHandleBox<World>*>(world));
        if (!w) {
            if (out && cap > 0)
                out[0] = '\0';
            return 0;
        }
        return copyString(w->name(), out, cap);
    } catch (...) {
        if (out && cap > 0)
            out[0] = '\0';
        return 0;
    }
}

uint8_t trampolineWorldGetBlock(CsWorld* world, int32_t x, int32_t y, int32_t z) {
    try {
        auto* w = liveObject(reinterpret_cast<CsHandleBox<World>*>(world));
        return w ? w->getBlockId(x, y, z) : 0;
    } catch (...) {
        return 0;
    }
}

void trampolineWorldSetBlock(CsWorld* world, int32_t x, int32_t y, int32_t z, uint8_t id,
                             uint8_t data) {
    try {
        auto* w = liveObject(reinterpret_cast<CsHandleBox<World>*>(world));
        if (!w)
            return;
        // World::setBlock only writes resident chunks and World only
        // mutates state, so load the target chunk first and refresh the
        // viewers afterwards — the same contract the Lua/PHP surfaces
        // follow (no silent no-op writes, no ghost blocks).
        w->chunks().getChunk(x >> 4, z >> 4);
        w->setBlock(x, y, z, id, data);
        w->broadcastBlockUpdate(x, y, z);
    } catch (...) {
    }
}

uint64_t trampolineSubscribeEvent(CsPlugin* plugin, const char* type, int priority,
                                  int ignoreCancelled,
                                  void (*callback)(CsEvent* event, void* userData),
                                  void* userData) {
    auto* ctx = contextOf(plugin);
    if (!ctx || !callback)
        return 0;
    try {
        event::EventPriority prio =
            (priority >= CS_PRIORITY_LOWEST && priority <= CS_PRIORITY_MONITOR)
                ? static_cast<event::EventPriority>(priority)
                : event::EventPriority::NORMAL;
        return subscribeByName(ctx, type, prio, ignoreCancelled != 0, callback, userData);
    } catch (...) {
        return 0;
    }
}

void trampolineEventCancel(CsEvent* event) {
    auto* ref = reinterpret_cast<CsEventRef*>(event);
    if (!ref || !ref->cancel)
        return;
    try {
        ref->cancel(ref->event);
    } catch (...) {
    }
}

int trampolineEventIsCancelled(CsEvent* event) {
    auto* ref = reinterpret_cast<CsEventRef*>(event);
    if (!ref || !ref->isCancelled)
        return 0;
    try {
        return ref->isCancelled(ref->event);
    } catch (...) {
        return 0;
    }
}

int trampolineRegisterCommand(CsPlugin* plugin, const char* name, const char* description,
                              void (*execute)(CsCommandSender* sender, const char* args,
                                              void* userData),
                              void* userData) {
    auto* ctx = contextOf(plugin);
    if (!ctx || !name || !*name || !execute)
        return 0;
    try {
        auto cmd = std::make_unique<CApiCommand>(ctx->owner(), name, description ? description : "",
                                                 execute, userData);
        CommandMap* map = Server::getInstance().getCommandMap();
        if (!map || !map->registerCommand(std::move(cmd))) {
            log().warn("[" + ctx->name() + "] command '" + name + "' already exists");
            return 0;
        }
        return 1;
    } catch (...) {
        return 0;
    }
}

void trampolineCommandReply(CsCommandSender* sender, const char* message) {
    if (!message)
        return;
    try {
        auto* ref = reinterpret_cast<CsSenderRef*>(sender);
        if (!ref)
            return;
        replyToSender(*ref, message);
    } catch (...) {
    }
}

// Shared body of scheduleLater/scheduleEvery: tracks the id on the
// context so disable() cancels outstanding work, one-shot tasks stop
// tracking themselves after they run.
uint64_t scheduleCTask(CApiContext* ctx, uint32_t ticks, bool repeat,
                       void (*callback)(CsPlugin*, void*), void* userData) {
    if (ticks < 1)
        ticks = 1;
    auto idHolder = std::make_shared<uint64_t>(0);
    auto task = std::make_shared<scheduler::CallbackTask>(
        [ctx, repeat, callback, userData, idHolder]() {
            if (!ctx->owner()->isEnabled())
                return; // plugin disabled; disable() already cancelled the task
            try {
                callback(reinterpret_cast<CsPlugin*>(ctx), userData);
            } catch (const std::exception& e) {
                log().warn("[" + ctx->name() + "] scheduled callback threw an exception: " +
                           e.what());
            } catch (...) {
                log().warn("[" + ctx->name() + "] scheduled callback threw an unknown exception");
            }
            if (!repeat)
                ctx->cancelTask(*idHolder); // one-shot: stop tracking a finished task
        });
    uint64_t id =
        scheduler::ServerScheduler::get().scheduleSync(std::move(task), static_cast<int>(ticks),
                                                       repeat ? static_cast<int>(ticks) : 0);
    *idHolder = id;
    ctx->addTask(id);
    return id;
}

uint64_t trampolineScheduleLater(CsPlugin* plugin, uint32_t ticks,
                                 void (*callback)(CsPlugin*, void*), void* userData) {
    auto* ctx = contextOf(plugin);
    if (!ctx || !callback)
        return 0;
    try {
        return scheduleCTask(ctx, ticks, false, callback, userData);
    } catch (...) {
        return 0;
    }
}

uint64_t trampolineScheduleEvery(CsPlugin* plugin, uint32_t ticks,
                                 void (*callback)(CsPlugin*, void*), void* userData) {
    auto* ctx = contextOf(plugin);
    if (!ctx || !callback)
        return 0;
    try {
        return scheduleCTask(ctx, ticks, true, callback, userData);
    } catch (...) {
        return 0;
    }
}

void trampolineCancelTask(CsPlugin* plugin, uint64_t taskId) {
    auto* ctx = contextOf(plugin);
    if (!ctx)
        return;
    try {
        ctx->cancelTask(taskId);
    } catch (...) {
    }
}

// The table: built once, never mutated. Field order is pinned by the
// static_asserts above.
const CsServerApi kServerApi = {
    sizeof(CsServerApi),
    csApiMajor(CURSESTONE_API),
    csApiMinor(CURSESTONE_API),

    &trampolineLogInfo,
    &trampolineLogWarn,
    &trampolineLogError,
    &trampolineDataFolder,
    &trampolineBroadcast,

    &trampolineFindPlayer,
    &trampolinePlayerCount,
    &trampolineListPlayers,
    &trampolinePlayerName,
    &trampolinePlayerMessage,
    &trampolinePlayerKick,
    &trampolinePlayerTeleport,
    &trampolinePlayerPosition,
    &trampolinePlayerHealth,
    &trampolinePlayerIsOp,
    &trampolinePlayerHasPermission,

    &trampolineDefaultWorld,
    &trampolineFindWorld,
    &trampolineWorldName,
    &trampolineWorldGetBlock,
    &trampolineWorldSetBlock,

    &trampolineSubscribeEvent,
    &trampolineEventCancel,
    &trampolineEventIsCancelled,

    &trampolineRegisterCommand,
    &trampolineCommandReply,

    &trampolineScheduleLater,
    &trampolineScheduleEvery,
    &trampolineCancelTask,
    &trampolinePlayerGetDurability,
    &trampolinePlayerGetMaxDurability,
    &trampolinePlayerSetDurability,
};

} // namespace

const CsServerApi* cApiServerTable() {
    return &kServerApi;
}

} // namespace cursestone::plugin
