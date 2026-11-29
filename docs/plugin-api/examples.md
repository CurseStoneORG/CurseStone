# Examples and the test suite

## Shipped examples (plugins/)

| Plugin | Backend | Demonstrates |
| ------ | ------- | ------------ |
| `NpcDemo` | native SDK (F10) | the entity factory: a Human subclass with skin + nametag riding the HumanNpc wire face, spawned by type, a floating text and the look-at task. Built by `cursestone-example-npc`. |
| `HelloCpp` | class-based SDK | the SAME feature set through `cs::Plugin`: facade access, real-event listeners with MONITOR priority, a subclassed `/hcpp` command via `cs::registries::registerCommand`, a custom entity type via the shared registry, a repeating scheduler task cancelled on disable. Built by `cursestone-example-cpp`. |
| `SpawnProtection`, `FloatingTextDemo`, `MultiWorldTest` | Lua | the established Lua surface; they run unchanged on the new loader (and `TestLuaDep`-style manifests may declare `depend`). |

Both native examples are opt-in build targets and are compile-checked by
the plugin_api suite:

```sh
cmake --build build --target plugin_api_suite   # server + examples + test plugins
ctest -R plugin_api                              # the suite
```

## The suite (test/plugin_api/)

One ctest entry (`plugin_api`) boots the REAL server twice against a
throwaway data dir (packet hooks OFF, then ON), copies the test plugins
in, drives the console through stdin and asserts markers in server.log:

| Participant | What it proves |
| ----------- | -------------- |
| `TestBase.so` | F2 lifecycle + config round-trip; F3 facade (real world object, TPS); F5 registries (custom entity `plugin_bot` id 90 health 30, generator `plugvoid`, effect 40, recipe, `/plugtest` command — duplicates refused); F6 packet-hook gate (granted only with the operator flag); F7 `/plugtest` resolves `getPlugin("TestDep")` + its service |
| `TestDep.so` | hard dependency on TestBase (alphabetically first — only the graph can order it right) + exports the `testdep.answer` service (42) |
| `TestMissingDep.so` | missing hard dependency refused (E1009), zero hooks run |
| `TestEvents.so` | F4 priority ladder (LOWEST -> HIGH -> MONITOR = 1 -> 1 -> 11), `ignoreCancelled`, a plugin-defined custom event, cross-plugin `PluginEnableEvent` observation (`loadBefore TestDep`) |
| `TestWrongHash.so` | wrong ABI hash refused (E1010), zero hooks run |
| `TestLuaDep/` | Lua plugin.yml `depend` feeds the same graph |
| `TestLuaRegistries/` (trusted) | trusted io (os.time), custom event round-trip, custom entity spawned BY NAME through the shared registry, priority registration |
| `TestLuaSandbox/` | the instruction circuit breaker stops an infinite `onEnable`; the plugin never enables |
| `cursestone-example-cpp.so` | F9 migration: the class-based example enables on a real boot |
| `cursestone-example-plugin.so` | F9: the deprecated legacy ABI still loads, with the `[Deprecation]` warning |

Assertions also cover: dependency ordering (native + Lua), the F3 facade
values, F4 event markers, F5 `/plugtest` console exercise, F6 gate
markers in both boots, F7 service values, F8 trusted/sandbox/custom-event
markers, E1009/E1010 refusals with no hook side effects, and a clean
exit-0 shutdown.

## Running just this suite

```sh
cmake --build build --target plugin_api_suite
ctest -R plugin_api --output-on-failure
```

The full `tools/` harness and the rest of the test tree are NOT required
(the suite is deliberately isolated from them).
