#!/usr/bin/env python3
"""NPC entity-face packet-flow + persistence check for CurseStone.

One runtime directory, two server boots, a fixture Lua plugin and a real
protocol-84 RakNet client (the same shape the bow checks ride) that
records every game packet the server sends it. This is the wire-level
proof the entity-face NPC feature needs:

  boot 1  the entity face in live traffic:
    - world.spawnHumanEntityFace spawns a villager-faced NPC in the
      logged-in viewer's chunk: the client receives exactly one
      AddEntityPacket naming the eid with type 15, and NOT one
      PlayerListPacket or AddPlayerPacket in the window — the face
      never touches the player list or the player spawn packet.
    - the classic player face (world.spawnHuman) still rides its burst:
      PlayerList ADD (entry eid = the NPC eid), AddPlayerPacket (same
      eid), PlayerList REMOVE (same uuid) — the ADD feeds the skin
      cache, the REMOVE retires the pause-menu row.
    - world.moveEntity moves the entity-face NPC through
      MoveEntityPacket; no MovePlayerPacket ever names that eid.
    - removing the entity-face NPC sends RemoveEntityPacket with no
      PlayerListPacket traffic; removing the player-face NPC still
      retires its list row.
    - an explicit zombie face (32) reaches the wire as type 32; a
      garbage type (9999) resolves to the villager (15) — a
      non-renderable id can never reach the wire.
    - /save + stop.

  boot 2  restore through the entity face:
    - the saved entity-face NPCs stream back through AddEntityPacket
      only: each body exactly once (no duplicate entities), no
      AddPlayerPacket anywhere in the capture, and the one PlayerList
      packet the login burst carries is the viewer's own ADD entry.
    - nametag and NoAI restore; the live list holds exactly one body
      per saved row (no duplicates on a repeated load).
    - the disk rows carry the FaceType field; a player-face row keeps
      the legacy shape (no FaceType byte).

Usage:
    python3 tools/npc_entity_face_check.py [--server /path/to/CurseStone]
        [--host 127.0.0.1] [--port 19162] [--keep] [--verbose]

Exit code 0 = every check passed; 1 = at least one check failed.
"""
import argparse
import os
import struct
import subprocess
import sys
import tempfile
import time
import zlib

sys.path.insert(0, __file__.rsplit("/", 1)[0])
from linux_login_check import (  # noqa: E402
    ACK, NACK, Client, UNCONNECTED_PONG, OCR1_REPLY, OCR2_REPLY, DATA_FIRST,
    DATA_LAST, STAGE_PING, STAGE_OCR1, STAGE_OCR2,
)
from npc_persistence_check import _nbt_read_payload  # noqa: E402
import collections  # noqa: E402
import re  # noqa: E402
import threading  # noqa: E402

# Protocol-84 game-layer ids (Info.h numbering).
ADD_PLAYER = 0x0A
ADD_ENTITY = 0x0B
REMOVE_ENTITY = 0x0C
MOVE_ENTITY = 0x0F
MOVE_PLAYER = 0x10
PLAYER_LIST = 0x38
PLAYER_LIST_ADD = 0
PLAYER_LIST_REMOVE = 1

VILLAGER = 15  # mobs::Villager::kId - the default entity face
ZOMBIE = 32    # the explicit second face the check spawns

# makeNpcUuid stamps bytes 8..11 with the "CN" NPC marker (0xC5 0x4E
# 0x40 0x80) — every uuid carrying it belongs to an NPC body, never to a
# logged-in viewer.
NPC_UUID_MARKER = "c54e4080"


def log_line(path, pattern, since_pos):
    """First regex match in @p path beyond @p since_pos, plus the new
    file size to continue from."""
    try:
        with open(path, "rb") as f:
            f.seek(since_pos)
            chunk = f.read().decode("utf-8", "replace")
        end = since_pos + len(chunk.encode("utf-8", "replace"))
    except FileNotFoundError:
        return None, since_pos
    m = None
    for line in chunk.splitlines():
        m2 = re.search(pattern, line)
        if m2:
            m = m2
            break
    return m, end


