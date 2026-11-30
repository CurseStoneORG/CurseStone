#!/usr/bin/env python3
"""NPC persistence check for a local CurseStone server (Linux).

Proves that spawnHuman() NPCs are chunk state — stored INSIDE the world's
region files (.mca, each chunk's Entities NBT list, id="npc") — with FOUR
server boots over the SAME runtime directory and one fixture Lua plugin
(console-driven, no game client needed):

  boot 1  one NPC and one sheep are spawned; /save + stop; the region
          carries exactly one "npc" row next to the sheep row, with the
          full nametag (including a section-sign code) and the feet
          position the spawn call passed.
  boot 2  the NPC comes back: one live type-0 body at the saved spot, the
          same nametag through world.getEntityNameTag and the same skin
          pair through world.getEntitySkin (the default skin pair never
          rides disk — it re-resolves). A second NPC spawns in a far
          chunk and the first one is renamed; /save + stop; the region
          carries two npc rows, the renamed one carrying the new tag.
  boot 3  both NPCs restore (exactly two type-0 bodies — a repeated load
          never duplicates), both rows still on disk; the far NPC is
          removed; /save + stop; the removal wiped its row and only its
          row.
  boot 4  the removed NPC stays gone, the renamed one and the sheep stay.

Usage:
    python3 tools/npc_persistence_check.py [--server /path/to/CurseStone]
        [--host 127.0.0.1] [--port 19161] [--keep] [--verbose]

Exit code 0 = every check passed; 1 = at least one check failed.
"""
import argparse
import os
import re
import struct
import subprocess
import sys
import tempfile
import time
import zlib

sys.path.insert(0, __file__.rsplit("/", 1)[0])
from linux_login_check import Client as PingClient  # noqa: E402

SHEEP_ID = 13  # The sheep's protocol-84 network id (entity registry).

FIXTURE_PLUGIN_YML = """name: NpcPersistenceFixture
main: src/main.lua
api: 2.0.0
version: 1.0.0
author: Dr1xyDev
trusted: true
"""

FIXTURE_MAIN_LUA = """-- NpcPersistenceFixture: the console surface the NPC persistence
-- check drives. NPC A lives in chunk (0, 0) at absolute coordinates; NPC
-- B spawns 80 blocks east (chunk (5, 0)) so the per-chunk restore and
-- the far-chunk warm path both get exercised.
plugin.onEnable = function()
    commands.register("npcspawn", {description = "spawn an NPC at x,z with a nametag"},
        function(sender, args)
            local w = server.defaultWorld()
            local _, sy, _ = w:getSpawn()
            local x = tonumber(args[1] or "0") or 0
            local z = tonumber(args[2] or "0") or 0
            local tag = args[3] or "NPC"
            local eid = w:spawnHuman(x, sy + 0.5, z, tag, "", "", true)
            if not eid or eid == false or eid < 0 then
                commands.reply(sender, "NPCSPAWNFAILED " .. tostring(eid))
                return
            end
            commands.reply(sender, "NPCSPAWNED " .. tostring(eid))
        end)

    commands.register("npcwarm", {description = "force-load the chunk under x,z"},
        function(sender, args)
            local w = server.defaultWorld()
            local _, sy, _ = w:getSpawn()
            local x = tonumber(args[1] or "0") or 0
            local z = tonumber(args[2] or "0") or 0
            w:setBlock(x, sy + 8, z, 0, 0)
            commands.reply(sender, "NPCWARMED")
        end)

    -- Every live body of the world, NPCs (type 0) and vanilla mobs alike.
    commands.register("npclist", {description = "sorted id:type:x,y,z list"},
        function(sender, args)
            local w = server.defaultWorld()
            local parts = {}
            for _, m in ipairs(w:getEntities()) do
                parts[#parts + 1] = string.format("%d:%d:%.2f,%.2f,%.2f",
                                                  m.id, m.type, m.x, m.y, m.z)
            end
            table.sort(parts)
            commands.reply(sender, "NPCLIST " .. tostring(#parts) ..
                           "|" .. table.concat(parts, "|"))
        end)

    commands.register("npcprobe", {description = "read one entity's nametag and skin id"},
        function(sender, args)
            local w = server.defaultWorld()
            local id = tonumber(args[1] or "0")
            local tag = w:getEntityNameTag(id)
            local skin = w:getEntitySkin(id)
            local skinId = skin and skin.id or ""
            commands.reply(sender, "NPCPROBE " .. tostring(tag) .. "|" .. skinId)
        end)

    commands.register("npcrename", {description = "rename one NPC by id"},
        function(sender, args)
            local w = server.defaultWorld()
            local id = tonumber(args[1] or "0")
            local ok = w:setEntityNameTag(id, args[2] or "")
            commands.reply(sender, "NPCRENAMED " .. tostring(ok and 1 or 0))
        end)

    commands.register("npcremove", {description = "remove one entity by id"},
        function(sender, args)
            local w = server.defaultWorld()
            local id = tonumber(args[1] or "0")
            commands.reply(sender, "NPCREMOVED " ..
                           tostring(w:removeEntity(id) and 1 or 0))
        end)

    commands.register("sheepspawn", {description = "spawn n sheep in the home chunk"},
        function(sender, args)
            local w = server.defaultWorld()
            local _, sy, _ = w:getSpawn()
            local n = tonumber(args[1] or "0") or 0
            local ids = {}
            for i = 1, n do
                ids[#ids + 1] = w:spawnEntity("sheep", 5.5, sy + 0.5, 2.0)
            end
            commands.reply(sender, "SHEEPSPAWNED " .. table.concat(ids, ","))
        end)

    return true
end

return plugin
"""


