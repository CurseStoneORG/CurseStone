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
// EventManager — the server-wide event bus. Owns ONE
// HandlerList per concrete Event subclass (keyed by
// std::type_index via RTTI on the polymorphic Event base) and is the
// only entry point the rest of the code uses to
// fire events and listen for them.
//
// This bus is what makes the ~120 Event subclasses under src/event/
// actually functional: an event only has an effect when dispatched
// through call()/fire(), listeners receive it by non-const reference
// (so they can mutate and cancel it), and EventPriority.h defines
// the dispatch order.
//
// USAGE — listening to an event:
//     EventManager::get().listen<event::block::BlockBreakEvent>(this,
//         [](event::block::BlockBreakEvent& e) {
//             if (someCondition) e.setCancelled();
//         }, EventPriority::HIGH);
//
// USAGE — firing an already-built event and reading whether it was cancelled:
//     event::block::BlockBreakEvent ev(player, pos, blockId);
//     EventManager::get().call(ev);
//     if (ev.isCancelled()) return;
//
// USAGE — construct + dispatch + return by value in one step:
//     auto ev = EventManager::get().fire<event::player::PlayerChatEvent>(
//         this, message);
//     if (ev.isCancelled()) return;
//     broadcast(ev.message); // the listener may have rewritten the message
//
// THREADING: listen()/unlisten()/call() may be invoked from any
// thread — each HandlerList guards its own registrations with a mutex.
// That said, by convention (like the rest of the tick loop) gameplay
// events should fire on the main thread: nothing here prevents it, but
// World/Player are not thread-safe by themselves, so
// a callback that touches them must keep running on the main
// thread.
#pragma once
#include "cursestone/CsExport.h"
#include "Event.h"
#include "EventPriority.h"
#include "HandlerList.h"
#include <typeindex>
#include <unordered_map>
#include <memory>
#include <mutex>
#include <functional>
#include <type_traits>
#include <utility>

namespace cursestone::event {

class CS_API EventManager {
  public:
    static EventManager& get();

    // Registers `handler` for EventT at the given priority. `owner` is
    // an opaque tag (usually `this`) whose only purpose is to let
    // unlistenAll(owner) find and remove this subscription later
    // on — it is never dereferenced. Returns a registration id
    // usable with unlisten<EventT>().
    template <typename EventT>
    uint64_t listen(void* owner, std::function<void(EventT&)> handler,
                    EventPriority priority = EventPriority::NORMAL, bool ignoreCancelled = false) {
        static_assert(std::is_base_of<Event, EventT>::value,
                      "EventManager::listen<T>() requires T to derive from event::Event");
        HandlerList& list = listFor(std::type_index(typeid(EventT)));
        return list.registerListener(owner, priority, ignoreCancelled, [handler](Event& e) {
            handler(static_cast<EventT&>(e));
        });
    }

    // Removes a single EventT registration by id.
    template <typename EventT>
    bool unlisten(uint64_t id) {
        static_assert(std::is_base_of<Event, EventT>::value,
                      "EventManager::unlisten<T>() requires T to derive from event::Event");
        HandlerList* list = findList(std::type_index(typeid(EventT)));
        return list ? list->unregister(id) : false;
    }

    // Removes ALL registrations (of any event type) that
    // belong to `owner`. Call this when a Listener object is
    // destroyed, so a dangling callback never survives
    // freed memory.
    size_t unlistenAll(void* owner);

    // Dispatches `event` to every listener registered for its
    // DYNAMIC type, in priority order. No-op (beyond the lookup) when
    // nobody ever registered for that concrete type.
    void call(Event& event);

    // Builds an EventT from `args`, dispatches it, and returns it by
    // value so the caller can inspect the result
    // (isCancelled(), fields rewritten by listeners, etc.).
    template <typename EventT, typename... Args>
    EventT fire(Args&&... args) {
        static_assert(std::is_base_of<Event, EventT>::value,
                      "EventManager::fire<T>() requires T to derive from event::Event");
        EventT ev(std::forward<Args>(args)...);
        call(ev);
        return ev;
    }

    // Number of listeners currently registered for EventT.
    // Mostly for diagnostics/tests.
    template <typename EventT>
    size_t listenerCount() const {
        HandlerList* list = findList(std::type_index(typeid(EventT)));
        return list ? list->size() : 0;
    }

  private:
    HandlerList& listFor(const std::type_index& idx);
    HandlerList* findList(const std::type_index& idx) const;

    mutable std::mutex map_mtx_;
    std::unordered_map<std::type_index, std::unique_ptr<HandlerList>> lists_;
};

} // namespace cursestone::event