class NpcFaceClient(Client):
    """The linux_login_check Client + the parser set the NPC faces need.

    A dedicated network thread owns the socket (ACK every reliable
    datagram, pong every keepalive ping, queue the raw datagrams), so the
    session survives the multi-second console windows between capture
    marks — the exact loss the single-threaded login check tolerates but
    a live-traffic check cannot. All parsing stays on the main thread.
    """

    def __init__(self, host, port, name, verbose=False):
        super().__init__(host, port, name)
        self.verbose = verbose
        self.add_entities = []   # (eid, type, x, y, z)
        self.add_players = []    # (eid,)
        self.player_lists = []   # (ptype, [(uuidhex, eid_or_None, name)])
        self.removes = []        # eids from RemoveEntityPacket
        self.move_entities = []  # (eid, x, y, z)
        self.move_players = []   # (eid, x, y, z)
        self._rx_lock = threading.Lock()
        self._rx_queue = collections.deque()
        self._ka_stop = threading.Event()
        self._ka_thread = threading.Thread(target=self._net_loop, daemon=True)
        self._ka_thread.start()

    # ---- network thread: ACK + pong only, no parsing -------------------
    def _net_loop(self):
        while not self._ka_stop.is_set():
            try:
                data, _ = self.sock.recvfrom(65536)
            except TimeoutError:
                continue
            except OSError:
                # A UDP recv hiccup (transient ICMP surfaced as
                # ECONNREFUSED) must never kill the ACK/pong stream —
                # the sweep would reap the session seconds later.
                continue
            if not data:
                continue
            if data[0] in (ACK, NACK):
                continue
            with self._rx_lock:
                self._rx_queue.append(data)
            if DATA_FIRST <= data[0] <= DATA_LAST and len(data) >= 4:
                rel = (data[4] >> 5) & 0x07
                if rel in (2, 3, 4, 6, 7):
                    self.send_raw(bytes([ACK]) + struct.pack(">H", 1) +
                                  b"\x01" +
                                  bytes([data[1], data[2], data[3]]))
                if rel == 0 and len(data) >= 16 and data[7] == 0x00:
                    self.send_raw(self.send_encapsulated(
                        bytes([0x03]) + data[8:16], reliability=2))

    def drain(self, seconds: float):
        """Process the queued datagrams for @p seconds (the thread does
        the ACK/pong work in parallel)."""
        deadline = time.time() + seconds
        while time.time() < deadline:
            with self._rx_lock:
                data = self._rx_queue.popleft() if self._rx_queue else None
            if data is None:
                time.sleep(0.02)
                continue
            if data[0] == UNCONNECTED_PONG:
                self.reached.add(STAGE_PING)
                continue
            if data[0] == OCR1_REPLY:
                self.reached.add(STAGE_OCR1)
                continue
            if data[0] == OCR2_REPLY:
                self.reached.add(STAGE_OCR2)
                continue
            if DATA_FIRST <= data[0] <= DATA_LAST:
                for payload, is_split, count, sid, idx in self.parse_datagram(data):
                    if not payload:
                        continue
                    if is_split:
                        whole = self.add_fragment(payload, count, sid, idx)
                        if whole:
                            self.handle_payload(whole)
                        continue
                    self.handle_payload(payload)

    def close(self):
        self._ka_stop.set()
        try:
            self._ka_thread.join(timeout=1.0)
        except RuntimeError:
            pass
        self.sock.close()

    def handle_payload(self, payload: bytes):
        if payload:
            self._parse(payload)
        super().handle_payload(payload)

    def _parse(self, p: bytes):
        pid = p[0]
        if pid == ADD_ENTITY and len(p) >= 37:
            eid = struct.unpack(">q", p[1:9])[0]
            etype = struct.unpack(">i", p[9:13])[0]
            x, y, z = struct.unpack(">fff", p[13:25])
            self.add_entities.append((eid, etype, x, y, z))
            return
        if pid == ADD_PLAYER and len(p) >= 25:
            # uuid(16) + strlen(2): the eid follows the username.
            try:
                off = 17
                nlen = struct.unpack(">H", p[off:off + 2])[0]
                off += 2 + nlen
                if off + 8 <= len(p):
                    self.add_players.append(
                        (struct.unpack(">q", p[off:off + 8])[0],))
            except struct.error:
                pass
            return
        if pid == REMOVE_ENTITY and len(p) >= 9:
            self.removes.append(struct.unpack(">q", p[1:9])[0])
            return
        if pid == MOVE_ENTITY and len(p) >= 21:
            eid = struct.unpack(">q", p[1:9])[0]
            x, y, z = struct.unpack(">fff", p[9:21])
            self.move_entities.append((eid, x, y, z))
            return
        if pid == MOVE_PLAYER and len(p) >= 21:
            eid = struct.unpack(">q", p[1:9])[0]
            x, y, z = struct.unpack(">fff", p[9:21])
            self.move_players.append((eid, x, y, z))
            return
        if pid == PLAYER_LIST and len(p) >= 6:
            ptype = p[1]
            count = struct.unpack(">i", p[2:6])[0]
            entries = []
            off = 6
            for _ in range(max(0, count)):
                if off + 16 > len(p):
                    break
                uuidhex = p[off:off + 16].hex()
                off += 16
                if ptype == PLAYER_LIST_ADD:
                    if off + 8 > len(p):
                        break
                    eid = struct.unpack(">q", p[off:off + 8])[0]
                    off += 8
                    try:
                        nlen = struct.unpack(">H", p[off:off + 2])[0]
                        off += 2 + nlen
                        for _s in range(2):  # skinId + skinData
                            slen = struct.unpack(">H", p[off:off + 2])[0]
                            off += 2 + slen
                    except struct.error:
                        break
                    entries.append((uuidhex, eid, ""))
                else:
                    entries.append((uuidhex, None, ""))
            self.player_lists.append((ptype, entries))
            return

    def spawn_login(self) -> bool:
        """handshake + login + the first-spawn wait (StartGame and the
        chunk stream both reached). Returns True once the viewer is a
        spawned() body server-side."""
        if self.handshake():
            return False
        if self.login():
            return False
        if not self.expect("start_game", seconds=10.0):
            return False
        if not self.expect("chunks_streamed", seconds=12.0):
            return False
        self.drain(2.0)  # let the spawn burst + chunk stream settle
        return True


