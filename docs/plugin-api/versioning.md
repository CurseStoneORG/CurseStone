# Versioning and ABI

## Three independent versions

| Value | What it governs | Where |
| ----- | --------------- | ----- |
| Project version (currently `1.0.4`) | the CurseStone server release line the repository carries; derived metadata (the SDK package version file) follows it | `CMakeLists.txt` `project(... VERSION ...)` |
| `CURSESTONE_API` (currently `2.0.0`) | the plugin-facing surface version; major moved to 2.0.0 when the legacy C ABI v1 was removed | `src/CurseStone.h` / `include/cursestone/Version.h` |
| `CURSESTONE_ABI_HASH` (MD5) | the class-based SDK: an exact header-content fingerprint | computed by CMake over every plugin-facing header (facades + the `<cursestone/core/...>` mirror) |

The axes are independent and must not be conflated: the project version
follows the published release line (1.0.x), while the API generation
already diverged from it when the C ABI v1 removal made 2.0.0 a breaking
major. Bumping one never bumps the others implicitly, and no version bump
authorizes publishing a release.

## The ABI hash (class-based SDK)

The `CS_PLUGIN` macro stamps `CURSESTONE_ABI_HASH` into the descriptor's
`abiHash` field (appended LAST to `cs::PluginDescriptor`). At load, the
server compares the claim against its own computed hash:

- NULL / `""` — no claim, accepted (pre-F8 descriptors keep loading).
- Equal — accepted.
- Different — REFUSED with diagnostic code 1010 naming BOTH hashes and
  the fix (rebuild against this SDK).

The value is computed at configure time from the sorted list of plugin
facing headers (`include/cursestone/*.h` plus every core header the
`<cursestone/core/...>` mirror installs), so ANY
header change (a new function, a re-ordered field, a changed comment is
NOT included — comments change the hash too, which is fine: the hash is
conservative) invalidates plugins built against the old headers. Editing
a public header re-runs CMake (`CMAKE_CONFIGURE_DEPENDS`). External
plugin projects read the value from the installed package:

```cmake
find_package(CurseStone 1.0 REQUIRED)
target_compile_definitions(MyPlugin PRIVATE CURSESTONE_ABI_HASH="${CurseStone_ABI_HASH}")
```

## The legacy C ABI v1 (REMOVED)

The C ABI v1 (the pure-C pointer-table surface with its version macro
and `apiSize` guard) was REMOVED in the 2.0.0 API generation: the header
and its loader are gone, and its version macro no longer exists. `CURSESTONE_API` moved 1.0.3 -> 2.0.0 (major) to mark the
break: a descriptor claiming `1.x` is refused by the major-version
check. See [migration.md](migration.md) for the port.

## Consumer-side checks a plugin should make

```cpp
// The loader refuses API and hash mismatches for you (codes 1002 /
// 1010). Nothing to check at runtime: the load either happened or
// produced a diagnostic explaining both sides.
```
