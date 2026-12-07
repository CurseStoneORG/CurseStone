# CurseStone API v2.0.0 Release

Changes since Beta v1.0.3.

### Added
- Native C++ plugins loaded as bare `.so`/`.dll` libraries, rebuilt around a versioned C plugin API: the plugin descriptor crosses the DLL boundary as pure C-ABI, and the server publishes a `CsServerApi` function table whose major/minor pair plugins compare against their own at load time.
- The class-based plugin SDK: `cs::Plugin` with the `CS_PLUGIN` macro and dependency-ordered loading, the `cs::Server` facade handing out real managers, worlds and players, inter-plugin `getPlugin(name)` with exportable named services, and the core exported as `libcursestone-sdk` with `CS_API` visibility.
- One API descriptor feeding both plugin surfaces: every hand-written binding migrated to the descriptor (log, server, player, scheduler, plugin, the whole World surface, data, commands, registries and events), from which the Lua trampolines and the LuaLS stub are generated, so a missing core member breaks the build instead of the runtime.
- The portable plugin SDK folder with one-command plugin builds (`build.sh` / `build.bat`, no CMake) shipped inside every SDK package, and monolithic mode, which links the whole core into the CurseStone executable on Linux and Android so plugins resolve every SDK symbol against the single file; the Windows exe + `cursestone-sdk.dll` pair stays.
- The plugin registries: entity types, items, blocks, recipes, generators and effects registerable from plugins; event listeners with priorities, `ignoreCancelled` and custom events; and optional `PacketReceive`/`PacketSend` hooks behind a double capability gate.
- The generic entity engine: registry factories spawn plugin-built `Entity` subclasses with per-viewer spawn, nametag, skin, NoAI, look-at and movement; the cancellable `PlayerInteractEntityEvent`; entity bodies persisting as chunk state across reloads and restarts; and `Player::getPlayerSkin()` returning both skin strings in one call.
- The nether, generated with the vanilla terrain pipeline and shipped with its lava settled.
- LevelDB worlds with the real MCPE format: a built-in LevelDB engine, the legacy chunk records and a complete level.dat lifecycle.
- Mob persistence inside the world's region files — one entity list per chunk replacing `mobs.dat` — and mobs as hittable, killable bodies through one damage pipeline with cancellable `EntityDamage`/`EntityDamageByEntityEvent`, the era hurt flash and knockback.
- The MCPE 0.8.1 goal system replacing the legacy mob AI (goal selector, movement controls and pathing), scaled with species profiles, panic reflex, hold-band swimming, steering and tiered simulation; water buoyancy and swimming, the body/head facing split, NoAI ground settle and the flotation bob.
- The reference explosion and primed TNT systems: blast rays rated against the reference block resistances, players, mobs, dropped items and TNT bodies pushed by the blast, and the vanilla creeper fuse and swell.
- The reference damage model: damage modifiers on `EntityDamageEvent`, melee damage sourced from held items, one attack pipeline for melee, arrows and entity damage, and era fall damage.
- Vanilla experience: XP points with the era level curve, orb pickup delay, experience bottles and orbs with vanilla throwable physics.
- Vanilla splash potions: splash volume with every mob affected, era duration scaling, real absorption through the `generic.absorption` attribute, vanilla replacement rules, and the `/effect` command (apply, remove, clear).
- Client-translatable text over `TYPE_TRANSLATION`: join/leave, bed, kick reasons, save and permission texts, client-side death messages, vanilla chat and `/say` formats, command feedback from the client language table, and the red color for command errors.
- Command aliases: operator shortcuts in `cursestone.yml` plus the plugin alias API, with the built-in shortcuts (`/ver`, `/pl`, `/tp`, `/gm`, `/?`) folded into the command infrastructure.
- A real block-construction API for plugins (bulk `setBlocks`/`getBlocks`, floor-correct coordinates), retiring the `/worlds` command.
- A protocol-84 particles API (one type per particle) and the reference level/sound hierarchy playable from the world and plugin APIs.
- Floating text rebuilt as one invisible fake-player carrier with the Genisys-style tags API: multi-line tags, viewer sync and follow modes.
- Client-crash forensics (bad-byte firewall, per-client wire tail, loss dumps) and socket-level abuse shedding (endpoint and per-source rate budgets with escalating pacing, plus a flood-adaptive RakLib cadence).
- The Diagnostic Engine: compiler-style diagnostics with real source snippets, a minimalist colored console, staged boot with an issue summary, and a zero-lag async log flush.
- Spawn pre-generation at boot, an async fast lane for client-facing generation work and the configurable `async-workers` pool; runtime CPU detection driving AVX2/NEON noise kernels bit-exact against the scalar path, and the sharded LRU terrain cache with in-flight build dedup.
- Pre-existing dropped items streamed to players entering range, with the vanilla pickup volume, the real picker id on `TakeItemEntityPacket` and the pickup absorb animation.
- The `/status` entity meter — per-family entity counts (mobs metered against `max-mobs`, items, projectiles, XP, physics, floating text, plugin entities) — and the per-world tile entity count.

