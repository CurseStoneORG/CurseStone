# Events

The event bus is the real `cursestone::event::EventManager`: one
`HandlerList` per concrete event type (dispatch by dynamic type, RTTI
based), listeners in priority order, callbacks outside the lock,
throwing handlers caught and skipped.

## Priorities and cancellation

`LOWEST -> LOW -> NORMAL -> HIGH -> HIGHEST -> MONITOR` — lower runs
first; `MONITOR` observes the final state and must not modify it.
`ignoreCancelled=true` skips a listener once an earlier listener
cancelled the event. Cancellation is honored BEFORE the mechanic
applies: a cancelled damage event means no flash, no knockback, no death.

- Native: `getServer()->getEventManager()->listen<T>(owner, fn,
  priority, ignoreCancelled)` — `T` is the real event class.
- Lua: `events.on(name, fn, "HIGHEST", true)` — optional third/fourth
  arguments, same bus, same semantics.

## Families

- **entity** (`src/event/entity/`): `EntitySpawnEvent`,
  `EntityDespawnEvent` (cause `removed`/`death`/`chunk`),
  `EntityTeleportEvent`, `EntityExplosionEvent`, `EntityEffectEvent`,
  `EntityRegainHealthEvent` (cause `regen`/`potion`/`custom`),
  `ProjectileLaunchEvent`, `ProjectileHitEvent` — plus the pre-existing
  damage/death family.
- **world**: `ChunkLoadEvent`, `ChunkUnloadEvent` (cancellable),
  `ChunkPopulateEvent` (fires from generation workers),
  `WeatherChangeEvent` (cancellable).
- **block**: `BlockSpreadEvent` (liquid spread, cancellable),
  `BlockGrowEvent`, `BlockBurnEvent`, `BlockFormEvent`,
  `LeavesDecayEvent`. The last four have NO live mechanic in the current
  build (crop growth, fire spread and leaves decay are deliberately
  disabled/absent): they are documented plugin-fireable custom events
  until the core grows the mechanics — no fake wiring.
- **inventory**: `InventoryPickupItemEvent`, `InventoryTransactionEvent`
  (the CONTAINER_SET_SLOT path), `FurnaceBurnEvent`, `FurnaceSmeltEvent`.
- **plugin**: `PluginEnableEvent`, `PluginDisableEvent` — fired by the
  PluginManager for every backend after the hook ran.
- **network** (optional): `PacketReceiveEvent`, `PacketSendEvent`.
- **player** and the earlier surface (join/quit/chat/move/block/...):
  see `docs/PLUGINS.md` and `docs/EVENTS.md`.

## Custom events

A plugin defines an event by subclassing the exported
`cursestone::event::Event` (plus `Cancellable` when needed) and
fires/listens through the same bus — no registration step, dispatch is
by dynamic type:

```cpp
struct PingEvent : cursestone::event::Event {
    int counter = 0;
    const std::string& eventName() const override {
        static std::string n = "PingEvent";
        return n;
    }
};
// listener: em->listen<PingEvent>(this, [](PingEvent& e){ ... });
// fire:     EventManager::get().call(PingEvent{});
```

Lua: an unknown name passed to `events.on` registers a handler for a
plugin-defined event; `events.fire(name, table)` dispatches it (VM-local,
table by reference).

Lifetime contract: listeners MUST be removed before their owner unloads
— every backend does it (`unlistenAll`) and the EventManager erases
lists that become empty. This is what keeps plugin-local typeinfo from
dangling after a `dlclose` (a real crash this refactor fixed; see
progress F5).

## Packet hooks (optional, double-gated)

`PacketReceiveEvent` fires in `Player::handleDataPacket` before the
server applies a packet; `PacketSendEvent` fires in `Player::sendPacket`
before the packet queues for one player. Both are cancel-only (no
rewriting) with a lazy read-only `payload()` view. They cost ONE relaxed
atomic load per call while nobody is armed. Arming needs the operator's
`settings.plugin-packet-hooks: true` AND the plugin's
`cs::registries::enablePacketHooks()`.
