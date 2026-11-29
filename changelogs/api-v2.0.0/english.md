# Plugin API 2.0.0 — the legacy C ABI v1 is removed

CurseStone plugin API generation 2.0.0 (`CURSESTONE_API` moved from
1.0.3 to 2.0.0: major, breaking).

### Removed
- The legacy C plugin ABI v1: the pure-C header (`NativeAPI.h`, the
  `CsPluginVTable` / `CsPluginApi` pointer tables, `CS_PLUGIN_ENTRY` /
  `CurseStonePlugin_entry`), its loader (`NativePlugin`,
  `NativeCommand`) and the reference plugin (`plugins/HelloNative/`,
  the `cursestone-example-plugin` target) are gone. There is no shim:
  a bare library without the SDK entry symbols is refused at load with
  the actionable diagnostic 1008 ("this .so is not a CurseStone SDK
  plugin; rebuild it against cursestone::sdk").

### Migration
- Port to the class-based SDK: link `cursestone::sdk`, subclass
  `cs::Plugin`, stamp `CS_PLUGIN`. The worked table lives in
  `docs/plugin-api/migration.md`; the ported example is
  `plugins/HelloCpp/`.

### Also in this generation (additive, F1..F10)
- The exported SDK: `cs::Server` facade, events with priorities, the
  register() registries, packet hooks, inter-plugin services, trusted
  Lua, ABI-hash validation, the complete entity/item/block class API
  with entity factories, and the `<cursestone/core/...>` real-class
  header mirror for external plugins.