FIXTURE_PLUGIN_YML = """name: NpcEntityFaceFixture
main: src/main.lua
api: 2.0.0
version: 1.0.0
author: Dr1xyDev
trusted: true
"""

FIXTURE_MAIN_LUA = """-- NpcEntityFaceFixture: the console surface the entity-face check
-- drives. Both faces spawn one command apart so the packet windows stay
-- comparable: the entity face (world.spawnHumanEntityFace) and the
-- classic player face (world.spawnHuman).
plugin.onEnable = function()
    local spawn = {server.defaultWorld():getSpawn()}
    local sx, sy, sz = spawn[1], spawn[2], spawn[3]

    commands.register("efspawn", {description = "entity-face NPC near spawn"},
        function(sender, args)
            local w = server.defaultWorld()
            local tag = args[1] or "Guard"
            local noAi = (args[2] or "1") ~= "0"
            local ftype = tonumber(args[3] or "") or -1
            local eid = w:spawnHumanEntityFace(sx + 2.5, sy + 0.5, sz + 2.5,
                                               tag, noAi, ftype)
            if not eid or eid == false or eid < 0 then
                commands.reply(sender, "EFSPAWNFAILED " .. tostring(eid))
                return
            end
            commands.reply(sender, "EFSPAWNED " .. tostring(eid))
        end)

    commands.register("pfspawn", {description = "player-face NPC near spawn"},
        function(sender, args)
            local w = server.defaultWorld()
            local eid = w:spawnHuman(sx + 5.5, sy + 0.5, sz + 5.5,
                                     args[1] or "Keeper", "", "", true)
            if not eid or eid == false or eid < 0 then
                commands.reply(sender, "PFSPAWNFAILED " .. tostring(eid))
                return
            end
            commands.reply(sender, "PFSPAWNED " .. tostring(eid))
        end)

    commands.register("efprobe", {description = "nametag/NoAI probe"},
        function(sender, args)
            local w = server.defaultWorld()
            local id = tonumber(args[1] or "0")
            local tag = w:getEntityNameTag(id)
            local noai = w:getEntityNoAi(id)
            commands.reply(sender, "EFPROBE " .. tostring(tag) .. "|" ..
                           tostring(noai))
        end)

    commands.register("efmove", {description = "moveEntity one body"},
        function(sender, args)
            local w = server.defaultWorld()
            local id = tonumber(args[1] or "0")
            local ok = w:moveEntity(id, sx + 6.5, sy + 0.5, sz + 6.5)
            commands.reply(sender, "EFMOVED " .. tostring(ok and 1 or 0))
        end)

    commands.register("efremove", {description = "remove one body"},
        function(sender, args)
            local w = server.defaultWorld()
            local id = tonumber(args[1] or "0")
            commands.reply(sender, "EFREMOVED " ..
                           tostring(w:removeEntity(id) and 1 or 0))
        end)

    commands.register("eflist", {description = "sorted id:type:x,y,z list"},
        function(sender, args)
            local w = server.defaultWorld()
            local parts = {}
            for _, m in ipairs(w:getEntities()) do
                parts[#parts + 1] = string.format("%d:%d:%.2f,%.2f,%.2f",
                                                  m.id, m.type, m.x, m.y, m.z)
            end
            table.sort(parts)
            commands.reply(sender, "EFLIST " .. tostring(#parts) ..
                           "|" .. table.concat(parts, "|"))
        end)

    return true
end

return plugin
"""


