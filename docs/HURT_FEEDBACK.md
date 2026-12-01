# Player hurt feedback — the 0.15.10 client channels

Every source of damage to a player (mob melee, arrows, environment,
plugins) converges on `Living::applyDamage -> onHealthChanged`, and
`Player::onHealthChanged` sends ONE packet sequence for all of them.
This document records the reverse-engineered client behavior the flow
is built on (libminecraftpe.so 0.15.10, armeabi-v7a).

## What plays the hurt sound on the client

`EntityEventPacket(event=2, eid=<real runtime id>)` — the client's
`ClientNetworkHandler::handle` resolves the entity by id
(`Level::getEntity(EntityUniqueID, flag)`; the flag is 0 for every
entity-packet handler on the wire) and tail-calls the body's virtual
`handleEntityEvent(event, data)`. For a Mob body that lands in
`Mob::handleEntityEvent` (0x00BF5395), which for event 2:

- stamps invulnerable-time 20 (`+0xe0`) and the hurt-time pair 10
  (`+0x1b8` / `+0x1bc`) — the red tint + hurt animation,
- then calls the `playSound` virtual (vtable slot `+0x190`) with
  `_getHurtSound()` (slot `+0x354` — `game.player.hurt` for players,
  `mob.zombie.hurt` for zombies...), `getSoundVolume()` (`+0x34c`) and
  the voice pitch (`+0x230`). The call is UNCONDITIONAL: any client that
  holds the hurt body in its entity registry plays the sound.

There is no other server-driven channel:

- `SetHealthPacket` → `LegacyClientNetworkHandler::handle` →
  `LocalPlayer::hurtTo(int)` (0x0093CE9D): computes the delta against the
  local health, stamps the same hurt-time pair and calls `actuallyHurt`
  with an EMPTY `EntityDamageSource`. The vignette fields are stamped
  but **no sound is played anywhere in that chain** — verified across
  the whole `hurtTo` body.
- `LevelEventPacket` carries no hurt-sound event (the sound event ids
  1000+ are click/shoot/door/fizz/... only), and 0.15.10 has no
  PlaySound packet.
- The era's `eid=0` self alias (Genisys `Player::attack`) resolves to
  nothing: the client's registry keys bodies by the server-assigned
  runtime id, and id 0 is never registered — the pickup `Take` RE
  proved `Level::getPlayer(0)` is null and the fix shipped real ids.
  CurseStone therefore sends no alias packet.

## The arrow-touch prediction (the victim's own sound)

The client dead-reckons arrows from the spawn velocity plus the
streamed per-tick corrections, and its own `Arrow::normalTick` renders
the touch when the simulated arrow crosses a body's hitbox: the local
hurt feedback (sound + flash) fires on the body the player controls.
That prediction is the ONLY channel that produces the victim's own
hurt sound for arrows, so `World::tickArrows` keeps it alive:

- the client-velocity freeze (`client_hold`) arms only near CREATIVE
  players (a touch there would render feedback no server damage
  justifies);
- the one-tick lookahead suppression scans CREATIVE hitboxes only;
- a survival hit applies the damage and knockback immediately, then
  holds the removal broadcast for two ticks (`remove_delay`) so the
  client's crossing lands while the arrow is still alive on the client.
  Streaming nothing in between leaves the client's last known position
  + velocity untouched, so its own physics land the touch exactly like
  vanilla.

Mob melee has no client-side analog (the client does not simulate
server-authoritative mob AI), so melee feedback rides the
`EntityEvent(HURT)` broadcast above.

## What the ATTACKER sees (the creative-attacker gap)

The era reference (Genisys 2016, `Player::attack` + `Entity::attack`)
sent the hurt event to the VICTIM's own client only — viewers got
nothing (`Entity::setHealth` "won't send any update to the players").
A survival attacker never needed the viewer packet: the 0.15.10 client
predicts its own melee hit and tints the victim locally the moment the
tap lands. A CREATIVE attacker has no such prediction, so with the era
flow it saw no flash at all — the reported "creative hit shows no red
flash" gap.

CurseStone goes past the era reference: `Living::broadcastHurtFlash`
sends `EntityEvent(HURT, victim eid)` to every spawned player of the
victim's world, the attacker included. Two things used to silence it:

- the audience resolved against `Entity::world_`, which stays null for
  player bodies (players are constructed before login and keep their
  world in the shadowing `Player::world_` member) — the base lookup
  compared every viewer against nullptr and skipped the whole
  broadcast. `Player::onHealthChanged` now passes its real world via
  the `world_override` parameter (a defaulted parameter on purpose:
  the mangled symbol stays stable for the plugin ABI);
- the broadcast used to be gated on `!isCreative()` of the VICTIM —
  the victim's gamemode must not decide what viewers see (creative
  bodies still take void and server-side custom damage), so the flash
  broadcast is unconditional now and only the victim's own
  `SetHealthPacket` vignette stays survival-scoped.

## Wire notes

- `EntityEventPacket::read` decodes `[eid i64][event u8][data i32]`;
  CurseStone's encode matches byte-for-byte.
- The sweep/timeout behavior that used to eat the feedback: a blocked
  `sendto` on the shared RakNet thread (a peer's receive queue full
  during a login chunk burst) froze the thread for seconds, starved
  every other session's receive clock past the 5s sweep and reaped
  healthy players. `mcp_udp_socket_send` now passes `MSG_DONTWAIT`;
  reliable frames keep their recovery slot and the existing retransmit
  timer delivers them, so the thread simply stays responsive.
