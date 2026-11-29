# The API descriptor — one list feeds the SDK and Lua (F11)

`src/plugin/descriptor/ApiDescriptor.h` is the SINGLE export surface:
one X-macro line per exposed method. The build-time generator turns
those lines into everything else, so adding a method to the descriptor
exposes it to Lua without hand-written bindings:

```cmake
# runs automatically during the build (Python stdlib only):
tools/gen_lua_bindings.py src/plugin/descriptor/ApiDescriptor.h <build>/generated
```

Generated artifacts (build directory, never committed):

| File | What it is |
| ---- | ---------- |
| `CsGeneratedBindings.cpp` | one typed lua_CFunction per method + the capability tables + the `csApi` handle getters; references the real C++ members, so a member that disappears **breaks the build** (SDK parity at compile time) |
| `cursestone-luals.lua` | the LuaLS autocompletion stub |
| `api-surface.md` | the per-class method table for docs |

## Entry format

```cpp
X(World, "blockId", Sandbox, int32_t,
  (int32_t x, int32_t y, int32_t z), getBlockId)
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

`world:afterTicks(ticks, fn)` (the one hand-written entry — callbacks
are special ergonomics) converts the Lua function through the F11
callback registry: the ref belongs to the PLUGIN, the closure refuses
to fire after disable, and `LuaPlugin::disable` drops every ref. No Lua
reference outlives its plugin.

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