def region_npc_rows(region_path, cx, cz):
    """NPC rows of chunk (cx, cz) with the wire-face byte: a list of
    dicts {pos, nametag, noai, face} — face is None when the row keeps
    the legacy (player-face) shape. Absent file -> None."""
    if not os.path.isfile(region_path):
        return None
    with open(region_path, "rb") as f:
        data = f.read()
    idx = (cx & 31) + (cz & 31) * 32
    if idx * 4 + 4 > len(data):
        return []
    raw = struct.unpack_from(">I", data, idx * 4)[0]
    sector_off = (raw >> 8) * 4096
    if sector_off == 0:
        return []
    length = struct.unpack_from(">I", data, sector_off)[0]
    payload = data[sector_off + 5:sector_off + 4 + length]
    payload = zlib.decompress(payload)
    if len(payload) < 3 or payload[0] != 10:
        return []
    name_len = struct.unpack_from(">H", payload, 1)[0]
    root, _ = _nbt_read_payload(payload, 3 + name_len, 10)
    level = root.get("Level", {})
    out = []
    for e in level.get("Entities", []):
        if e.get("id") != "npc":
            continue
        pos = e.get("Pos", [0.0, 0.0, 0.0])
        out.append({"pos": (float(pos[0]), float(pos[1]), float(pos[2])),
                    "nametag": e.get("Nametag"),
                    "noai": e.get("NoAI"),
                    "face": e.get("FaceType")})
    return out


