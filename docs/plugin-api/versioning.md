# Versioning and ABI

## Three independent versions

| Value | What it governs | Where |
| ----- | --------------- | ----- |
| `CURSESTONE_API` (currently `1.0.3`) | the plugin-facing surface version, moves at release time | `src/CurseStone.h` / `include/cursestone/Version.h` |
| `CS_PLUGIN_ABI_VERSION` (1) | the legacy C ABI struct layouts (`CsPluginDesc`, `CsPluginApi`, group structs) | `src/plugin/NativeAPI.h` |
| `CURSESTONE_ABI_HASH` (MD5) | the class-based SDK: an exact header-content fingerprint | computed by CMake over the public headers + NativeAPI.h |

## The ABI hash (class-based SDK)

The `CS_PLUGIN` macro stamps `CURSESTONE_ABI_HASH` into the descriptor's
`abiHash` field (appended LAST to `cs::PluginDescriptor`). At load, the
server compares the claim against its own computed hash:

- NULL / `""` — no claim, accepted (pre-F8 descriptors keep loading).
- Equal — accepted.
- Different — REFUSED with diagnostic code 1010 naming BOTH hashes and
  the fix (rebuild against this SDK).

The value is computed at configure time from the sorted list of public
headers (`include/cursestone/*.h`) plus `src/plugin/NativeAPI.h`, so ANY
header change (a new function, a re-ordered field, a changed comment is
NOT included — comments change the hash too, which is fine: the hash is
conservative) invalidates plugins built against the old headers. Editing
a public header re-runs CMake (`CMAKE_CONFIGURE_DEPENDS`). External
plugin projects read the value from the installed package:

```cmake
find_package(CurseStone 1.0 REQUIRED)
target_compile_definitions(MyPlugin PRIVATE CURSESTONE_ABI_HASH="${CurseStone_ABI_HASH}")
```

## The legacy C ABI v1 (deprecated)

`CS_PLUGIN_ABI_VERSION` stays 1 and the vtable surface stays FROZEN: new
surface is appended to the END of the `CsPluginApi` group structs and
guarded by `apiSize` (a newer plugin compares `sizeof(CsPluginApi)` as
compiled against the server's `apiSize` before touching appended
fields). The legacy path keeps loading with a deprecation warning; it
receives bug fixes but NO new surface. The descriptor does NOT gain an
ABI-hash field (it has no size guard, so a trailing field would read
past v1 structs) — legacy validation stays `CURSESTONE_API`-only
(`apiCompatible`, exact or compatible claim).

## Consumer-side checks a plugin should make

```cpp
// cs:: API: the loader refuses API/hash mismatches for you. Nothing to
// check at runtime; the load either happened or produced a diagnostic.

// legacy C ABI: check the apiSize before touching appended functions:
if (api->apiSize < sizeof(CsPluginApi)) {
    // older server: only use the fields your header's prefix covers
}
```
