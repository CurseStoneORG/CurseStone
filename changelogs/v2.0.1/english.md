# CurseStone API v2.0.1 Release

Changes since v2.0.0.

### Added
- The Source RCON remote console: a TCP listener speaking the Source RCON protocol — length-framed packets, one password authentication answered with an auth response and compared in constant time, exec-command handling dispatched on the main thread through the sync scheduler with the command output captured for the response, a receive timeout that drops silent peers after an idle window, and a cap on concurrent sessions.
- The `rcon.enabled`, `rcon.port` and `rcon.password` settings in `server.properties` (missing keys are appended to existing files by the completion pass): the console starts only when enabled with a password set — an empty password keeps it off with a warning, an out-of-range port warns and skips it, and a bind failure disables the console instead of aborting the boot.
- The effects plugin API: the `cs::effects` catalog with a validated effect factory in the C++ SDK, and the Lua `effects` surface with the catalog (`effects.list`, `effects.get`) plus effect control over players and entities — `player.addEffect`/`removeEffect`/`hasEffect`/`getEffect`/`getEffects`/`clearEffects` and the matching `world:addEntityEffect`/`removeEntityEffect`/`hasEntityEffect`/`getEntityEffect`/`getEntityEffects`/`clearEntityEffects` rows, backed by mob effect removal and snapshot queries on `World`.
- The effect events: `EntityEffectEvent` exposed to Lua as the cancellable `EntityEffect` event, `EntityEffectRemoveEvent` on removal, the events also firing for world mobs, and the result of `Living::addEffect`/`World::addMobEffect` reported to the caller.
- The player skin lookup on the plugin API: `cs::Server::getSkin(name)` copies the skin pair out of the live player as a value that outlives the call, and `player.getSkin` returns `{ id, data }` with the RGBA blob byte-exact inside a Lua string (nil when the name is not online).
- Player identity and latency on the plugin API: `getPing()` reads the session RTT through a race-free publish channel and answers 0 until the first keepalive pong, `getUniqueId()` hands out the login UUID, `player.getAddress`/`getPort`/`getPing`/`getUniqueId` expose the identity block from Lua (nil for an offline name), and the handle `server.getPlayer()` returns carries `address`, `port`, `ping` and `uniqueId` on the same login data.
- Server info on the plugin API: the `cs::Server` facade gains `getIp()`/`getPort()` next to the MOTD/max-players accessors plus `broadcastTip()`/`broadcastPopup()` over the thread-safe player snapshot, and the Lua `server` table exposes `ip`, `port`, `motd`, `maxPlayers`, `tps`, `mspt` and `currentTick`.
- Console control from plugins: `server.dispatchCommand` runs a command through the real command map on the main thread; `server.shutdown()` rides the deferred path the `/stop` command uses so a plugin can call it mid-tick; `server.getDifficulty`/`setDifficulty` (the change clamps the value and pushes a SetDifficultyPacket to every connected client) and `server.getDefaultGamemode` complete the control surface, and `server.plugins` lists the loaded plugins (name, author, version, kind, enabled).
- The gamemode switch from plugins: `player.getGamemode`/`player.setGamemode` wrap the internal gamemode change and fire the cancellable `PlayerGamemodeChangeEvent` exactly like the `/gamemode` command.
- Tip, popup and kick on the player handle: the handles from `server.getPlayer()` reach the same `tip`/`popup`/`kick` control surface the name-keyed Lua API has.

### Fixed
- Player skins stored an empty `Skin/Data` tag on every save: the blob is binary RGBA that usually starts on a transparent pixel, so copying it through the NUL-terminated string path cut it at the first 0x00 byte; the save path now carries the exact bytes through the length-based tag constructor.
- Entity skins were truncated the same way across the Lua bindings (`getEntitySkin`/`setEntitySkin` cut the RGBA data at its first 0x00 byte); both sides now push and read the value with its explicit length.
- The Lua effects surface failed to link on some platforms (the world bridge symbol was declared outside its defining namespace).

### Notes
- Compared against v2.0.0.
- One version system: the CurseStone release version is the plugin API version — CurseStone API 2.0.1. Plugins built against the 2.0.0 headers refuse to load until rebuilt against the 2.0.1 SDK.
- The remote console is opt-in: it stays off until `rcon.enabled=true` with a non-empty `rcon.password` in `server.properties`.
- Target client: Minecraft: Pocket Edition 0.15.x.
- Network protocol: 84.
- CurseStone is server software and does not implement every vanilla Minecraft mechanic.
- Some features may require additional in-game testing to verify complete client compatibility.