def wait_pred(pred, seconds):
    end = time.time() + seconds
    while time.time() < end:
        if pred():
            return True
        time.sleep(0.05)
    return pred()


def log_line(path, pattern, since_pos):
    """Scans the server log for a regex from `since_pos`; returns
    (match, new_pos)."""
    with open(path, "r", errors="replace") as f:
        f.seek(since_pos)
        data = f.read()
        pos = since_pos + len(data.encode("utf-8", "replace"))
    m = re.search(pattern, data)
    return (m, pos) if m else (None, pos)


# ----------------------------------------------------------------------
# Region (.mca) entity reader — proves the NPC rows really live inside
# the world's region files, not beside them. Same walker the mob
# persistence check uses, extended with the NPC-only fields.
# ----------------------------------------------------------------------

def _nbt_read_payload(buf, off, tag_id):
    """Reads one NBT payload (big-endian) at `off`; returns (value, new_off)."""
    if tag_id == 1:  # Byte
        return struct.unpack_from(">b", buf, off)[0], off + 1
    if tag_id == 2:  # Short
        return struct.unpack_from(">h", buf, off)[0], off + 2
    if tag_id == 3:  # Int
        return struct.unpack_from(">i", buf, off)[0], off + 4
    if tag_id == 4:  # Long
        return struct.unpack_from(">q", buf, off)[0], off + 8
    if tag_id == 5:  # Float
        return struct.unpack_from(">f", buf, off)[0], off + 4
    if tag_id == 6:  # Double
        return struct.unpack_from(">d", buf, off)[0], off + 8
    if tag_id == 7:  # ByteArray
        n = struct.unpack_from(">i", buf, off)[0]
        off += 4
        return bytes(buf[off:off + n]), off + n
    if tag_id == 8:  # String
        n = struct.unpack_from(">H", buf, off)[0]
        off += 2
        return buf[off:off + n].decode("utf-8", "replace"), off + n
    if tag_id == 9:  # List
        elem = buf[off]
        n = struct.unpack_from(">i", buf, off + 1)[0]
        off += 5
        out = []
        for _ in range(n):
            v, off = _nbt_read_payload(buf, off, elem)
            out.append(v)
        return out, off
    if tag_id == 10:  # Compound
        out = {}
        while True:
            child = buf[off]
            if child == 0:
                return out, off + 1
            nlen = struct.unpack_from(">H", buf, off + 1)[0]
            name = buf[off + 3:off + 3 + nlen].decode("utf-8", "replace")
            v, off = _nbt_read_payload(buf, off + 3 + nlen, child)
            out[name] = v
    if tag_id == 11:  # IntArray
        n = struct.unpack_from(">i", buf, off)[0]
        off += 4
        vals = struct.unpack_from(">%di" % n, buf, off) if n else ()
        return list(vals), off + 4 * n
    if tag_id == 12:  # LongArray
        n = struct.unpack_from(">i", buf, off)[0]
        off += 4
        vals = struct.unpack_from(">%dq" % n, buf, off) if n else ()
        return list(vals), off + 8 * n
    raise ValueError("unsupported NBT tag id %d" % tag_id)


