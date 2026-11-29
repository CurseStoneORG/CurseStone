#!/usr/bin/env python3
"""isolate_boot.py — staged boots that isolate a plugin-load crash.

The full plugin_api suite boots every plugin at once; when a
platform-specific crash happens during loadAll() the log only says
SIGABRT. This driver boots the REAL server several times, each with a
narrower plugin set, printing the log tail and any crashdump per stage:

  1. no plugins at all           (loader scan on an empty dir)
  2. one bare non-plugin library (the E1008 refusal path)
  3. one native SDK plugin       (peek + LoadLibrary + CS_PLUGIN hooks)
  4. one Lua plugin              (manifest read + VM open)

Exit code 2 names the first stage that crashed or never reached
"Plugins loaded"; every stage's evidence is printed as it happens.
"""
import glob
import os
import shutil
import subprocess
import sys
import tempfile
import time

LOG_CANDIDATES = ("server.log", "logs/server.log")


def line_buffered():
    try:
        sys.stdout.reconfigure(line_buffering=True)
    except (AttributeError, OSError):
        pass


def stage(server_bin, label, plugin_files):
    runtime = tempfile.mkdtemp(prefix="isolate_boot_")
    os.makedirs(os.path.join(runtime, "plugins"))
    with open(os.path.join(runtime, "cursestone.yml"), "w") as f:
        f.write('settings:\n  debug-mode: false\n  plugin-packet-hooks: false\n'
                'world:\n  format: "anvil"\n  generator: "flat"\n')
    with open(os.path.join(runtime, "server.properties"), "w") as f:
        f.write("motd=Isolate\nserver-port=19159\nmax-players=5\n"
                "view-distance=4\ngamemode=1\nworld-name=world\n")
    for src in plugin_files:
        dst = os.path.join(runtime, "plugins", os.path.basename(src))
        if os.path.isdir(src):
            shutil.copytree(src, dst)
        else:
            shutil.copy(src, dst)

    log_path = None
    proc = subprocess.Popen([server_bin, "--data", runtime],
                            stdin=subprocess.PIPE, stdout=subprocess.DEVNULL,
                            stderr=subprocess.DEVNULL, cwd=runtime)
    deadline = time.time() + 30
    while time.time() < deadline and log_path is None:
        for cand in LOG_CANDIDATES:
            p = os.path.join(runtime, cand)
            if os.path.isfile(p):
                log_path = p
                break
        time.sleep(0.2)

    crashed = False
    reached_plugins_loaded = False
    deadline = time.time() + 45
    while time.time() < deadline:
        try:
            with open(log_path, "r", errors="replace") as f:
                text = f.read()
        except OSError:
            text = ""
        if "Plugins loaded" in text:
            reached_plugins_loaded = True
            break
        if "Server crash" in text:
            crashed = True
            break
        time.sleep(0.2)
    try:
        proc.stdin.write(b"stop\n")
        proc.stdin.flush()
    except OSError:
        pass
    try:
        proc.wait(timeout=30)
    except subprocess.TimeoutExpired:
        proc.kill()

    try:
        with open(log_path, "r", errors="replace") as f:
            tail = f.read().splitlines()[-30:]
    except OSError:
        tail = []
    print(f"=== stage '{label}': "
          f"{'CRASH' if crashed else ('ok' if reached_plugins_loaded else 'never reached Plugins loaded')} ===")
    for line in tail:
        print(f"    {line}")
    for dump in sorted(glob.glob(os.path.join(runtime, "crashdumps", "*.json"))):
        with open(dump, "r", errors="replace") as f:
            for line in f.read().splitlines():
                if '"recent_errors"' in line or '"reason"' in line or '"trace"' in line:
                    print(f"    [dump] {line.strip()[:400]}")
    shutil.rmtree(runtime, ignore_errors=True)
    return crashed or not reached_plugins_loaded


def main(argv):
    line_buffered()
    if len(argv) < 3:
        print(__doc__)
        return 2
    server_bin = os.path.abspath(argv[1])
    lib_ext = ".dll" if os.name == "nt" else ".so"
    build_root = os.path.dirname(server_bin)

    # Stage sets: (label, [files])
    legacy = os.path.join(build_root, "test", "plugin_api",
                          "cursestone-legacy-shell" + lib_ext)
    stages = [
        ("empty", []),
    ]
    if os.path.isfile(legacy):
        stages.append(("legacy-shell-only", [legacy]))
    native = [p for p in argv[2:] if p.endswith(lib_ext)]
    lua_dirs = [p for p in argv[2:] if os.path.isdir(p)]
    if native:
        stages.append(("first-native-only", native[:1]))
    if lua_dirs:
        stages.append(("first-lua-only", [lua_dirs[0]]))
    if len(native) > 1:
        stages.append(("all-native", native))
    stages.append(("everything", [p for p in argv[2:]]))

    for label, files in stages:
        if stage(server_bin, label, files):
            print(f"ISOLATED: stage '{label}' reproduces the crash")
            return 2
    print("no stage reproduced the crash")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
