#!/usr/bin/env python3
"""plugin_api — the CurseStone plugin API test suite driver (F2).

Boots the real server binary against a throwaway data dir that contains
the class-based test plugins (TestBase, TestDep, TestMissingDep), the
Lua dependency test plugin (TestLuaDep) and a legacy C ABI smoke plugin
when one is provided, drives the console through stdin, and asserts the
observable behavior in the server log:

  1. TestBase loads and enables BEFORE TestDep and TestLuaDep even
     though both sort alphabetically first — the dependency graph is
     what ordered them (native descriptor + plugin.yml sources).
  2. TestBase's config round-trip (set/save/reload/read back) logs the
     stored values.
  3. TestMissingDep is REFUSED: the code-1009 missing-dependency
     diagnostic appears and none of its hooks run.
  4. Everything shuts down cleanly on the console "stop" command.

Usage:
  run_tests.py <server-binary> <TestBase.so> <TestDep.so> \
               <TestMissingDep.so> <TestEvents.so> <TestWrongHash.so> <lua-plugins-dir>
               [EntityProbe.so] [LegacyShell.so] [TestThrow.so]
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time

def cursestone_yml(packet_hooks: bool) -> str:
    return ("settings:\n  debug-mode: false\n  plugin-packet-hooks: "
            + ("true" if packet_hooks else "false")
            + "\nworld:\n  format: \"anvil\"\n  generator: \"flat\"\n")

SERVER_PORT = 19156

SERVER_PROPERTIES = (
    "motd=PluginApiTest\nserver-port=" + str(SERVER_PORT) + "\nmax-players=5\n"
    "view-distance=4\ngamemode=1\nworld-name=world\n"
)

# The wire client for the touch-tap stage lives with the other protocol-84
# test clients in tools/ (same RakNet + login machinery the bot checks
# use); this driver only needs the Client class from it.
REPO_ROOT = os.path.dirname(os.path.dirname(os.path.dirname(
    os.path.abspath(__file__))))

# InteractPacket (0x1E) action byte: 2 = left click, which is exactly what
# a touch client sends for a plain tap on an entity.
INTERACT_PACKET = 0x1E
ACTION_LEFT_CLICK = 2

# server.log is written in the data path (see MainLogger init in
# Server::start); this test never needs the console mirror.
LOG_CANDIDATES = ("server.log", "logs/server.log")


def dump_crashdumps(log_path):
    """Prints every crashdump the boot wrote next to the log — the
    SIGABRT frame list is the only diagnostic the sandbox cannot
    reproduce for platform-specific crashes."""
    import glob as _glob
    import json as _json
    root = os.path.dirname(os.path.abspath(log_path))
    for dump in sorted(_glob.glob(os.path.join(root, "crashdumps", "*.json"))):
        try:
            with open(dump, "r", errors="replace") as f:
                text = f.read()
            print(f"--- crashdump {os.path.basename(dump)} ---")
            try:
                parsed = _json.loads(text)
                for key in ("signal", "crashReason", "thread", "stack",
                            "frames", "callstack", "modules"):
                    if key in parsed:
                        print(f"    {key}: {json.dumps(parsed[key])[:2000]}")
                if not any(k in parsed for k in
                           ("signal", "crashReason", "thread", "stack",
                            "frames", "callstack", "modules")):
                    print("    " + text[:2000])
            except ValueError:
                print("    " + text[:2000])
        except OSError as exc:
            print(f"    crashdump unreadable: {exc}")


def wait_for(log_path, needles, timeout, all_of=True):
    """Poll the log until every (all_of) or any needle appears.

    Returns True on success, False on timeout. The log file may not
    exist yet during the first milliseconds — treat that as empty.
    On a timeout the log tail is printed IMMEDIATELY: ctest carries it
    even when a later stage (or the 300s ceiling) kills the driver, and
    the log IS the diagnostic on a foreign platform.
    """
    deadline = time.time() + timeout
    while time.time() < deadline:
        try:
            with open(log_path, "r", errors="replace") as f:
                text = f.read()
        except OSError:
            text = ""
        hit = all(needle in text for needle in needles) if all_of else any(
            needle in text for needle in needles)
        if hit:
            return True
        time.sleep(0.2)
    print(f"--- wait_for TIMEOUT ({timeout}s) for {needles} ---")
    try:
        with open(log_path, "r", errors="replace") as f:
            tail = f.read().splitlines()[-40:]
        for line in tail:
            print(f"    {line}")
    except OSError as exc:
        print(f"    server.log tail unavailable: {exc}")
    dump_crashdumps(log_path)
    return False


def tap_plugin_body(log_path, eid, timeout=30.0):
    """Logs a real protocol-84 client in and taps `eid` once.

    This is the WIRE route into Player::handleInteract (a touch client
    sends a plain tap as InteractPacket action 2), so the marker it waits
    for proves the tap reached PlayerInteractEntityEvent through the real
    packet path — not a direct bus fire from a console command.

    Returns None on success or an error string; never raises for a client
    problem, so the driver can report it as a normal failure.
    """
    import struct
    tools_dir = os.path.join(REPO_ROOT, "tools")
    if tools_dir not in sys.path:
        sys.path.insert(0, tools_dir)
    try:
        from door_bed_flow_check import (Client as GameClient,
                                         PLAYER_ACTION_SPAWN_SAME_DIMENSION)
    except Exception as exc:  # noqa: BLE001 - report, never crash the suite
        return f"tap client unavailable ({exc})"

    client = None
    try:
        for _ in range(3):
            client = GameClient("127.0.0.1", SERVER_PORT, "TapProbe")
            if client.handshake() and client.login():
                break
            client.stop_keepalive()
            try:
                client.sock.close()
            except OSError:
                pass
            client = None
            time.sleep(1.0)
        if client is None:
            return "tap client could not log in"
        # START_GAME carries the runtime id; handleInteract is gated on
        # spawned_, so the tap must not be sent before it arrives.
        deadline = time.time() + 15.0
        while time.time() < deadline and client.eid == 0:
            client.drain(0.2)
        if client.eid == 0:
            return "tap client never received START_GAME"
        # Complete the spawn exactly like a real client: the server only
        # treats the body as a live actor after the same-dimension spawn
        # action, and spawned_ gates handleInteract.
        client.drain(4.0)
        client.player_action(PLAYER_ACTION_SPAWN_SAME_DIMENSION)
        client.drain(1.5)
        client.send_game(bytes([INTERACT_PACKET, ACTION_LEFT_CLICK]) +
                         struct.pack(">q", eid))
        client.drain(1.0)
    finally:
        if client is not None:
            client.stop_keepalive()
            try:
                client.sock.close()
            except OSError:
                pass

    if not wait_for(log_path, [f"[TestBase] tap: action=2 eid={eid} "
                               f"type=92 body=1 player=1"], timeout):
        return ("a plain tap (InteractPacket action 2) never reached "
                "PlayerInteractEntityEvent on the plugin body")
    return None


def main(argv):
    # Diagnostics must SURVIVE a ctest kill: stdout is block-buffered
    # under a pipe, and the 300s ceiling discards buffered output. Line
    # buffering keeps every print visible as it happens.
    try:
        sys.stdout.reconfigure(line_buffering=True)
    except (AttributeError, OSError):
        pass
    # Optional trailing arguments (F10/F2/F15.3):
    #   9th:  the external EntityProbe .so built as a standalone CMake
    #         project against the INSTALLED SDK — rides every boot and
    #         the F10 stages run.
    #   10th: the bare legacy C ABI shell library (code-1008 refusal).
    #   11th: TestThrow — the F15.3 cross-boundary exception plugin.
    #   12th: TestCrtDebug — the W3 CRT banner regression plugin
    #         (refused with code 1011 on Windows, accepted on Linux).
    if len(argv) not in (8, 9, 10, 11, 12):
        print(__doc__)
        return 2
    server_bin, test_base, test_dep, test_missing, test_events, test_wrong_hash, lua_dir = \
        argv[1:8]
    probe_so = argv[8] if len(argv) >= 9 else None
    legacy_shell = argv[9] if len(argv) >= 10 else None
    test_throw = argv[10] if len(argv) >= 11 else None
    test_crt = argv[11] if len(argv) >= 12 else None
    # The probe argument may be the LIBRARY FILE or its BUILD DIRECTORY
    # (multi-config generators nest it under <config>/): locate it either
    # way so the suite is generator-proof.
    if probe_so and os.path.isdir(probe_so):
        import glob as _glob
        suffixes = (".so", ".dll", ".dylib")
        hits = sorted(f for f in _glob.glob(os.path.join(probe_so, "**",
                                                         "EntityProbe*"))
                      if os.path.isfile(f) and f.lower().endswith(suffixes))
        probe_so = hits[0] if hits else None

    global PACKET_HOOKS
    PACKET_HOOKS = os.environ.get("PLUGIN_API_PACKET_HOOKS", "0") == "1"
    label = "packet-hooks ON" if PACKET_HOOKS else "packet-hooks OFF"

    server_bin = os.path.abspath(server_bin)
    if not os.path.isfile(server_bin):
        print(f"FAIL: server binary not found: {server_bin}")
        return 2
    for so in (test_base, test_dep, test_missing, test_events, test_wrong_hash):
        if not os.path.isfile(so):
            print(f"FAIL: test plugin not found: {so}")
            return 2
    if test_throw and not os.path.isfile(test_throw):
        print(f"FAIL: TestThrow plugin not found: {test_throw}")
        return 2
    if test_crt and not os.path.isfile(test_crt):
        print(f"FAIL: TestCrtDebug plugin not found: {test_crt}")
        return 2
    if not os.path.isdir(lua_dir):
        print(f"FAIL: lua plugins dir not found: {lua_dir}")
        return 2

    runtime = tempfile.mkdtemp(prefix="plugin_api_")
    os.makedirs(os.path.join(runtime, "plugins"))

    # Static config: flat world (fast boot), fixed port, tiny view
    # distance. The port is ours: ctest runs the suite serially.
    with open(os.path.join(runtime, "cursestone.yml"), "w") as f:
        f.write(cursestone_yml(PACKET_HOOKS))
    with open(os.path.join(runtime, "server.properties"), "w") as f:
        f.write(SERVER_PROPERTIES)

    # Plugins: the three class-based natives + every folder under the
    # lua dir (each subdirectory is one Lua plugin, copied by name).
    for so in (test_base, test_dep, test_missing, test_events, test_wrong_hash):
        shutil.copy(so, os.path.join(runtime, "plugins", os.path.basename(so)))
    # F15.3: the cross-boundary exception plugin rides every boot too —
    # it is refused at enable (hook throw) but its listeners run first.
    if test_throw:
        shutil.copy(test_throw, os.path.join(runtime, "plugins", os.path.basename(test_throw)))
    # W3: the CRT banner regression plugin rides every boot too.
    if test_crt:
        shutil.copy(test_crt, os.path.join(runtime, "plugins", os.path.basename(test_crt)))
    # The C-ABI-removal regression: a bare .so without the SDK entry must
    # be refused with the actionable diagnostic (code 1008).
    if legacy_shell:
        if not os.path.isfile(legacy_shell):
            print(f"FAIL: legacy shell library not found: {legacy_shell}")
            return 2
        shutil.copy(legacy_shell,
                    os.path.join(runtime, "plugins", os.path.basename(legacy_shell)))
    for entry in os.listdir(lua_dir):
        src = os.path.join(lua_dir, entry)
        if os.path.isdir(src):
            shutil.copytree(src, os.path.join(runtime, "plugins", entry))
    # The F10 external probe: built against the installed SDK, no src/.
    if probe_so and not os.path.isfile(probe_so):
        print(f"FAIL: external probe plugin not found: {probe_so}")
        return 2
    if probe_so:
        shutil.copy(probe_so, os.path.join(runtime, "plugins", os.path.basename(probe_so)))

    failures = []
    proc = None
    try:
        log_path = None
        proc = subprocess.Popen(
            [server_bin, "--data", runtime],
            stdin=subprocess.PIPE,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
            cwd=runtime,
        )
        # The log lands in the data path root; detect the exact name once
        # it appears (candidates above, server may nest under logs/).
        deadline = time.time() + 20
        while time.time() < deadline and log_path is None:
            for cand in LOG_CANDIDATES:
                p = os.path.join(runtime, cand)
                if os.path.isfile(p):
                    log_path = p
                    break
            time.sleep(0.2)
        if log_path is None:
            print("FAIL: server never wrote a log file")
            return 1

        # --- 1. all expected plugins report enabled ---
        # Native backends log "Plugin enabled: ..." (info); the Lua
        # backend logs it at debug level only, so its observable line is
        # the stage item "+ <Name> v<version> Enabled!" (info level).
        # TestBase must come BEFORE TestDep and TestLuaDep despite the
        # alphabetical scan order putting TestDep/TestLuaDep first.
        if not wait_for(log_path, ["Plugin enabled: TestBase",
                                   "Plugin enabled: TestDep",
                                   "+ TestLuaDep v1.0.0 Enabled!"], 120):
            failures.append("not every expected plugin reached 'Plugin enabled:'")
        text = open(log_path, errors="replace").read()
        i_base = text.find("Plugin enabled: TestBase")
        i_dep = text.find("Plugin enabled: TestDep")
        i_lua = text.find("+ TestLuaDep v1.0.0 Enabled!")
        if i_base != -1 and i_dep != -1 and i_base > i_dep:
            failures.append("dependency order broken: TestDep enabled before TestBase")
        if i_base != -1 and i_lua != -1 and i_base > i_lua:
            failures.append("dependency order broken: TestLuaDep enabled before TestBase")

        # --- 2. config round-trip values ---
        if not wait_for(log_path, [
                "enabled: config.greeting=hello from the base plugin answer=42 flag=1"], 10):
            failures.append("TestBase config round-trip values missing from log")

        # --- 2b. F4 events: priority ladder, ignoreCancelled, custom event,
        # plugin lifecycle observation ---
        if not wait_for(log_path, [
                "[TestEvents] lowest saw counter=1",
                "[TestEvents] high saw counter=1 (expected 1)",
                "[TestEvents] monitor saw final=11 (expected 11)",
                "[TestEvents] custom event done: high=1 monitor=1",
                "[TestEvents] ignoreCancelled held=1",
                "[TestEvents] saw PluginEnable: TestDep (native)"], 10):
            failures.append("F4 event markers (priority/ignoreCancelled/custom/"
                            "lifecycle) incomplete")

        # --- 2c. F3 facade: real world object + manager pointers ---
        if not wait_for(log_path, ["[TestBase] f3: defaultWorld=world worlds=1",
                                   "[TestBase] f3: tps=20"], 10):
            failures.append("cs::Server facade (world object / manager surface) not proven")

        # --- 2d. F5 registries: entity type, generator, effect, recipe,
        # command; the command exercise runs through the console ---
        if not wait_for(log_path, [
                "[TestBase] registry: entity=1 dupRefused=1",
                "[TestBase] registry: body=1",
                "[TestBase] registry: generator=1 dupRefused=1",
                "[TestBase] registry: effect=1 validIds=1",
                "[TestBase] registry: recipe=1",
                "[TestBase] registry: command=1"], 10):
            failures.append("F5 registry registration markers incomplete")

        # Drive the registered /plugtest command through the console: it
        # spawns the custom entity, matches the custom recipe and loads a
        # world with the custom generator.
        try:
            proc.stdin.write(b"plugtest\n")
            proc.stdin.flush()
        except (BrokenPipeError, OSError):
            failures.append("console stdin closed before 'plugtest' could be sent")
        if not wait_for(log_path, [
                "plugtest: spawn eid=", " name=plugin_bot health=30",
                "plugtest: recipe match=1",
                "plugtest: generator world=1"], 30):
            failures.append("F5 /plugtest command exercise incomplete")

        # --- 2e. F6 capability gate: granted only when the operator flag is on ---
        expected_hooks = "hooks: granted=1 armed=1" if PACKET_HOOKS else "hooks: granted=0 armed=0"
        if not wait_for(log_path, [expected_hooks], 10):
            failures.append(f"F6 packet-hooks gate marker missing (expected {expected_hooks!r})")

        # --- 2f. F7 inter-plugin: getPlugin + service lookup ---
        if not wait_for(log_path, [
                "plugtest: getPlugin=TestDep enabled=1 service=42"], 10):
            failures.append("F7 inter-plugin markers missing (getPlugin/service)")

        # --- 2g. F8 Lua: trusted mode, shared registries, custom events ---
        if not wait_for(log_path, [
                "[TestLuaRegistries] trusted io ok (os.time=",
                "[TestLuaRegistries] lua custom event fired=1",
                "[TestLuaRegistries] lua entity: registered=1 spawnEid=",
                "[TestLuaRegistries] lua priority registration ok"], 10):
            failures.append("F8 Lua trusted/registry/custom-event markers missing")

        # The sandboxed plugin's infinite loop must trip the circuit
        # breaker: it never enables, and a diagnostic explains why.
        if "TestLuaSandbox v1.0.0 Enabled" in text:
            failures.append("sandbox breaker failed: TestLuaSandbox enabled anyway")
        if "limit exceeded" not in text and "instruction limit" not in text:
            failures.append("sandbox breaker diagnostic missing")

        # --- 2h. wrong ABI hash refused, no hooks ran ---
        if "ABI hash mismatch" not in text:
            failures.append("wrong-ABI-hash diagnostic (code 1010) not reported")
        if "MUST NOT HAPPEN" in text:
            failures.append("TestWrongHash hooks ran despite the hash mismatch")

        # --- 2h2. the legacy C ABI removal: a bare .so without the SDK
        # entry symbols is refused with the actionable diagnostic ---
        if legacy_shell and ("this .so is not a CurseStone SDK plugin" not in text or
                             "rebuild it against cursestone::sdk" not in text):
            failures.append("legacy C ABI rejection diagnostic (code 1008) missing")

        # --- 2i. F10 entity API: external probe ---
        # The external EntityProbe (built against the installed SDK)
        # subclasses Entity/Living/Human/Item/Block, registers them
        # through the factory registry and exercises the object layer
        # through the console command.
        if probe_so:
            for action, needles in (
                ("spawn", ["[EntityProbe] spawn: Entity=", " Living=",
                           " subclass: Entity=1 Living=1 Human=1 skin=1 Item=1 Block=1",
                           # The era-client crash shape: a plain
                           # entity::Human with EMPTY skin fields spawned
                           # through the generic creation path resolves to
                           # the canonical default blob (the player-list
                           # ADD entry is the texture the client parses)
                           # and the wire name drops control characters.
                           # The object keeps the full tag. skinBytes=8192
                           # ok=1 pins the resolution AND the success flag
                           # in one needle.
                           " npcspawn: eid=", " skinBytes=8192 ok=1",
                           " npcwire: wire=1 blob=1"]),
                ("damage", ["[EntityProbe] damage: result=1 objectHealth=20.0 byEntity=1"]),
                ("interact", ["[EntityProbe] interact: seen=1 cancelled=0"]),
                ("nofactory", ["[EntityProbe] nofactory: rejected=1"]),
            ):
                try:
                    proc.stdin.write(f"plugent {action}\n".encode())
                    proc.stdin.flush()
                except (BrokenPipeError, OSError):
                    failures.append(f"console stdin closed before 'plugent {action}'")
                if not wait_for(log_path, needles, 30):
                    failures.append(f"F10 EntityProbe stage '{action}' markers missing")

        # --- 2j. F11 descriptor surface: parity, benchmark, stale
        # handles, capabilities and the callback bridge ---
        if not wait_for(log_path, [
                "[TestLuaSurface] parity ok present=",
                "[TestLuaSurface] benchmark: generated=",
                "[TestLuaSurface] stale entity handle refused=1",
                "[TestLuaSurface] callback fired",
                "[TestLuaCaps] sandbox blockId=1 damageEntity=0 entityObject=0"], 30):
            failures.append("F11 descriptor surface markers missing (parity/benchmark/"
                            "stale/caps)")

        # The stale handle must be refused WITH the stale diagnostic (the
        # %llu pushfstring bug used to replace it with a format error).
        if "errStale=1" not in text:
            failures.append("F13 stale-handle diagnostic missing (errStale=1 expected)")

        # G2/G4 global capability split for a sandboxed VM: Sandbox rows
        # present, Trusted rows hidden.
        if not wait_for(log_path, [
                "[TestLuaCaps] globals log=1 tip=1 kick=1 data=1 registries=1 "
                "events=1 sched=1 unloadWorld=1 broadcast=1"], 10):
            failures.append("F13 global capability markers missing "
                            "(sandbox: Sandbox rows present, Trusted hidden)")

        # The generic parity walk must end with zero missing rows — any
        # descriptor entry the generated binder forgot to register is a
        # hard failure (F13-G1).
        import re as _re2
        _m2 = _re2.search(r"parity ok present=(\d+) missing=(\d+)", text)
        if _m2:
            if int(_m2.group(2)) != 0:
                failures.append(f"F13 parity walk: {_m2.group(2)} descriptor rows missing in Lua")
        else:
            failures.append("F13 parity numbers missing")

        # The generated-vs-manual benchmark: both paths must complete the
        # 1000-call loop in under a loose second (they are C++ calls).
        _t = open(log_path, errors="replace").read()
        import re as _re
        _m = _re.search(r"benchmark: generated=([0-9.]+)ms manual=([0-9.]+)ms", _t)
        if _m:
            gen, man = float(_m.group(1)), float(_m.group(2))
            if gen > 1000 or man > 1000:
                failures.append(f"F11 benchmark regression: generated={gen}ms manual={man}ms")
        else:
            failures.append("F11 benchmark numbers missing")

        # --- 2j2. F10 touch: a plain tap on a plugin body. A phone sends
        # a tap as InteractPacket action 2 (attack); the body /plugtest
        # spawned through the factory registry has BOTH a record and an
        # entity object, which is exactly the shape that used to fall
        # through to the melee pipeline and never reach the plugin. The
        # tap goes over the wire with a real logged-in client.
        if not PACKET_HOOKS:
            tap_text = open(log_path, errors="replace").read()
            body_m = re.search(r"plugtest: body eid=(-?\d+)", tap_text)
            if not body_m or int(body_m.group(1)) < 0:
                failures.append("touch tap: /plugtest did not spawn a plugin body")
            else:
                tap_err = tap_plugin_body(log_path, int(body_m.group(1)))
                if tap_err:
                    failures.append(f"touch tap: {tap_err}")

        # --- 2k. F15.3 cross-boundary exceptions: a plugin listener
        # throws std::runtime_error; the CORE's dispatch (inside the
        # executable in monolithic mode) catches it and keeps the rest of
        # the chain alive; then the hook throw is caught by the server's
        # SdkPlugin::enable and the plugin is discarded. The cancellable
        # marker proves plugin-side RTTI against a core class.
        if test_throw:
            if not wait_for(log_path, [
                    "[TestThrow] throw-listener before-boom ran cancellable=1",
                    "[Events] Un listener lanzo una excepcion durante ThrowEvent: "
                    "cross-boundary-boom",
                    "[TestThrow] throw-listener after-boom ran",
                    "[TestThrow] plugin saw dispatch return",
                    "[TestThrow] onEnable threw an exception: hook-boom"], 10):
                failures.append("F15.3 cross-boundary exception markers incomplete")
            late = open(log_path, errors="replace").read()
            if "Plugin enabled: TestThrow" in late:
                failures.append("TestThrow enabled despite the hook throw "
                                "(the server must discard it)")

        # --- 2l. W3 CRT banner: a plugin stamped with a CRT
        # configuration that disagrees with the server's must be refused
        # with the code-1011 diagnostic BEFORE any of its hooks run —
        # but only where CRT banners exist at all. Windows (MSVC): the
        # Release server refuses the Debug-banner plugin. Linux/Android:
        # both banners are empty, so the same binary loads and enables.
        if test_crt:
            late = open(log_path, errors="replace").read()
            if os.name == "nt":
                if "CRT mismatch" not in late:
                    failures.append("W3 CRT mismatch refusal (code 1011) missing")
                if "crt-guard: hooks ran" in late:
                    failures.append("TestCrtDebug hooks ran despite the CRT refusal")
            else:
                if not wait_for(log_path, ["Plugin enabled: TestCrtDebug"], 10):
                    failures.append("W3: TestCrtDebug should load on this platform "
                                    "(empty CRT banners)")

        # --- 3. missing dependency refused, no hooks ran ---
        if "missing required dependency 'NoSuchPlugin'" not in text:
            failures.append("missing-dependency diagnostic (code 1009) not reported")
        if "TestMissingDep" in text and "MUST NOT HAPPEN" in text:
            failures.append("TestMissingDep hooks ran despite the missing dependency")

        # --- 4. clean console shutdown ---
        try:
            proc.stdin.write(b"stop\n")
            proc.stdin.flush()
        except (BrokenPipeError, OSError):
            failures.append("console stdin closed before 'stop' could be sent")
        rc = proc.wait(timeout=60)
        if rc != 0:
            failures.append(f"server exited with code {rc} on console 'stop'")
        # F10 teardown: the registry removed every factory type and the
        # worlds despawned the bodies (removeOwner runs after the plugin's
        # own onDisable, so the onDisable counters are expected non-zero —
        # the despawn + unregister lines are the teardown contract).
        if probe_so:
            text2 = open(log_path, errors="replace").read()
            if "[Registry] despawned " not in text2:
                failures.append("F10 EntityProbe teardown missing (no despawn line)")
            if "entity type 'probe_npc' unregistered" not in text2:
                failures.append("F10 EntityProbe teardown missing (types survived)")
        # F11 teardown: the callback refs were dropped with the plugin.
        text2 = open(log_path, errors="replace").read()
        if "[TestLuaSurface] disabled (callback refs dropped)" not in text2:
            failures.append("F11 callback cleanup marker missing")
    finally:
        if proc is not None and proc.poll() is None:
            proc.kill()
            proc.wait()
        # Preserve the runtime dir only on failure: it is the crash scene.
        if failures:
            print(f"runtime preserved at {runtime}")
            # Show the last log lines: the usual failure is a missing
            # marker, and the log IS the diagnostic (plugin load errors,
            # Lua errors, crash dumps).
            try:
                with open(log_path, "r", errors="replace") as f:
                    tail = f.read().splitlines()[-60:]
                print(f"--- server.log tail ({log_path}) ---")
                for line in tail:
                    print(line)
            except OSError as exc:
                print(f"server.log tail unavailable: {exc}")
            dump_crashdumps(log_path)
        else:
            shutil.rmtree(runtime, ignore_errors=True)

    if failures:
        print("FAIL plugin_api:")
        for f in failures:
            print(f"  - {f}")
        return 1
    print("PASS plugin_api (dependency order, config round-trip, "
          "missing-dep refusal, console shutdown)")
    return 0


if __name__ == "__main__":
    rc = main(sys.argv)
    if rc == 0 and os.environ.get("PLUGIN_API_BOTH_BOOTS", "1") == "1" \
            and os.environ.get("PLUGIN_API_PACKET_HOOKS", "0") != "1":
        # Second boot with the operator flag ON: the capability gate's
        # granted path. Run from this driver so a single ctest entry
        # covers both configurations.
        env = dict(os.environ, PLUGIN_API_PACKET_HOOKS="1", PLUGIN_API_BOTH_BOOTS="0")
        rc = subprocess.run([sys.executable, __file__] + sys.argv[1:], env=env).returncode
        if rc == 0:
            print("PASS plugin_api second boot (packet-hooks ON)")
    sys.exit(rc)