def region_entities(region_path, cx, cz):
    """Returns the Entities list of chunk (cx, cz) from a region file:
    a list of dicts {id, pos(x,y,z), health, max_health, nametag, noai}.
    An unreadable or absent file comes back as None."""
    if not os.path.isfile(region_path):
        return None
    with open(region_path, "rb") as f:
        data = f.read()
    idx = (cx & 31) + (cz & 31) * 32
    raw = struct.unpack_from(">I", data, idx * 4)[0]
    sector_off = (raw >> 8) * 4096
    if sector_off == 0:
        return []
    length = struct.unpack_from(">I", data, sector_off)[0]
    compression = data[sector_off + 4]
    payload = data[sector_off + 5:sector_off + 4 + length]
    if compression == 2:
        payload = zlib.decompress(payload)
    elif compression == 1:
        import gzip
        payload = gzip.decompress(payload)
    else:
        raise ValueError("unknown region compression %d" % compression)
    # NBT file header: [tag id][u16 name length][name bytes]. The chunk
    # writer emits a root compound named "" — skip the header before the
    # compound payload, or the walk runs one End byte past the buffer.
    if len(payload) < 3 or payload[0] != 10:
        raise ValueError("chunk root is not a compound")
    name_len = struct.unpack_from(">H", payload, 1)[0]
    root, _ = _nbt_read_payload(payload, 3 + name_len, 10)
    level = root.get("Level", {})
    out = []
    for e in level.get("Entities", []):
        try:
            pos = e.get("Pos", [0.0, 0.0, 0.0])
            out.append({"id": e.get("id", ""),
                        "pos": (float(pos[0]), float(pos[1]), float(pos[2])),
                        "health": float(e.get("Health", 0.0)),
                        "max_health": float(e.get("MaxHealth", 0.0)),
                        "nametag": e.get("Nametag"),
                        "noai": e.get("NoAI")})
        except (KeyError, IndexError, TypeError, ValueError):
            continue
    return out


