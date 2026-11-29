# Plugin API rewrite — progress

Branch: `refactor-plugin-api` (from `stable` @ e81d1bf).
Goal: PMMP-style plugin API — no artificial limits, real server classes
(Server, Scheduler, CommandMap, EventManager, worlds, players, entities)
exposed to plugins, plus registries where a plugin can ADD things the
software does not ship.

Phases: F1 SDK exportable · F2 cs::Plugin + deps · F3 public Server ·
F4 events · F5 registries · F6 packet hooks · F7 inter-plugin · F8 Lua +
ABI hash · F9 migration. Windows (core lib + minimal exe) is the final,
optional phase.

---

## F1 — SDK exportable — DONE

What was done:

- `include/cursestone/CsExport.h`: the `CS_API` visibility macro.
  `CURSESTONE_SDK_BUILD` (defined by the sdk target only) flips it to
  `__declspec(dllexport)` on Windows; GNU/Clang/Android get
  `__attribute__((visibility("default")))`.
- CMake split: the whole core moved into the new SHARED library target
  `cursestone-sdk` (alias `cursestone::sdk`, soversion 1, `EXPORT_NAME
  sdk`). The `CurseStone` executable is now the thin launcher (main TU,
  signal wiring) linked against it. The pre-existing `ENABLE_EXPORTS ON`
  on the exe is kept; `-fvisibility=hidden` +
  `VISIBILITY_INLINES_HIDDEN` apply to the sdk target, so only
  CS_API-marked declarations leave the library.
  Bundled Lua is linked PRIVATE into the sdk (`POSITION_INDEPENDENT_CODE
  ON` — required for the shared link).
- CS_API marks for the launcher boundary (main() TU calls these across
  the library edge): `Server`, `CrashDump`, `Diagnostics`, `wizard::
  Installer`, `utils::MainLogger`, `mcp_main_logger_async_destroy`,
  `mcp_main_logger_get_instance`. Internal classes (PluginManager,
  ChunkManager, World...) stay hidden — verified with `nm -D`.
- Package: `install(TARGETS cursestone-sdk EXPORT CurseStoneTargets)`,
  `install(DIRECTORY include/cursestone)`, generated
  `CurseStoneConfig.cmake` / `CurseStoneConfigVersion.cmake`
  (SameMajorVersion) into `lib/cmake/CurseStone`; external plugin
  projects consume `find_package(CurseStone)` + `cursestone::sdk`.
- Tests: `test/plugin_api/` registered with CTest (label run:
  `ctest -R plugin_api`). First test `plugin_api_sdk_link` = external
  consumer shape: links `cursestone::sdk`, addresses exported
  singletons; any lost CS_API mark breaks it at link time.

Tests run:

- `ctest -R plugin_api` → `1/1 plugin_api_sdk_link ... Passed` (100%).
- Launcher smoke: `./CurseStone` boots and writes first-run config as
  before the split.

Decisions:

- One shared lib for the whole core (not per-module libs): single
  singleton space for plugins and server, one install target, no
  inter-module export matrix.
- The launcher keeps `ENABLE_EXPORTS` for backtrace symbolization; core
  frames resolve through the sdk's own debug info.
- Verified export surface: 245 exported `T` symbols after F1 (only
  CS_API-marked classes); World/PluginManager/ChunkManager stay hidden.

Risks / notes:

- Windows (core lib + minimal exe) is deferred to the final optional
  phase; MSVC paths are guarded but untested here.

What is next: F2 — `cs::Plugin` base class, `CS_PLUGIN` macro, plugin
descriptor with depend/softdepend/loadBefore and dependency-ordered
loading.