### Changed
- One version system: the CurseStone release version and the plugin API version are the same number, `CURSESTONE_API` (now 2.0.0); `/version` reports "CurseStone API 2.0.0" and the CMake project version is derived from that define.
- Chunk streaming, chunk wire serialization and packet I/O moved off the tick thread (every thread named), and the per-packet allocation tax, the packet-layer buffer churn and the broadcast player-list copies were cut out.
- Tiles are indexed per chunk so streaming, saving and eviction stop scanning the whole world map, and the NBT autosave path stopped copying everything twice.
- `/save` no longer blocks the main thread (budgeted drain with progress, room-paced queues, stop watchdog), LevelDB point lookups read one block off a cached table view, and the SaveProfiler stage probes expose the whole save pipeline in `/status`.
- The relight sweep is gated and liquid block updates are batched during chunk storms.
- MOB AI statistics and spawn pre-generation progress are reported only in debug mode, and the console was reset to the operator-facing minimum with every trace behind it.
- The legacy C plugin ABI was removed: native plugins load through the C API entry point without ABI hash validation, and no ABI hash is computed or stamped anymore.
- One generic entity row (with the Genisys NBT field set) for mobs and plugin bodies; the specialized NPC system was removed in favor of the generic entity engine.
- The chat rate gate was removed so rapid messages are delivered, and the colored console lost its phantom blank line while mirroring game chat.
- Linux x86-64 builds are host-portable (pinned to a glibc 2.31 sysroot), and the LevelDB engine's POSIX seams ride platform shims so Windows compiles and saves behave like the rest.

### Fixed
- Generated chests invisible on the 0.15 client: the chunk stream carries its tile NBT on one ordered channel, the tiles of streamed chunks are re-synced after spawn, and the era chest spawn compound reaches the client; the village blacksmith furnace renders again.
- The join SIGSEGV on unregistered block ids: `Block::get()` is never null and the ids real worlds carry are registered.
- The multiworld player-visibility handoff (the departed body leaves the old world's viewers, the arrival reaches the destination's) with world-scoped gates, and the client clock pins to the destination world's time on every transport.
- Knockback killed by uninitialized Inf garbage in entity position/motion; the hurt flash reaches viewers including creative attackers; a bow slot write no longer moves the held position or blanks the link.
- Dropped items: the vanilla pickup volume, era throw motion for player drops, free-fall sinking in water with any-depth currents and flow riding, and vanilla buoyancy and XP orb initial motion.
- Creepers: the swell direction the vanilla client tracks, the swell reset so hurt flash and death render correctly, and the fuse armed while a survival player is close.
- Mob movement: collision swept across the full motion volume, leading-edge probing for step-up jumps, era hit feedback, vanilla speeds, body rotation and per-tick physics; and the chunk-residency gate that shifted chunk coordinates twice.
- The mob immunity window read at server tick zero, blast rays rated against the reference block resistances, TNT motion synced to the reference update cadence, and blast victims pushed after the damage attempt.
- Fall damage aligned with the reference formula; instant splash potions landing at full strength; zeroed effect REMOVE packets; the era hunger tick; era mining speed, resistance clamp and health boost; speed and slowness now changing real mob movement.
- A falling block landing in liquid no longer replaces the liquid; `isChunkLoaded` no longer takes chunk coordinates as block coordinates; one blocked socket send no longer starves the rest (`MSG_DONTWAIT`).
- Concurrent generation reproduces the vanilla chunk order exactly (three shared-state races fixed, neighbor spills taking the store mutex only), and NEON kernels use the ACLE `vcvtq_s32_f32` conversion.
- Windows: the native plugin loader build, the plugin descriptor crossing DLLs as pure C-ABI, the Debug/Release CRT mix refusal, three monolithic link problems, and the missing POSIX seams (`dirent.h`, the UCRT `rename()` overwrite) behind platform shims.
- Text: the `%` marker on `TYPE_TRANSLATION` keys, and color prefixes kept without it.

### Notes
- Compared against Beta v1.0.3.
- One version system: the CurseStone release version is the plugin API version — CurseStone API 2.0.0. Plugins stamped for an older major API are rejected at load and must be rebuilt against the 2.0.0 SDK.
- The legacy C plugin ABI was retired; native plugins load through the versioned C API table, and no ABI hash is validated.
- Target client: Minecraft: Pocket Edition 0.15.x.
- Network protocol: 84.
- CurseStone is server software and does not implement every vanilla Minecraft mechanic.
- Some features may require additional in-game testing to verify complete client compatibility.
