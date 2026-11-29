#!/usr/bin/env python3
"""End-to-end arrow-vs-creative check for CurseStone.

Two protocol-84 clients (MCPE 0.15.10) on a flat server: S (survival
shooter) and V (victim standing in the line of fire). Verifies:

  scenario 1 (creative victim): an arrow that lands on a CREATIVE victim
     must end the flight with zero damage traffic - the shooter never
     receives EntityEvent(HURT) naming the victim, no SetEntityMotion for
     the victim, no SetHealth, and every MoveEntity position the shooter
     saw for the arrow (plus one motion step, which is what the client
     still simulates while the removal is in flight) stays clear of the
     victim's grown hitbox, so no client can render a hurt flash the
     server never authorised.
  scenario 2 (survival victim): the same shot keeps hurting a survival
     victim - the shooter sees the HURT event (real eid only; the era
     eid-0 self alias is a 0.8.x relic that resolves to nothing), the
     victim flashes itself, its health drops, and the arrow keeps its
     REAL client velocity so the victim's own client dead-reckons the
     arrow across the hitbox: that local touch is the only channel the
     0.15.10 client renders the hurt sound + red flash through on the
     body the player controls. The removal broadcast waits two ticks so
     the client's crossing lands while the arrow is still alive there.
  spawn freeze (creative scenarios only): arrows born near a CREATIVE
     player spawn with zero client velocity and stream only zero motion -
     the client can never dead-reckon the arrow into a hitbox the server
     will not authorise damage on. Survival victims are deliberately NOT
     frozen (see scenario 2).
  scenario 3 (point-blank, creative): a shot from 1.5 blocks ends the
     flight as a direct hit with no damage traffic at all and no client
     state anywhere near the victim.
  scenario 4 (point-blank, survival): the same shot still damages a
     survival victim (HURT + self flash + health drop + delayed removal)
     with the real client velocity untouched.

Usage:
    python3 tools/arrow_creative_flash_check.py [--server /path/to/CurseStone]
        [--host 127.0.0.1] [--port 19146] [--keep] [--verbose]

Exit code 0 = every check passed; 1 = at least one check failed.
"""
import argparse
import os
import struct
import subprocess
import sys
import tempfile
import time

sys.path.insert(0, __file__.rsplit("/", 1)[0])
from multiplayer_bow_check import BowClient, BOW, ARROW, ADD_ENTITY, REMOVE_ENTITY

# Entity ids / events (protocol 84).
TYPE_ARROW = 80
HURT_ANIMATION = 2
DEATH_ANIMATION = 3
ENTITY_EVENT = 0x18

# Flat world layout (grass surface at y=3, spawn 128,4,128).
SHOOTER = (128.5, 4, 128.5)
VICTIM = (128.5, 4, 132.5)  # 4 blocks south, straight ahead of yaw=0
SHOOTER_CLOSE = (128.5, 4, 131.0)  # 1.5 blocks from VICTIM: direct-hit range

# Victim grown hitbox used by the server scan: [x-0.6, y-0.3, z-0.6]..
# [x+0.6, y+2.1, z+0.6].
BOX_MARGIN = 0.001

# The removal broadcast of a survival hit waits two server ticks so the
# victim's own client can still cross the hitbox with its dead-reckoned
# arrow (the local touch renders the hurt sound + red flash). Locally the
# two ticks are ~100ms; the floor leaves room for scheduler jitter.
MIN_REMOVAL_DELAY_S = 0.04


def in_grown_box(x, y, z, vx=0.0, vy=0.0, vz=0.0):
    """True when (x,y,z) - optionally after one motion step - falls inside
    the victim's grown hitbox."""
    px, py, pz = x + vx, y + vy, z + vz
    return (VICTIM[0] - 0.6 - BOX_MARGIN <= px <= VICTIM[0] + 0.6 + BOX_MARGIN and
            VICTIM[1] - 0.3 - BOX_MARGIN <= py <= VICTIM[1] + 2.1 + BOX_MARGIN and
            VICTIM[2] - 0.6 - BOX_MARGIN <= pz <= VICTIM[2] + 0.6 + BOX_MARGIN)


