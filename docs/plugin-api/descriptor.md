# The API descriptor — one list feeds the SDK and Lua (F11/F13)

`src/plugin/api/Descriptor.h` is the SINGLE export surface: one
X-macro line per exposed method (typed member rows and bridge rows).
The build-time generator turns those lines into everything else, so
adding a method to the descriptor exposes it to Lua without
hand-written bindings:

```cmake
# runs automatically during the build (Python stdlib only):
tools/gen_lua_bindings.py src/plugin/api/Descriptor.h <build>/generated
```

Generated artifacts (build directory, never committed):

| File | What it is |
| ---- | ---------- |
| `CsGeneratedBindings.cpp` | one typed lua_CFunction per method + the capability tables + the `csApi` handle getters; references the real C++ members, so a member that disappears **breaks the build** (SDK parity at compile time) |
| `cursestone-luals.lua` | the LuaLS autocompletion stub |
| `api-surface.md` | the per-class method table for docs |

## Class properties

```cpp
CS_DESC_GLOBAL(Server, "server")   // singleton class -> the Lua global table
CS_DESC_ALIAS(World, "CS.World")   // legacy metatable chains to the generated one
```

- **GLOBAL**: the class is a singleton table registered as a Lua global
  (`log`, `server`, `player`, `scheduler`, `plugin`, `data`,
  `commands`, `registries`, `events`). Its "methods" take the plugin
  context as their implicit self — no userdata handle — and still carry
  a capability per row (a sandboxed VM binds only the Sandbox rows).
- **ALIAS**: after the generated table is built, the legacy manual
  metatable's `__index` is CHAINED to the generated one (manual entries
  win, generated fills the gaps). The name-keyed legacy handles keep
  every descriptor method with one behavior per method for both handle
  kinds.

## Entry format

```cpp
// Typed row: generated trampoline calls self->member(...) — a member
// that disappears breaks the build.
X(World, "blockId", Sandbox, int32_t,
  (int32_t x, int32_t y, int32_t z), getBlockId)
// Bridge row: the committed lua_CFunction (declared in
// plugin/api/Bridges.h) is referenced directly in the generated tables;
// registration, capability, parity, stubs and docs stay generated.
XB(World, "setBlock", Sandbox, world_setblock)
CSX_HIDE(World, "rebuildMobBlobs")   // deliberately hidden
```

- **Capability**: `Sandbox` = callable from a sandboxed Lua plugin;
  `Trusted` = trusted only. A capability the VM lacks HIDES the method
  (absent from its table, not stubbed) — `TestLuaCaps` proves it.
- **Signature**: ret type + the parameter list with names. The
  vocabulary: strings, integers, floats, bool, `Vec3`, the handle types
  (`EntityRef`, `PlayerPtr`, `WorldPtr`), `DamageApply`.
- **Member**: the real C++ member the generated call reaches (defaulted
  arguments and shadowed members work: the generator calls it with the
  listed arguments only).

## Handles with generation

`csApi.defaultWorld()` / `.worlds()` / `.getPlayer(name)` /
`.getOnlinePlayers()` hand out generated handles: shared_ptr-backed
userdata with a generation counter. World unload, entity despawn and
player quit BUMP the counter — calling through a stale handle raises a
clean Lua error instead of dereferencing anything dead. Generated
functions also accept the legacy name-string handles the manual binding
hands out, so existing plugins keep working while the surface migrates.

## Callbacks

`world:afterTicks(ticks, fn)` and `scheduler.later/every` convert the
Lua function through the F11 callback registry (descriptor bridge rows
— callbacks are special ergonomics): the ref belongs to the PLUGIN, the
closure refuses to fire after disable, and `LuaPlugin::disable` drops
every ref. No Lua reference outlives its plugin.

## What stays hand-written (and why)

Everything that is more than one member call is a BRIDGE row — the
bodies are committed, the registration is generated. The full remaining
manual surface, each item justified and test-covered:

| What | Why it is not generated | Test |
| ---- | ----------------------- | ---- |
| the name-keyed `CS.Player` handle + dispatch mirror | a self-healing handle pattern: each call re-resolves the live player by name and answers nil/false after quit — different self semantics from the shared_ptr handles | every example exercises `player.*` on each boot |
| `plugin.api/.name/.author/.version` fields | per-plugin STATE stamped from LuaPlugin, not methods | every Lua plugin reads `plugin.name` |
| `import(path)` global function | a bare global function, not a table member | TestLuaDep module import |
| `events.CAUSE` constants | constants, not callables | TestLuaRegistries damage-cause flow |
| the string->typed-event dispatch inside `events.on` | one dynamic bridge by design (a descriptor row per event name would change the Lua call shape) | F4/F8 event markers, priority ladder |
| `resolveWorld` / `pushWorld` (the CS.World handle type) | handle type plumbing, not methods | stale world answers nil/false (suite boot markers) |
| `bindEventsCause` / `bindPluginFields` | stamps onto descriptor-created globals after bindGenerated | suite boot markers |

## Parity

Two checks guard the one-surface contract:

1. **Compile time**: the generated trampolines reference the real
   members — the build fails if a descriptor entry points at a missing
   member.
2. **Runtime**: the generated binder registers the descriptor surface
   as `csApiDescriptor` (data) and what this VM bound as
   `csApiMethods`; `TestLuaSurface` walks every entry and fails CI when
   a descriptor method is missing from the Lua tables (and
   `CSX_HIDE`d names must NOT appear).

## Status

The spike covered World + Player (+ a minimal Entity block for the
stale-handle proof): 1000 Lua→C++ calls cost 0.14 ms generated vs
0.13 ms through the manual name-keyed path (~0.15 µs per call), and the
generated translation unit adds one small file to the build. Extending
the descriptor over the remaining manual surface is the follow-up work
tracked in progress.md.