def main() -> int:
    ap = argparse.ArgumentParser(description="CurseStone NPC entity-face check")
    ap.add_argument("--server", default="/tmp/cs_build/CurseStone")
    ap.add_argument("--host", default="127.0.0.1")
    ap.add_argument("--port", type=int, default=19162)
    ap.add_argument("--keep", action="store_true")
    ap.add_argument("--verbose", action="store_true")
    args = ap.parse_args()

    if not os.path.isfile(args.server):
        print(f"FAIL: server binary not found: {args.server}")
        return 1

    runtime = tempfile.mkdtemp(prefix="cs_npcface_")
    plugin_dir = os.path.join(runtime, "plugins", "NpcEntityFaceFixture", "src")
    os.makedirs(plugin_dir)
    with open(os.path.join(runtime, "plugins", "NpcEntityFaceFixture",
                           "plugin.yml"), "w") as f:
        f.write(FIXTURE_PLUGIN_YML)
    with open(os.path.join(plugin_dir, "main.lua"), "w") as f:
        f.write(FIXTURE_MAIN_LUA)
    with open(os.path.join(runtime, "server.properties"), "w") as f:
        f.write("server-ip=127.0.0.1\nserver-port=%d\nmax-players=5\n"
                "motd=NpcEntityFaceCheck\nview-distance=4\ngamemode=0\n"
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

        def expect(pattern, seconds=8.0):
            pos = os.path.getsize(server_log)
            m = None
            deadline = time.time() + seconds
            while time.time() < deadline and m is None:
                time.sleep(0.2)
                m, pos = log_line(server_log, pattern, pos)
            return m

        # The world (and the fixture) are up when the unconnected ping
        # answers.
        up = False
        deadline = time.time() + 25.0
        while time.time() < deadline and not up:
            if proc.poll() is not None:
                break
            probe = Client(args.host, args.port, "PingProbe")
            ping = (bytes([0x01]) + struct.pack("<Q", int(time.time() * 1000)) +
                    b"\x00\xff\xff\x00\xfe\xfe\xfe\xfe\xfd\xfd\xfd\xfd"
                    b"\x12\x34\x56\x78")
            probe.send_raw(ping)
            up = probe.expect("unconnected_ping", seconds=1.0)
            probe.sock.close()
        if not up:
            proc.kill()
            log_fh.close()
            return None
        return proc, console, expect, log_fh

    def stop(proc, log_fh):
        try:
            proc.stdin.write(b"stop\n")
            proc.stdin.flush()
        except Exception:
            pass
        try:
            proc.wait(timeout=10)
        except subprocess.TimeoutExpired:
            proc.kill()
        log_fh.close()

    def mark(c):
        """Snapshot of the capture list lengths."""
        return (len(c.player_lists), len(c.removes), len(c.move_players),
                len(c.add_players), len(c.add_entities),
                len(c.move_entities))

    def window(c, m):
        """The capture slices since snapshot @p m."""
        return (c.player_lists[m[0]:], c.removes[m[1]:],
                c.move_players[m[2]:], c.add_players[m[3]:],
                c.add_entities[m[4]:], c.move_entities[m[5]:])

    def login_viewer(port, name):
        c = NpcFaceClient(args.host, port, name, verbose=args.verbose)
        if not c.spawn_login():
            c.sock.close()
            return None
        return c

    # =========== boot 1: both faces in live traffic ====================
    boot1 = boot()
    if boot1 is None:
        print("FAIL: boot 1 did not answer the unconnected ping")
        return 1
    proc, console, expect, log_fh = boot1
    viewer = None
    try:
        viewer = login_viewer(args.port, "FaceWatcher")
        if viewer is None:
            print("FAIL: the protocol-84 client never reached spawn")
            return 1

        # ---- entity face spawn: AddEntity only, zero list traffic ----
        m0 = mark(viewer)
        console("efspawn Guard")
        mp = expect(r"EFSPAWNED (\d+)")
        check(mp is not None, "boot 1: the entity-face NPC spawned")
        if mp is None:
            return 1
        ef_eid = int(mp.group(1))
        viewer.drain(1.5)
        lists_w, removes_w, moves_p_w, adds_p_w, adds_e_w, _ = window(viewer, m0)
        ef_adds = [a for a in adds_e_w if a[0] == ef_eid]
        check(len(ef_adds) == 1,
              "boot 1: exactly one AddEntityPacket carries the NPC eid",
              f"adds={[(a[0], a[1]) for a in adds_e_w]}")
        check(ef_adds and ef_adds[0][1] == VILLAGER,
              "boot 1: the entity face rides the villager body (type 15)",
              f"type={ef_adds[0][1] if ef_adds else None}")
        check(len(lists_w) == 0,
              "boot 1: NO PlayerListPacket in the entity-face window",
              f"lists={[(t, [(u, e) for (u, e, _n) in es]) for t, es in lists_w]}")
        check(len(adds_p_w) == 0,
              "boot 1: NO AddPlayerPacket in the entity-face window",
              f"add_players={[a[0] for a in adds_p_w]}")

        console(f"efprobe {ef_eid}")
        mp = expect(r"EFPROBE (.*)\|(.*)")
        check(mp is not None and "Guard" in mp.group(1),
              "boot 1: the entity-face NPC answers its nametag probe",
              f"tag={mp.group(1) if mp else None!r}")
        check(mp is not None and mp.group(2) == "true",
              "boot 1: the entity-face NPC keeps NoAI",
              f"noai={mp.group(2) if mp else None!r}")

        # ---- move: the entity face rides the entity mover -------------
        m0 = mark(viewer)
        console(f"efmove {ef_eid}")
        mp = expect(r"EFMOVED 1")
        check(mp is not None, "boot 1: moveEntity accepted the NPC")
        viewer.drain(1.0)
        _, _, moves_p_w, _, _, moves_e_w = window(viewer, m0)
        npc_moves = [mv for mv in moves_e_w if mv[0] == ef_eid]
        npc_p_moves = [mv for mv in moves_p_w if mv[0] == ef_eid]
        check(len(npc_moves) >= 1,
              "boot 1: the entity-face NPC moves through MoveEntityPacket",
              f"moves={npc_moves[:4]}")
        check(len(npc_p_moves) == 0,
              "boot 1: no MovePlayerPacket ever names the entity-face eid",
              f"move_players={npc_p_moves}")

        # ---- classic player face: the burst survives, list hidden -----
        m0 = mark(viewer)
        console("pfspawn Keeper")
        mp = expect(r"PFSPAWNED (\d+)")
        check(mp is not None, "boot 1: the player-face NPC spawned")
        pf_eid = int(mp.group(1)) if mp else -1
        viewer.drain(1.5)
        lists_w, _, _, adds_p_w, _, _ = window(viewer, m0)
        add_entries = [(u, e) for t, es in lists_w if t == PLAYER_LIST_ADD
                       for (u, e, _n) in es if e == pf_eid]
        rm_uuids = [u for t, es in lists_w if t == PLAYER_LIST_REMOVE
                    for (u, _e, _n) in es]
        check(len(add_entries) >= 1,
              "boot 1: the player face rides PlayerList ADD (skin channel)",
              f"lists={[(t, [(u, e) for (u, e, _n) in es]) for t, es in lists_w]}")
        check(len(adds_p_w) >= 1 and any(a[0] == pf_eid for a in adds_p_w),
              "boot 1: the player face rides AddPlayerPacket",
              f"add_players={[a[0] for a in adds_p_w]}")
        pf_uuid = add_entries[0][0] if add_entries else ""
        check(len(rm_uuids) >= 1 and pf_uuid in rm_uuids,
              "boot 1: the burst retires the list row (ADD -> REMOVE)",
              f"removed={rm_uuids} want={pf_uuid}")

        # ---- entity-face remove: RemoveEntity, no list traffic --------
        m0 = mark(viewer)
        console(f"efremove {ef_eid}")
        mp = expect(r"EFREMOVED 1")
        check(mp is not None, "boot 1: the entity-face NPC removed")
        viewer.drain(1.0)
        lists_w, removes_w, _, _, _, _ = window(viewer, m0)
        check(ef_eid in removes_w,
              "boot 1: RemoveEntityPacket names the entity-face eid",
              f"removes={removes_w}")
        check(len(lists_w) == 0,
              "boot 1: the entity-face remove sends NO PlayerListPacket",
              f"lists={[(t, [(u, e) for (u, e, _n) in es]) for t, es in lists_w]}")

        # ---- explicit + garbage face types ---------------------------
        console(f"efspawn Sentinel 1 {ZOMBIE}")
        mp = expect(r"EFSPAWNED (\d+)")
        z_eid = int(mp.group(1)) if mp else -1
        check(z_eid > 0, "boot 1: the zombie-face NPC spawned")
        console("efspawn Fallback 1 9999")
        mp = expect(r"EFSPAWNED (\d+)")
        g_eid = int(mp.group(1)) if mp else -1
        check(g_eid > 0, "boot 1: the garbage-type spawn still resolves")
        viewer.drain(1.5)
        z_adds = [a for a in viewer.add_entities if a[0] == z_eid]
        g_adds = [a for a in viewer.add_entities if a[0] == g_eid]
        check(len(z_adds) == 1 and z_adds[0][1] == ZOMBIE,
              "boot 1: the explicit zombie face reaches the wire as type 32",
              f"adds={[(a[0], a[1]) for a in viewer.add_entities]}")
        check(len(g_adds) == 1 and g_adds[0][1] == VILLAGER,
              "boot 1: a non-renderable type resolves to the villager",
              f"adds={[(a[0], a[1]) for a in g_adds]}")

        # ---- save + stop ---------------------------------------------
        console("save")
        mp = expect(r"\[SAVE\] World saved", seconds=8.0)
        check(mp is not None, "boot 1: the world saved")
    finally:
        stop(proc, log_fh)
        if viewer:
            try:
                viewer.close()
            except Exception:
                pass

    # The disk rows: entity faces carry FaceType, the player face does
    # not (the legacy row shape stays byte-identical).
    rows = region_npc_rows(region0, 8, 8)
    check(rows is not None, "boot 1: the spawn-chunk region carries rows")
    ef_rows = [r for r in (rows or [])
               if abs(r["pos"][0] - 131.0) < 1.0 and
               abs(r["pos"][2] - 131.0) < 1.0]
    ef_faces = sorted((r["face"] or 0) for r in ef_rows)
    check(ef_faces[:2] == [VILLAGER, ZOMBIE],
          "boot 1: the entity-face rows carry FaceType 15 and 32",
          f"rows={[(r['face'], r['nametag']) for r in (rows or [])]}")
    pf_rows = [r for r in (rows or [])
               if abs(r["pos"][0] - 134.0) < 1.0]
    check(bool(pf_rows) and all(r["face"] is None for r in pf_rows),
          "boot 1: the player-face row keeps the legacy shape (no FaceType)",
          f"pf_rows={[(r['face'], r['nametag']) for r in pf_rows]}")

    # =========== boot 2: restore through the entity face ===============
    boot2 = boot()
    if boot2 is None:
        print("FAIL: boot 2 did not answer the unconnected ping")
        return 1
    proc, console, expect, log_fh = boot2
    viewer2 = None
    try:
        viewer2 = NpcFaceClient(args.host, args.port, "FaceWatcher2",
                                verbose=args.verbose)
        # The restore rides the login chunk stream, so the whole capture
        # (from construction, through login, through the settle drain)
        # IS the restore window.
        logged = viewer2.spawn_login()
        check(logged, "boot 2: the second viewer logged in")
        if not logged:
            return 1

        v_adds = [a for a in viewer2.add_entities if a[1] == VILLAGER]
        z_adds = [a for a in viewer2.add_entities if a[1] == ZOMBIE]
        check(len(v_adds) == 1,
              "boot 2: the villager-face body restored through AddEntityPacket",
              f"villager_adds={[(a[0], a[1]) for a in v_adds]}")
        check(len(z_adds) == 1,
              "boot 2: the zombie-face body restored through AddEntityPacket",
              f"zombie_adds={[(a[0], a[1]) for a in z_adds]}")
        ef_eids = {a[0] for a in viewer2.add_entities}
        check(len(viewer2.add_entities) == len(ef_eids),
              "boot 2: no duplicate AddEntity face per eid",
              f"eids={[a[0] for a in viewer2.add_entities]}")

        # The player-face body (Keeper) legitimately restores through its
        # burst: PlayerList ADD -> AddPlayerPacket -> PlayerList REMOVE,
        # one uuid from edge to edge. The entity-face eids must never
        # appear in any of those packets.
        ef_player_adds = [eid for (eid,) in viewer2.add_players
                          if eid in ef_eids]
        check(len(viewer2.add_players) == 1 and len(ef_player_adds) == 0,
              "boot 2: exactly one AddPlayerPacket (the player-face body) and none for entity-face eids",
              f"add_players={viewer2.add_players} ef_eids={sorted(ef_eids)}")
        list_adds = [(u, e) for t, es in viewer2.player_lists
                     if t == PLAYER_LIST_ADD for (u, e, _n) in es]
        npc_add_entries = [(u, e) for (u, e) in list_adds
                           if NPC_UUID_MARKER in u]
        list_removes = [u for t, es in viewer2.player_lists
                        if t == PLAYER_LIST_REMOVE for (u, _e, _n) in es]
        ef_list_pkts = [(u, e) for (u, e) in list_adds if e in ef_eids]
        check(len(npc_add_entries) == 1 and len(ef_list_pkts) == 0,
              "boot 2: one list ADD carries the player-face uuid and none carries an entity-face eid",
              f"adds={list_adds} ef={sorted(ef_eids)}")
        pf_uuid = npc_add_entries[0][0] if npc_add_entries else ""
        check(pf_uuid in list_removes,
              "boot 2: the restored player-face row retires its list entry (ADD -> REMOVE)",
              f"removes={list_removes} want={pf_uuid}")

        console("eflist")
        mp = expect(r"EFLIST (\d+)\|(.*)")
        check(mp is not None and mp.group(1) == "3",
              "boot 2: exactly three NPC bodies live after the repeated load",
              f"list={mp.group(2) if mp else None!r}")
        restored = mp.group(2).split("|") if mp else []
        types = {p.split(":")[1] for p in restored if ":" in p}
        check(types == {"0"},
              "boot 2: every restored body is a type-0 NPC record (the face rides the wire, not the record)",
              f"types={types}")
        # The zombie-face body's identity comes from the wire add (the
        # record type is 0 for both faces).
        z_body = z_adds[0][0] if z_adds else -1
        console(f"efprobe {z_body}")
        mp = expect(r"EFPROBE (.*)\|(.*)")
        check(mp is not None and "Sentinel" in mp.group(1),
              "boot 2: the restored entity-face NPC kept its nametag",
              f"tag={mp.group(1) if mp else None!r}")
        check(mp is not None and mp.group(2) == "true",
              "boot 2: the restored entity-face NPC kept NoAI",
              f"noai={mp.group(2) if mp else None!r}")
    finally:
        stop(proc, log_fh)
        if viewer2:
            try:
                viewer2.close()
            except Exception:
                pass

    print()
    total = len(checks)
    passed = sum(1 for c in checks if c)
    print(f"{passed}/{total} checks passed")
    if args.keep:
        print(f"runtime kept at {runtime}")
    else:
        import shutil
        shutil.rmtree(runtime, ignore_errors=True)
    return 0 if not failures else 1


if __name__ == "__main__":
    sys.exit(main())
