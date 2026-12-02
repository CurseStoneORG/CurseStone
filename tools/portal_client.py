#!/usr/bin/env python3
"""Shared live-server login client for the harness checks.

PortalClient extends fall_damage_check.FallClient with the parts a
multi-packet check needs:

  - a dedicated RX thread: ACKs and split reassembly never stall while
    the main thread sleeps, which is what keeps the server's
    retransmit flood from drowning the session;
  - RakNet reliable delivery: track + retransmit on NACK / RTO;
  - the common game actions (move, chat, creative take, use-item-on)
    and position / dimension / block telemetry.

Consumers: getplayer_kill_check.py, fire_particles_check.py,
particle_check.py, plugin_particles_check.py.
"""
import queue
import socket
import struct
import sys
import threading
import time
import zlib

sys.path.insert(0, __file__.rsplit("/", 1)[0])
from fall_damage_check import FallClient, bestr  # noqa: E402

MOVE_PLAYER = 0x10
USE_ITEM = 0x1F
CONTAINER_SET_SLOT = 0x2C
CHANGE_DIMENSION = 0x36
UPDATE_BLOCK = 0x13


class PortalClient(FallClient):
    """Login client with a dedicated RX thread: ACKs and split
    reassembly never stall while the main thread sleeps, which is what
    keeps the server's retransmit flood from drowning the session."""

    def __init__(self, *a, **k):
        super().__init__(*a, **k)
        self.last_reset = None      # last MOVE_PLAYER mode=RESET (x,y,z)
        self.dimensions = []        # CHANGE_DIMENSION dimension values
        self.portal_blocks = 0      # UPDATE_BLOCK carrying block 90
        self.unacked = {}           # raknet seq -> (raw datagram, sent_ms)
        self.rxq = queue.Queue()
        self._stop = False

    # ---- minimal reliable delivery: track + retransmit on NACK/RTO ----
    def send_game(self, inner: bytes):
        raw = self.send_encapsulated(inner, reliability=3)
        seq = self.send_seq - 1
        self.unacked[seq] = (raw, time.time())
        self.send_raw(raw)

    def _parse_records(self, data: bytes, off: int):
        """RakNet ACK/NACK record list: count u16, then single/range recs."""
        if off + 2 > len(data):
            return []
        count = int.from_bytes(data[off:off + 2], "big")
        off += 2
        seqs = []
        for _ in range(count):
            if off >= len(data):
                break
            kind = data[off]
            off += 1
            if kind == 0x01:
                seqs.append(int.from_bytes(data[off:off + 3], "little"))
                off += 3
            elif kind == 0x00 and off + 6 <= len(data):
                lo = int.from_bytes(data[off:off + 3], "little")
                hi = int.from_bytes(data[off + 3:off + 6], "little")
                seqs.extend(range(lo, hi + 1))
                off += 6
        return seqs

    def _handle_datagram(self, data: bytes):
        if not data:
            return
        if data[0] == 0xC0:                      # ACK
            for seq in self._parse_records(data, 1):
                self.unacked.pop(seq, None)
            return
        if data[0] == 0xA0:                      # NACK -> resend now
            now = time.time()
            for seq in self._parse_records(data, 1):
                if seq in self.unacked:
                    raw, _ = self.unacked[seq]
                    self.send_raw(raw)
                    self.unacked[seq] = (raw, now)
            return
        if 0x80 <= data[0] <= 0x8F:
            rel = (data[4] >> 5) & 0x07
            if rel in (2, 3, 4, 6, 7):
                self.send_ack(data[1] | (data[2] << 8) | (data[3] << 16))
        for payload, is_split, count, sid, idx in self.parse_datagram(data):
            if is_split:
                whole = self.add_fragment(payload, count, sid, idx)
                if whole:
                    self.rxq.put(whole)
            else:
                self.rxq.put(payload)

    def start_rx(self):
        def loop():
            self.sock.settimeout(0.3)
            while not self._stop:
                try:
                    data, _ = self.sock.recvfrom(65536)
                except socket.timeout:
                    # RTO: retransmit anything unacknowledged for >1s.
                    now = time.time()
                    for seq in [s for s, (_, t) in self.unacked.items()
                                if now - t > 1.0]:
                        raw, _ = self.unacked[seq]
                        self.send_raw(raw)
                        self.unacked[seq] = (raw, now)
                    continue
                except OSError:
                    break
                self._handle_datagram(data)
        t = threading.Thread(target=loop, daemon=True)
        t.start()
        return t

    def watch(self, seconds: float):
        deadline = time.time() + seconds
        while time.time() < deadline:
            try:
                self.classify(self.rxq.get(timeout=0.2))
            except queue.Empty:
                pass

    def classify(self, payload: bytes):
        if not payload:
            return
        if payload[0] == 0xFE and len(payload) > 5:
            body = payload[1:]
            if body[0] == 0x06 and len(body) > 5:
                clen = int.from_bytes(body[1:5], "big")
                try:
                    raw = zlib.decompress(body[5:5 + clen])
                except zlib.error:
                    return
                i = 0
                while i + 4 < len(raw):
                    sublen = int.from_bytes(raw[i:i + 4], "big")
                    sub = raw[i + 4:i + 4 + sublen]
                    self.classify(sub)
                    i += 4 + sublen
                return
        if payload[0] == MOVE_PLAYER and len(payload) >= 34:
            mode = payload[33]
            if mode == 1:
                x, y, z = struct.unpack(">fff", payload[9:21])
                self.last_reset = (x, y, z)
        elif payload[0] == CHANGE_DIMENSION and len(payload) >= 14:
            self.dimensions.append(payload[1])
        elif payload[0] == UPDATE_BLOCK and len(payload) >= 10:
            # wire: x(i32) z(i32) y(u8) blockId(u8) flags/data(u8)
            if payload[9] == 90:   # nether portal block reached the wire
                self.portal_blocks += 1
        FallClient.classify(self, payload)

    # -- helpers --
    def move(self, x, y_eye, z, on_ground=True):
        mp = bytes([MOVE_PLAYER]) + struct.pack(">q", 1)
        mp += struct.pack(">fff", x, y_eye, z)
        mp += struct.pack(">fff", 90.0, 90.0, 0.0)
        mp += bytes([0, 1 if on_ground else 0])
        self.send_game(mp)

    def say(self, msg):
        self.send_game(bytes([0x07, 1]) + bestr(self.name) + bestr(msg))

    def creative_take(self, slot, item_id):
        cs = bytes([CONTAINER_SET_SLOT])
        cs += bytes([0])                      # windowid 0 (inventory)
        cs += struct.pack(">h", slot)         # slot
        cs += struct.pack(">h", 0)            # hotbarSlot
        cs += struct.pack(">h", item_id)
        cs += bytes([1])                      # count
        cs += struct.pack(">h", 0)            # damage
        cs += struct.pack("<H", 0)            # no nbt
        self.send_game(cs)

    def use_item_on(self, tx, ty, tz, face, px, py, pz, item_id):
        ui = bytes([USE_ITEM])
        ui += struct.pack(">iii", tx, ty, tz)   # clicked block
        ui += bytes([face])
        ui += struct.pack(">fff", 0.5, 1.0, 0.5)
        ui += struct.pack(">fff", px, py, pz)   # player position
        ui += struct.pack(">i", 0)              # slot
        ui += struct.pack(">h", item_id)
        ui += bytes([1])                        # count
        ui += struct.pack(">h", 0)              # damage
        ui += struct.pack("<H", 0)              # no nbt
        self.send_game(ui)