def in_real_box(x, y, z):
    """True when the point falls inside the victim's real (client-side)
    hitbox, shrunk 0.25 to absorb stale client motion drift."""
    return (VICTIM[0] - 0.05 <= x <= VICTIM[0] + 0.05 and
            VICTIM[1] + 0.25 <= y <= VICTIM[1] + 1.55 and
            VICTIM[2] - 0.05 <= z <= VICTIM[2] + 0.05)


class ArrowFlashClient(BowClient):
    """BowClient + RemoveEntityPacket capture + ordered arrow stream log."""

    def __init__(self, host, port, name, verbose=False):
        super().__init__(host, port, name, verbose=verbose)
        self.removes = []  # eids
        self.remove_times = {}  # eid -> monotonic arrival time of RemoveEntity
        self.event_times = {}   # (eid, event) -> monotonic arrival time
        self.stream = []   # ('mv', eid, x, y, z) / ('mo', eid, mx, my, mz)

    def on_game_packet(self, p: bytes):
        if p and p[0] == REMOVE_ENTITY and len(p) >= 9:
            eid = struct.unpack(">q", p[1:9])[0]
            self.removes.append(eid)
            self.remove_times.setdefault(eid, time.monotonic())
            return
        if p and p[0] == ADD_ENTITY and len(p) >= 37:
            eid = struct.unpack(">q", p[1:9])[0]
            etype = struct.unpack(">i", p[9:13])[0]
            x, y, z = struct.unpack(">fff", p[13:25])
            mx, my, mz = struct.unpack(">fff", p[25:37])
            self.stream.append(("add", eid, etype, x, y, z, mx, my, mz))
        elif p and p[0] == 0x0F and len(p) >= 21:  # MOVE_ENTITY
            eid = struct.unpack(">q", p[1:9])[0]
            x, y, z = struct.unpack(">fff", p[9:21])
            self.stream.append(("mv", eid, x, y, z))
        elif p and p[0] == 0x23 and len(p) >= 21:  # SET_ENTITY_MOTION
            eid = struct.unpack(">q", p[1:9])[0]
            mx, my, mz = struct.unpack(">fff", p[9:21])
            self.stream.append(("mo", eid, mx, my, mz))
        if p and p[0] == ENTITY_EVENT and len(p) >= 10:
            eid = struct.unpack(">q", p[1:9])[0]
            self.event_times.setdefault((eid, p[9]), time.monotonic())
        BowClient.on_game_packet(self, p)


