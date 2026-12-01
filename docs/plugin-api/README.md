# CurseStone Plugin API (PMMP-style)

This directory documents the plugin API introduced on branch
`refactor-plugin-api`: no artificial limits, the REAL server classes
(`Server`, `EventManager`, `CommandMap`, `ServerScheduler`, `World`,
`Player`, registries) exposed to plugins, and registries a plugin can
ADD things to that the software does not ship.

| Document | Contents |
| -------- | -------- |
| [architecture.md](architecture.md) | How the SDK is built: libcursestone-sdk, CS_API visibility, the three plugin backends, threading. |
| [native-sdk.md](native-sdk.md) | The native SDK: `cs::Plugin`, the `CS_PLUGIN` macro, the `cs::Server` facade, dependency declarations. |
| [lua-api.md](lua-api.md) | The Lua surface: sandbox vs `trusted: true`, `events.on` with priority, plugin-defined custom events, the `registries` table. |
| [registries.md](registries.md) | Everything a plugin can REGISTER: entity types, items, blocks, recipes, generators, effects, commands, services, packet-hook arming. |
| [npc-wire-modes.md](npc-wire-modes.md) | NPC wire faces on protocol 84: the player face (the only custom-skin channel) vs the entity face (no PlayerListPacket, no AddPlayerPacket), the Genisys reference, and the test/visual-check split. |
| [floating-text.md](floating-text.md) | Floating text (the Genisys tag) on protocol 84: the invisible fake-player carrier, the era-84 metadata face, Genisys 0.15.10 vs GenisysPro (1.x constants are unportable), the API, and the test/visual-check split. |
| [events.md](events.md) | The event families, priorities, cancellation rules, custom events, and the packet hooks. |
| [versioning.md](versioning.md) | ABI stability: the API version, the ABI hash, what may move and what never does. |
| [descriptor.md](descriptor.md) | The single export surface: descriptor entries, generated Lua bindings, handles, capabilities and parity. |
| [migration.md](migration.md) | Porting guide: the removed legacy C ABI v1 and old Lua plugins to the current surface. |

> **Reminder for engine contributors:** the public API headers
> (`include/cursestone/` and the `src/` mirror) are frozen surface —
> internal fixes solve engine problems inside `src/*.cpp`, never by
> touching a header. The mandatory rules live in
> [CONTRIBUTING.md, "Public Plugin API Compatibility Rules"](../../CONTRIBUTING.md#4-public-plugin-api-compatibility-rules).

## The one-paragraph version

A plugin is a bare `.so`/`.dll` in `plugins/` (native) or a folder with a
`plugin.yml` (Lua). Native plugins subclass `cs::Plugin`, stamp a
descriptor with the `CS_PLUGIN` macro and link `cursestone::sdk`; the
server orders loads by the dependency graph (`depend` / `softdepend` /
`loadBefore`), injects a `cs::Server` facade that hands out REAL objects
(`World*`, `Player*`, the managers) and every callback runs on the main
thread with error isolation. Lua plugins run in a sandboxed VM by
default; `trusted: true` removes the sandbox and the VM limits. Both
languages write into the same extension registries (the legacy C ABI v1
was removed — see migration.md).

## Status

See [progress/progress.md](progress/progress.md) for the phase-by-phase
log (F1..F11), what was tested and the open risks.