def main() -> int:
    ap = argparse.ArgumentParser(description="CurseStone NPC persistence check")
    ap.add_argument("--server", default="/tmp/cs_build/CurseStone")
    ap.add_argument("--host", default="127.0.0.1")
    ap.add_argument("--port", type=int, default=19161)
    ap.add_argument("--keep", action="store_true")
    ap.add_argument("--verbose", action="store_true")
    args = ap.parse_args()

    if not os.path.isfile(args.server):
        print(f"FAIL: server binary not found: {args.server}")
        return 1

    runtime = tempfile.mkdtemp(prefix="cs_npersist_")
    plugin_dir = os.path.join(runtime, "plugins", "NpcPersistenceFixture", "src")
    os.makedirs(plugin_dir)
    with open(os.path.join(runtime, "plugins", "NpcPersistenceFixture",
                           "plugin.yml"), "w") as f:
        f.write(FIXTURE_PLUGIN_YML)
    with open(os.path.join(plugin_dir, "main.lua"), "w") as f:
        f.write(FIXTURE_MAIN_LUA)
    with open(os.path.join(runtime, "server.properties"), "w") as f:
        f.write("server-ip=127.0.0.1\nserver-port=%d\nmax-players=5\n"
                "motd=NpcPersistenceCheck\nview-distance=4\ngamemode=0\n"
                "advanced-log=true\n" % args.port)
    with open(os.path.join(runtime, "cursestone.yml"), "w") as f:
        f.write("settings:\n  async-workers: 2\n  autosave-ticks: 6000\n"
                "  advanced-log: true\nworld:\n  format: \"anvil\"\n"
                "  generator: \"flat\"\nmemory:\n  max-mb: 512\n"
                "  gc-interval-ticks: 200\n")

    world_dir = os.path.join(runtime, "worlds", "world")
    region0 = os.path.join(world_dir, "region", "r.0.0.mca")
    env = dict(os.environ)
    extra_ld = os.path.dirname(os.path.abspath(args.server))
    env["LD_LIBRARY_PATH"] = (env.get("LD_LIBRARY_PATH", "") + ":" +
                              extra_ld).lstrip(":")
    server_log = os.path.join(runtime, "server.log")
    failures = []
    checks = []

    def check(cond, label, detail=""):
        print(f"  [{'PASS' if cond else 'FAIL'}] {label}" +
              (f" ({detail})" if detail and not cond else ""))
        checks.append(cond)
        if not cond:
            failures.append(label)

    def boot():
        log_fh = open(server_log, "a")
        proc = subprocess.Popen([args.server], cwd=runtime, env=env,
                                stdin=subprocess.PIPE, stdout=log_fh,
                                stderr=subprocess.STDOUT)

        def console(cmd):
            try:
                proc.stdin.write((cmd + "\n").encode())
                proc.stdin.flush()
            except BrokenPipeError:
                pass

        def expect_from(pattern, pos, seconds=8.0):
            m = None
            deadline = time.time() + seconds
            while time.time() < deadline and m is None:
                time.sleep(0.2)
                m, pos = log_line(server_log, pattern, pos)
            return m

        def expect(pattern, seconds=8.0):
            pos = os.path.getsize(server_log)
            return expect_from(pattern, pos, seconds)

        # Ping gate: the world (and the fixture plugin) are up when the
        # server answers an unconnected ping.
        up = False
        deadline = time.time() + 25.0
        while time.time() < deadline and not up:
            if proc.poll() is not None:
                break
            c = PingClient(args.host, args.port, "PingProbe")
            ping = (bytes([0x01]) + struct.pack("<Q", int(time.time() * 1000)) +
                    b"\x00\xff\xff\x00\xfe\xfe\xfe\xfe\xfd\xfd\xfd\xfd"
                    b"\x12\x34\x56\x78")
            c.send_raw(ping)
            up = c.expect("unconnected_ping", seconds=1.0)
            c.sock.close()
        if not up:
            proc.kill()
            log_fh.close()
            return None
        return proc, console, expect, expect_from, log_fh

    def stop(proc, log_fh):
        try:
            proc.stdin.write(b"stop\n")
            proc.stdin.flush()
            proc.wait(timeout=25)
        except Exception:
            proc.kill()
        log_fh.close()

    def region_rows_settled(cx, cz, attempts=6):
        last = None
        for _ in range(attempts):
            try:
                return region_entities(region0, cx, cz)
            except Exception as exc:  # noqa: BLE001 - racy read, retry
                last = exc
                time.sleep(0.5)
        raise last

    def live_entities(console, expect, warm=((1, 1),)):
        """Returns the live entity list [(id, type, x, y, z)]. Every list
        warms its chunks first — with zero connected players the eviction
        sweep keeps chunks unloaded, and a listing reflects only the
        resident chunks (the same shape the mob persistence check
        follows). Pass warm=None only when the chunks are known
        resident."""
        if warm:
            for wx, wz in warm:
                console(f"npcwarm {wx} {wz}")
                expect(r"NPCWARMED")
        console("npclist")
        m = expect(r"NPCLIST (\d+)\|(.*)", seconds=10.0)
        if m is None:
            return None
        out = []
        if m.group(2):
            for part in m.group(2).split("|"):
                eid, etype, coords = part.split(":")
                x, y, z = (float(v) for v in coords.split(","))
                out.append((int(eid), int(etype), x, y, z))
        return sorted(out)

    def npcs_of(entities):
        return [e for e in (entities or []) if e[1] == 0]

    def sheep_of(entities):
        return [e for e in (entities or []) if e[1] == SHEEP_ID]

    try:
        # ============ boot 1: spawn NPC + sheep; the row hits the .mca ====
        boot1 = boot()
        if boot1 is None:
            print("FAIL: boot 1 did not answer the unconnected ping")
            return 1
        proc, console, expect, expect_from, log_fh = boot1
        try:
            console("sheepspawn 1")
            expect(r"SHEEPSPAWNED \d+")
            console("npcspawn 1.5 1.0 Shop\xa76Keeper")
            m = expect(r"NPCSPAWNED (\d+)")
            check(m is not None, "boot 1: the NPC spawned",
                  "no NPCSPAWNED reply")
            if m is None:
                return 1

            ents = live_entities(console, expect)
            npcs = npcs_of(ents)
            sheep = sheep_of(ents)
            check(npcs and len(npcs) == 1,
                  "boot 1: exactly one NPC body is live",
                  f"npcs={npcs}")
            check(len(sheep) == 1, "boot 1: the sheep is live",
                  f"sheep={sheep}")
            if not npcs:
                return 1
            npc_a = npcs[0]
            console(f"npcprobe {npc_a[0]}")
            mp = expect(r"NPCPROBE (.*)\|(.*)")
            probe_tag = mp.group(1) if mp else None
            probe_skin = mp.group(2) if mp else None
            # The console reply path sanitizes non-ASCII bytes from its
            # log line (the same tag reads back byte-exact from the disk
            # row below — that is the byte-fidelity authority).
            check(probe_tag in ("Shop\xa76Keeper", "ShopKeeper"),
                  "boot 1: the live nametag round-trips (console log may "
                  "sanitize non-ASCII)",
                  f"tag={probe_tag!r}")
            check(probe_skin is not None and len(probe_skin) > 0,
                  "boot 1: the body carries a resolved skin pair",
                  f"skinId={probe_skin!r}")

            console("save")
            expect(r"\[SAVE\] World saved", seconds=8.0)
        finally:
            stop(proc, log_fh)

        rows00 = region_rows_settled(0, 0)
        check(rows00 is not None, "boot 1: the region file exists")
        npc_rows = [r for r in (rows00 or []) if r["id"] == "npc"]
        sheep_rows = [r for r in (rows00 or []) if r["id"] == "sheep"]
        check(len(npc_rows) == 1,
              "boot 1: exactly one npc row sits in the chunk roster",
              f"rows={[(r['id'], r['pos']) for r in (rows00 or [])]}")
        check(len(sheep_rows) == 1,
              "boot 1: the sheep row rides the same roster",
              f"sheep_rows={len(sheep_rows)}")
        if len(npc_rows) != 1:
            return 1
        row = npc_rows[0]
        check(row["nametag"] == "Shop\xa76Keeper",
              "boot 1: the npc row carries the full nametag",
              f"nametag={row['nametag']!r}")
        check(row["noai"] == 1, "boot 1: the npc row keeps NoAI",
              f"noai={row['noai']}")
        saved_pos = row["pos"]
        check(abs(saved_pos[0] - 1.5) < 0.02 and abs(saved_pos[2] - 1.0) < 0.02,
              "boot 1: the npc row sits at the spawn call's x,z",
              f"pos={saved_pos}")
        check(saved_pos[1] > 0.0 and row["health"] > 0.0,
              "boot 1: the npc row keeps a sane y and health",
              f"pos={saved_pos} health={row['health']}")

        # =========== boot 2: the NPC restores; far NPC + rename ===========
        boot2 = boot()
        if boot2 is None:
            print("FAIL: boot 2 did not answer the unconnected ping")
            return 1
        proc, console, expect, expect_from, log_fh = boot2
        try:
            ents = live_entities(console, expect)
            npcs = npcs_of(ents)
            check(npcs and len(npcs) == 1,
                  "boot 2: the NPC restored as exactly one live body",
                  f"npcs={npcs}")
            if len(npcs) != 1:
                return 1
            npc_a = npcs[0]
            check(abs(npc_a[2] - saved_pos[0]) < 0.02 and
                  abs(npc_a[3] - saved_pos[1]) < 0.02 and
                  abs(npc_a[4] - saved_pos[2]) < 0.02,
                  "boot 2: the restored body sits at its saved feet position",
                  f"pos={(npc_a[2], npc_a[3], npc_a[4])} want={saved_pos}")
            console(f"npcprobe {npc_a[0]}")
            mp = expect(r"NPCPROBE (.*)\|(.*)")
            check(mp is not None and mp.group(1) in ("Shop\xa76Keeper", "ShopKeeper"),
                  "boot 2: the restored body kept its nametag",
                  f"tag={mp.group(1) if mp else None!r}")
            check(mp is not None and len(mp.group(2)) > 0,
                  "boot 2: the restored body re-resolved its skin pair",
                  f"skinId={mp.group(2) if mp else None!r}")

            console("npcspawn 81.5 3.0 Guide")
            expect(r"NPCSPAWNED (\d+)")
            console(f"npcrename {npc_a[0]} RenamedBoss")
            mr = expect(r"NPCRENAMED 1")
            check(mr is not None, "boot 2: the rename succeeded")
            console("save")
            expect(r"\[SAVE\] World saved", seconds=8.0)
        finally:
            stop(proc, log_fh)

        rows00 = region_rows_settled(0, 0)
        rows50 = region_rows_settled(5, 0)
        npc_rows00 = [r for r in (rows00 or []) if r["id"] == "npc"]
        npc_rows50 = [r for r in (rows50 or []) if r["id"] == "npc"]
        check(len(npc_rows00) == 1 and len(npc_rows50) == 1,
              "boot 2: two npc rows, one per chunk",
              f"home={len(npc_rows00)} far={len(npc_rows50)}")
        renamed = [r for r in npc_rows00 + npc_rows50
                   if r["nametag"] == "RenamedBoss"]
        check(len(renamed) == 1,
              "boot 2: the rename reached the disk row",
              f"tags={[r['nametag'] for r in npc_rows00 + npc_rows50]}")
        far = [r for r in npc_rows50
               if abs(r["pos"][0] - 81.5) < 0.02 and abs(r["pos"][2] - 3.0) < 0.02]
        check(len(far) == 1,
              "boot 2: the far NPC row sits at its spawn x,z in its own chunk",
              f"far_rows={[(r['pos'], r['nametag']) for r in npc_rows50]}")
        sheep_rows = [r for r in (rows00 or []) if r["id"] == "sheep"]
        check(len(sheep_rows) == 1,
              "boot 2: the sheep row survived next to the npc rows",
              f"sheep_rows={len(sheep_rows)}")

        # ==== boot 3: repeated load never duplicates; removal wipes ======
        boot3 = boot()
        if boot3 is None:
            print("FAIL: boot 3 did not answer the unconnected ping")
            return 1
        proc, console, expect, expect_from, log_fh = boot3
        try:
            ents = live_entities(console, expect, warm=((1, 1), (81, 3)))
            npcs = npcs_of(ents)
            check(len(npcs) == 2,
                  "boot 3: exactly two NPC bodies after a repeated load",
                  f"npcs={npcs}")
            sheep = sheep_of(ents)
            check(len(sheep) == 1,
                  "boot 3: the sheep survived beside the restored NPCs",
                  f"sheep={sheep}")
            if len(npcs) != 2:
                return 1
            tags = {}
            for e in npcs:
                console(f"npcprobe {e[0]}")
                mp = expect(r"NPCPROBE (.*)\|(.*)")
                tags[e[0]] = mp.group(1) if mp else None
            check("RenamedBoss" in tags.values() and "Guide" in tags.values(),
                  "boot 3: both restored bodies carry their saved tags",
                  f"tags={tags}")
            # Remove the far NPC (the Guide).
            far_eid = next(eid for eid, t in tags.items() if t == "Guide")
            console(f"npcremove {far_eid}")
            expect(r"NPCREMOVED 1")
            console("save")
            expect(r"\[SAVE\] World saved", seconds=8.0)
        finally:
            stop(proc, log_fh)

        rows50 = region_rows_settled(5, 0)
        npc_rows50 = [r for r in (rows50 or []) if r["id"] == "npc"]
        check(len(npc_rows50) == 0,
              "boot 3: the removal wiped the far NPC row",
              f"far_rows={[(r['pos'], r['nametag']) for r in npc_rows50]}")
        rows00 = region_rows_settled(0, 0)
        npc_rows00 = [r for r in (rows00 or []) if r["id"] == "npc"]
        check(len(npc_rows00) == 1 and
              npc_rows00[0]["nametag"] == "RenamedBoss",
              "boot 3: the home NPC row survived the removal untouched",
              f"rows={[(r['pos'], r['nametag']) for r in npc_rows00]}")

        # ============ boot 4: the removal stayed a removal ===============
        boot4 = boot()
        if boot4 is None:
            print("FAIL: boot 4 did not answer the unconnected ping")
            return 1
        proc, console, expect, expect_from, log_fh = boot4
        try:
            ents = live_entities(console, expect, warm=((1, 1), (81, 3)))
            npcs = npcs_of(ents)
            check(len(npcs) == 1 and len(sheep_of(ents)) == 1,
                  "boot 4: one NPC and one sheep after the removal restart",
                  f"npcs={npcs} sheep={sheep_of(ents)}")
        finally:
            stop(proc, log_fh)

        rows50 = region_rows_settled(5, 0)
        npc_rows50 = [r for r in (rows50 or []) if r["id"] == "npc"]
        check(len(npc_rows50) == 0,
              "boot 4: the far chunk's roster stayed empty",
              f"far_rows={len(npc_rows50)}")
    finally:
        if not args.keep:
            import shutil
            shutil.rmtree(runtime, ignore_errors=True)
        else:
            print(f"runtime kept at {runtime}")

    total = len(checks)
    passed = sum(1 for c in checks if c)
    print(f"NPC persistence: {passed}/{total} checks passed"
          + ("" if not failures else f"; FAILED: {failures}"))
    return 0 if not failures else 1


if __name__ == "__main__":
    sys.exit(main())