def main() -> int:
    ap = argparse.ArgumentParser(description="CurseStone arrow-vs-creative check")
    ap.add_argument("--server", default="/tmp/cs_build/CurseStone")
    ap.add_argument("--host", default="127.0.0.1")
    ap.add_argument("--port", type=int, default=19146)
    ap.add_argument("--keep", action="store_true")
    ap.add_argument("--verbose", action="store_true")
    args = ap.parse_args()

    if not os.path.isfile(args.server):
        print(f"FAIL: server binary not found: {args.server}")
        return 1

    runtime = tempfile.mkdtemp(prefix="cs_arrowflash_")
    with open(os.path.join(runtime, "server.properties"), "w") as f:
        # view-distance=2: the login chunk burst must fit the simulated
        # client's UDP buffers. At radius 4 the server streams 42 chunks
        # x83KB in one burst; the second client's socket queue overflows,
        # its ACKs die mid-flood, the session's recovery window fills and
        # the sweep reaps it ~5s later. The scenarios only need ~2 chunks
        # of view (shooter and victim are 4 blocks apart).
        f.write("server-ip=127.0.0.1\nserver-port=%d\nmax-players=5\n"
                "motd=ArrowFlash\nview-distance=2\ngamemode=0\n" % args.port)
    with open(os.path.join(runtime, "ops.txt"), "w") as f:
        f.write("FlashOne\nFlashTwo\n")
    with open(os.path.join(runtime, "cursestone.yml"), "w") as f:
        f.write("settings:\n  async-workers: 2\n  autosave-ticks: 6000\n"
                "world:\n  format: \"anvil\"\n  generator: \"flat\"\n"
                "memory:\n  max-mb: 512\n  gc-interval-ticks: 200\n")

    env = dict(os.environ)
    extra_ld = os.path.dirname(os.path.abspath(args.server))
    env["LD_LIBRARY_PATH"] = (env.get("LD_LIBRARY_PATH", "") + ":" + extra_ld).lstrip(":")

    server_log = os.path.join(runtime, "server.log")
    # stdout+stderr ride the same log file: the server's logger writes it
    # anyway, and ad-hoc stderr diagnostics from the binary land here too.
    logf = open(server_log, "a")
    proc = subprocess.Popen([args.server], cwd=runtime, env=env,
                            stdin=subprocess.PIPE, stdout=logf,
                            stderr=logf)

    def console(cmd: str):
        try:
            proc.stdin.write((cmd + "\n").encode())
            proc.stdin.flush()
        except BrokenPipeError:
            pass

    failures = []

    def check(cond, label, detail=""):
        print(("  PASS  " if cond else "  FAIL  ") + label +
              ("" if cond or not detail else f"   [{detail}]"))
        if not cond:
            failures.append(label)

    try:
        deadline = time.time() + 40
        booted = False
        while time.time() < deadline:
            if proc.poll() is not None:
                print("FAIL: server process exited during boot")
                return 1
            try:
                with open(server_log) as f:
                    if "Server ready" in f.read():
                        booted = True
                        break
            except FileNotFoundError:
                pass
            time.sleep(0.4)
        if not booted:
            print("FAIL: server never printed Done")
            return 1

        # Victim joins first and stands in the line of fire.
        v = ArrowFlashClient(args.host, args.port, "FlashTwo", verbose=args.verbose)
        print("stage: victim V handshake+login")
        if not v.handshake() or not v.login():
            print("FAIL: V handshake/login")
            return 1
        v.drain(4.0)
        v.player_action(6)  # SPAWN_SAME_DIMENSION
        v.move_to(*VICTIM)
        v.drain(1.5)
        if v.eid == 0:
            print("FAIL: V never received StartGame (no eid)")
            return 1
        print(f"  V eid={v.eid}")

        # Send-only keepalive thread for V: the session sweep reaps a body
        # whose client goes quiet for ~5s, and a body that stops receiving
        # (a stalled retransmission stream) stops ACKing, which IS going
        # quiet. Sending a position update every 0.8s keeps inbound traffic
        # on the server side flowing for V's session no matter what the
        # chunk burst did. sendto on a UDP socket is thread-safe and never
        # races the main thread's drain() recvfrom.
        import threading
        v_alive = threading.Event()

        def _v_keepalive():
            while v_alive.is_set():
                try:
                    v.move_to(VICTIM[0], VICTIM[1], VICTIM[2], yaw=0.0, pitch=0.0)
                except Exception as e:
                    import traceback
                    print("V keepalive ERROR:", repr(e))
                    traceback.print_exc()
                    return
                v_alive.wait(0.8)

        v_thread = threading.Thread(target=_v_keepalive, daemon=True)
        v_thread.start()

        def settle(seconds):
            """Keep BOTH simulated sessions fed for `seconds`: the server
            reaps sessions that stop answering RakNet keepalives, and the
            simulated clients only answer while drain() runs. Long one-side
            sleeps (the shooter's setup while the victim idles) used to get
            the idle client's session reaped mid-scenario, which silently
            removed the victim from the server's player list and hollowed
            out every later check."""
            deadline = time.time() + seconds
            while time.time() < deadline:
                s.drain(0.2)
                v.drain(0.2)


        # Shooter joins, stocks bow + arrows, returns to survival.
        s = ArrowFlashClient(args.host, args.port, "FlashOne", verbose=args.verbose)
        print("stage: shooter S handshake+login")
        if not s.handshake() or not s.login():
            print("FAIL: S handshake/login")
            return 1
        # V must keep answering RakNet keepalives during S's setup: the
        # session sweep reaps a body whose client goes quiet for ~8s, and
        # the simulated clients only answer while their drain() runs.
        s.drain(2.0)
        v.drain(0.3)
        s.drain(2.0)
        v.drain(0.3)
        s.player_action(6)
        s.move_to(*SHOOTER)
        s.drain(1.5)
        v.drain(0.3)
        if s.eid == 0:
            print("FAIL: S never received StartGame (no eid)")
            return 1
        print(f"  S eid={s.eid}")

        s.say("/gamemode 1")
        settle(0.8)
        s.creative_take(1, ARROW, 10, 0)
        s.creative_take(0, BOW, 1, 0)
        settle(0.6)
        s.say("/gamemode 0")
        settle(0.8)
        s.mob_equipment(0, BOW, 0)
        settle(0.4)
        # Both sessions have now idled through the setup; one more
        # interleaved feed so the victim enters the scenario fresh.
        settle(0.3)

        def shoot(from_pos=SHOOTER):
            """Full draw + release aimed straight at the victim."""
            s.move_to(from_pos[0], from_pos[1], from_pos[2], yaw=0.0, pitch=0.0)
            settle(0.3)
            s.draw_air(BOW)
            settle(1.05)  # ~21 ticks -> full charge (both sessions stay fed)
            s.release()

        def arrow_of(client):
            cands = [e for e in client.add_entities
                     if e[1] == TYPE_ARROW and e[0] not in (s.eid, v.eid)]
            return cands[-1][0] if cands else None

        def clear_stream():
            for c in (s, v):
                c.add_entities.clear()
                c.motions.clear()
                c.move_entities.clear()
                c.entity_events.clear()
                c.healths.clear()
                c.removes.clear()
                c.remove_times.clear()
                c.event_times.clear()
                c.stream.clear()
            settle(0.3)
            v.drain(0.3)

        def replay_touches(client, aeid):
            """Replay the ordered stream like the client would: the state is
            the latest known position advanced by the latest known motion.
            Returns every state that lands inside the victim's grown hitbox
            (the client's arrow-touch prediction)."""
            pos, motion = None, None
            touches = []
            for ev in client.stream:
                if ev[0] == "add" and ev[1] == aeid:
                    pos, motion = (ev[3], ev[4], ev[5]), (ev[6], ev[7], ev[8])
                elif ev[0] == "mv" and ev[1] == aeid:
                    pos = (ev[2], ev[3], ev[4])
                elif ev[0] == "mo" and ev[1] == aeid:
                    motion = (ev[2], ev[3], ev[4])
                else:
                    continue
                if pos and motion and in_grown_box(pos[0] + motion[0],
                                                   pos[1] + motion[1],
                                                   pos[2] + motion[2]):
                    touches.append((pos, motion))
            return touches

        def creative_flight_checks(client, tag):
            """No client-known state - position, or position advanced by its
            motion - may reach a CREATIVE victim's hitbox: the server never
            authorises damage there, so nothing can mask a local hurt flash."""
            aeid = arrow_of(client)
            check(aeid is not None,
                  f"{tag}: shooter observed the arrow entity spawn",
                  f"add_entities={[(e[0], e[1]) for e in client.add_entities[-4:]]}")
            if aeid is None:
                return None
            moves = [m for m in client.move_entities if m[0] == aeid]
            check(bool(moves),
                  f"{tag}: arrow streamed MoveEntity positions",
                  f"moves={len(moves)}")
            inside = [m for m in moves if in_grown_box(m[1], m[2], m[3])]
            check(not inside,
                  f"{tag}: no streamed arrow position enters the victim hitbox",
                  f"inside={inside[-3:]}")
            touches = replay_touches(client, aeid)
            check(not touches,
                  f"{tag}: no client-known state advanced by its motion "
                  "reaches the victim",
                  f"touches={touches[-2:]}")
            check(aeid in client.removes,
                  f"{tag}: arrow removed after the hit",
                  f"removes={client.removes[-4:]}")
            return aeid

        def survival_flight_checks(client, aeid, tag):
            """Survival contract: the client keeps the REAL arrow velocity,
            so its own dead-reckoned step crosses the victim's grown hitbox
            (the arrow-touch prediction that renders the hurt sound + red
            flash), and the removal broadcast waits for that crossing."""
            mos = [e for e in client.stream
                   if e[0] == "mo" and e[1] == aeid]
            check(bool(mos),
                  f"{tag}: arrow streamed motion packets",
                  f"mos={len(mos)}")
            nonzero = [e for e in mos if abs(e[2]) > 1e-6 or
                       abs(e[3]) > 1e-6 or abs(e[4]) > 1e-6]
            check(bool(nonzero),
                  f"{tag}: survival victim keeps the real client velocity "
                  "(no motion freeze)",
                  f"nonzero={nonzero[-2:]}")
            touches = replay_touches(client, aeid)
            check(bool(touches),
                  f"{tag}: the client's dead-reckoned arrow crosses the "
                  "victim hitbox (hurt-sound prediction touch)",
                  f"touches={touches[-2:]}")
            check(aeid in client.removes,
                  f"{tag}: arrow removed after the hit",
                  f"removes={client.removes[-4:]}")

        def creative_spawn_checks(client, aeid, tag):
            """Near-creative spawn contract: the arrow is born with zero
            client velocity and no motion packet ever carries a real
            launch speed, so a client tick between bursts cannot advance
            the arrow model on its own."""
            adds = [e for e in client.stream
                    if e[0] == "add" and e[1] == aeid]
            check(bool(adds) and all(abs(e[6]) < 1e-6 and abs(e[7]) < 1e-6
                                     and abs(e[8]) < 1e-6 for e in adds),
                  f"{tag}: near-creative AddEntity spawn speed is zeroed",
                  f"adds={adds[-2:]}")
            mos = [e for e in client.stream if e[0] == "mo" and e[1] == aeid]
            nonzero = [e for e in mos if abs(e[2]) > 1e-6 or
                       abs(e[3]) > 1e-6 or abs(e[4]) > 1e-6]
            check(not nonzero,
                  f"{tag}: every streamed motion for the arrow is zero",
                  f"nonzero={nonzero[-3:]}")

        def survival_spawn_checks(client, aeid, tag):
            """Near-survival spawn contract: the arrow keeps its REAL launch
            velocity on the client (the prediction touch needs it)."""
            adds = [e for e in client.stream
                    if e[0] == "add" and e[1] == aeid]
            check(bool(adds) and any(abs(e[6]) > 1e-6 or abs(e[7]) > 1e-6
                                     or abs(e[8]) > 1e-6 for e in adds),
                  f"{tag}: AddEntity spawn keeps the real launch velocity",
                  f"adds={adds[-2:]}")

        # ================= Scenario 1: creative victim ==================
        print("stage: scenario 1 - arrow lands on a CREATIVE victim")
        v.say("/gamemode 1")
        settle(0.8)

        clear_stream()
        shoot()
        s.drain(3.5)
        v.drain(3.5)

        aeid1 = creative_flight_checks(s, "creative")
        if aeid1 is not None:
            creative_spawn_checks(s, aeid1, "creative")
        hurt_to_shooter = [e for e in s.entity_events
                           if e[0] == v.eid and e[1] == HURT_ANIMATION]
        check(not hurt_to_shooter,
              "creative victim: shooter receives NO HURT event for the victim",
              f"events={s.entity_events[-6:]}")
        kb_to_shooter = [m for m in s.motions if m[0] == v.eid]
        check(not kb_to_shooter,
              "creative victim: shooter receives NO knockback motion for the victim",
              f"motions={kb_to_shooter}")
        check(not s.healths,
              "creative victim: shooter receives no SetHealth traffic",
              f"healths={s.healths}")
        v_evil = [e for e in v.entity_events
                  if e[0] in (v.eid, 0) and e[1] == HURT_ANIMATION]
        check(not v_evil,
              "creative victim: victim's own client shows no hurt flash",
              f"events={v.entity_events[-6:]}")
        check(not v.healths,
              "creative victim: victim's health untouched",
              f"healths={v.healths}")
        v_death = [e for e in v.entity_events if e[1] == DEATH_ANIMATION]
        check(not v_death,
              "creative victim: victim did not die",
              f"events={v.entity_events[-6:]}")

        # ================= Scenario 2: survival victim ===================
        print("stage: scenario 2 - arrow lands on a SURVIVAL victim")
        v.say("/gamemode 0")
        settle(0.8)
        # Walk out and back so the gamemode change is applied client-side too.
        v.move_to(VICTIM[0], VICTIM[1], VICTIM[2] + 1.0)
        settle(0.3)
        v.move_to(*VICTIM)
        settle(0.4)

        clear_stream()
        shoot()
        s.drain(3.0)
        v.drain(1.0)

        aeid2 = arrow_of(s)
        check(aeid2 is not None,
              "survival: shooter observed the arrow entity spawn",
              f"add_entities={[(e[0], e[1]) for e in s.add_entities[-4:]]}")
        if aeid2 is not None:
            survival_flight_checks(s, aeid2, "survival")
            survival_spawn_checks(s, aeid2, "survival")
        hurt_to_shooter = [e for e in s.entity_events
                           if e[0] == v.eid and e[1] == HURT_ANIMATION]
        check(bool(hurt_to_shooter),
              "survival victim: shooter sees the HURT flash for the victim",
              f"events={s.entity_events[-6:]}")
        own_flash = [e for e in v.entity_events
                     if e[0] == v.eid and e[1] == HURT_ANIMATION]
        check(bool(own_flash),
              "survival victim: victim flashes itself (real eid event, "
              "no eid-0 alias)",
              f"events={v.entity_events[-6:]}")
        no_alias = [e for e in v.entity_events
                    if e[0] == 0 and e[1] == HURT_ANIMATION]
        check(not no_alias,
              "survival victim: no dead eid-0 alias event is sent",
              f"events={no_alias}")
        check(any(h < 20 for h in v.healths),
              "survival victim: victim's health dropped",
              f"healths={v.healths}")
        # The removal broadcast waits for the client's own crossing: at
        # least two server ticks between the HURT event and the removal.
        hurt_t = s.event_times.get((v.eid, HURT_ANIMATION))
        rm_t = s.remove_times.get(aeid2) if aeid2 is not None else None
        check(hurt_t is not None and rm_t is not None and
              rm_t - hurt_t >= MIN_REMOVAL_DELAY_S,
              "survival victim: removal waits >= 2 ticks after the hurt "
              "event (client-touch window)",
              f"delta={(rm_t - hurt_t) if hurt_t is not None and rm_t is not None else None}")
        v_death = [e for e in v.entity_events if e[1] == DEATH_ANIMATION]
        check(not v_death,
              "survival victim: one arrow does not kill from full health",
              f"events={v.entity_events[-6:]}")

        # ============ Scenario 3: point-blank, creative victim ===========
        print("stage: scenario 3 - point-blank shot at a CREATIVE victim")
        v.say("/gamemode 1")
        settle(0.8)

        s.move_to(*SHOOTER_CLOSE)
        settle(0.4)

        clear_stream()
        shoot(SHOOTER_CLOSE)
        s.drain(3.5)
        v.drain(3.5)

        aeid3 = arrow_of(s)
        check(aeid3 is not None,
              "point-blank creative: shooter observed the arrow spawn")
        if aeid3 is not None:
            creative_spawn_checks(s, aeid3, "point-blank creative")
            moves3 = [m for m in s.move_entities if m[0] == aeid3]
            inside3 = [m for m in moves3 if in_grown_box(m[1], m[2], m[3])]
            check(not inside3,
                  "point-blank creative: no streamed arrow position enters "
                  "the victim hitbox",
                  f"inside={inside3[-3:]}")
            check(aeid3 in s.removes,
                  "point-blank creative: arrow removed after the hit",
                  f"removes={s.removes[-4:]}")
        pb_hurt = [e for e in s.entity_events
                   if e[0] == v.eid and e[1] == HURT_ANIMATION]
        check(not pb_hurt,
              "point-blank creative: shooter receives NO HURT event",
              f"events={s.entity_events[-6:]}")
        pb_self = [e for e in v.entity_events
                   if e[0] in (v.eid, 0) and e[1] == HURT_ANIMATION]
        check(not pb_self,
              "point-blank creative: victim's own client shows no hurt flash",
              f"events={v.entity_events[-6:]}")
        check(not v.healths,
              "point-blank creative: victim's health untouched",
              f"healths={v.healths}")

        # ============ Scenario 4: point-blank, survival victim ===========
        print("stage: scenario 4 - point-blank shot at a SURVIVAL victim")
        v.say("/gamemode 0")
        settle(0.8)
        v.move_to(VICTIM[0], VICTIM[1], VICTIM[2] + 1.0)
        settle(0.3)
        v.move_to(*VICTIM)
        settle(0.4)

        clear_stream()
        shoot(SHOOTER_CLOSE)
        s.drain(3.0)
        v.drain(1.0)

        aeid4 = arrow_of(s)
        check(aeid4 is not None,
              "point-blank survival: shooter observed the arrow spawn")
        if aeid4 is not None:
            survival_flight_checks(s, aeid4, "point-blank survival")
            survival_spawn_checks(s, aeid4, "point-blank survival")
            check(aeid4 in s.removes,
                  "point-blank survival: arrow removed after the hit",
                  f"removes={s.removes[-4:]}")
        pb_hurt = [e for e in s.entity_events
                   if e[0] == v.eid and e[1] == HURT_ANIMATION]
        check(bool(pb_hurt),
              "point-blank survival: shooter sees the HURT flash",
              f"events={s.entity_events[-6:]}")
        pb_self = [e for e in v.entity_events
                   if e[0] == v.eid and e[1] == HURT_ANIMATION]
        check(bool(pb_self),
              "point-blank survival: victim flashes itself (real eid event)",
              f"events={v.entity_events[-6:]}")
        check(any(h < 20 for h in v.healths),
              "point-blank survival: victim's health dropped",
              f"healths={v.healths}")

    finally:
        try:
            v_alive.clear()
            v_thread.join(timeout=2.0)
        except Exception:
            pass
        try:
            console("stop")
        except Exception:
            pass
        time.sleep(0.5)
        try:
            proc.terminate()
            proc.wait(timeout=5)
        except Exception:
            proc.kill()
        if not args.keep:
            import shutil
            shutil.rmtree(runtime, ignore_errors=True)

    print()
    if failures:
        print(f"FAILED ({len(failures)}):")
        for f in failures:
            print(f"  - {f}")
        return 1
    print("ALL CHECKS PASSED")
    return 0


if __name__ == "__main__":
    sys.exit(main())
