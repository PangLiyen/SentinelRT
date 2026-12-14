#!/usr/bin/env python3
"""IT-01..IT-13 (spec 11.2) through the real wire protocol.

  it_run.py --local          services on the HOST SHIM (make -C qnx shim). Not target evidence.
  it_run.py --target IP      deployed QNX target (scripts/deploy_qnx.sh first).

IT-06 needs Role B's simulator and is not run here.
"""

import argparse
import datetime
import json
import os
import platform
import shutil
import socket
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
PORT = 7700
ORDER = ["event_logger", "health_monitor", "actuator_guard", "safety_core", "ingress"]
LOG = []  # every frame received, for host.ndjson


class Local:
    def __init__(self):
        self.procs = {}
        self.host = "127.0.0.1"
        self.dir = Path(tempfile.mkdtemp())
        os.environ["SENTINEL_SHIM_DIR"] = str(self.dir / "names")
        self.events = self.dir / "events.ndjson"

    def start(self):
        cfg = str(ROOT / "configs/safety_policy.example.json")
        for name in ORDER:
            args = [str(ROOT / f"qnx/build/shim/sentinel_{name}"), cfg]
            if name == "event_logger":
                args.append(str(self.events))
            with open(self.dir / f"{name}.log", "a") as log:
                self.procs[name] = subprocess.Popen(args, stdout=log, stderr=log)
            time.sleep(0.15)

    def kill(self, name):
        p = self.procs.pop(name)
        p.kill()
        p.wait()

    def stop(self):
        for name in list(self.procs):
            self.kill(name)

    def collect(self, out):
        if self.events.exists():
            shutil.copy(self.events, out / "events.ndjson")
        for log in self.dir.glob("*.log"):
            shutil.copy(log, out / log.name)


class Target:
    def __init__(self, ip):
        self.host = ip
        self.dest = f"{os.environ.get('QNX_USER', 'root')}@{ip}"

    def ssh(self, cmd):
        return subprocess.run(["ssh", self.dest, cmd], capture_output=True, text=True)

    def start(self):
        r = self.ssh("/tmp/sentinel/run_qnx_services.sh restart")
        if r.returncode:
            sys.exit(f"cannot start services: {r.stderr}")

    def kill(self, name):
        self.ssh(f"slay -f sentinel_{name}")

    def stop(self):
        self.ssh("/tmp/sentinel/run_qnx_services.sh stop")

    def collect(self, out):
        subprocess.run(["scp", f"{self.dest}:/tmp/sentinel/events.ndjson", str(out)], check=False)


class Client:
    def __init__(self, host, role):
        self.sock = socket.create_connection((host, PORT), timeout=5)
        self.sock.settimeout(None)
        self.msgs = []
        self.lock = threading.Lock()
        threading.Thread(target=self._read, daemon=True).start()
        self.send("CLIENT_HELLO", role=role, client_name="it-run")
        self.wait("HELLO_ACK")

    def _read(self):
        buf = b""
        try:
            while chunk := self.sock.recv(4096):
                buf += chunk
                *lines, buf = buf.split(b"\n")
                for line in lines:
                    m = json.loads(line)
                    with self.lock:
                        self.msgs.append((time.monotonic(), m))
                        LOG.append(m)
        except OSError:
            pass

    def send(self, kind, **fields):
        frame = {"protocol_version": 1, "message_type": kind, **fields}
        self.sock.sendall(json.dumps(frame, separators=(",", ":")).encode() + b"\n")

    def since(self, t, kind):
        with self.lock:
            return [(ts, m) for ts, m in self.msgs if ts >= t and m["message_type"] == kind]

    def wait(self, kind, pred=lambda m: True, timeout=3.0, since=0.0):
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            for ts, m in self.since(since, kind):
                if pred(m):
                    return ts, m
            time.sleep(0.005)
        raise AssertionError(f"timeout waiting for {kind}")

    def close(self):
        try:
            self.sock.shutdown(socket.SHUT_RDWR)
        except OSError:
            pass
        self.sock.close()


class Rig:
    """Services plus a minimal 20 Hz simulator connection and a ramping planner."""

    def __init__(self, env):
        self.env = env
        env.start()
        time.sleep(0.6)
        self.sim = Client(env.host, "SIMULATOR")
        self.planner = Client(env.host, "PLANNER")
        self.distance = 20000
        self.speed = 0
        self.sensing = True
        self.alive = True
        self.seq = 0
        self.v = 0
        self.sensor_seq = 0
        self.sim.send("SESSION_START", request_id=1)
        self.session = self.sim.wait("SESSION_STARTED")[1]["session_id"]
        threading.Thread(target=self._sense, daemon=True).start()
        self.sim.wait("SYSTEM_STATUS", lambda m: m["safety_state"] == "READY")

    def _sense(self):
        while self.alive:
            if self.sensing:
                st = self.sim.since(time.monotonic() - 0.2, "ACTUATOR_STATUS")
                self.speed = st[-1][1]["applied_speed_mm_s"] if st else 0
                self.sensor_seq += 1
                try:
                    self.sim.send("SENSOR_UPDATE", session_id=self.session,
                                  sensor_sequence_id=self.sensor_seq,
                                  obstacle_distance_mm=self.distance,
                                  current_speed_mm_s=self.speed, current_angular_mrad_s=0,
                                  sensor_valid=True)
                except OSError:
                    return
            time.sleep(0.05)

    def propose(self, speed, lease=150):
        self.seq += 1
        t = time.monotonic()
        self.planner.send("AI_PROPOSAL", session_id=self.session, sequence_id=self.seq,
                          requested_speed_mm_s=speed, requested_angular_mrad_s=0,
                          confidence_milli=900, requested_lease_ms=lease)
        return self.planner.wait("SAFETY_DECISION", lambda m: m["sequence_id"] == self.seq,
                                 since=t)[1]

    def drive(self, target, seconds):
        last = None
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            last = self.propose(min(target, self.v + 30))
            self.v = last["approved_speed_mm_s"] if last["decision"] == "APPROVE" else 0
            time.sleep(0.05)
        return last

    def status(self, pred, timeout=3.0, since=None):
        since = time.monotonic() if since is None else since
        return self.sim.wait("ACTUATOR_STATUS", pred, timeout, since)

    def system(self, pred, timeout=3.0):
        return self.sim.wait("SYSTEM_STATUS", pred, timeout, time.monotonic())

    def reset(self):
        t = time.monotonic()
        self.sim.send("RESET_REQUEST", session_id=self.session, request_id=7)
        return self.sim.wait("RESET_RESULT", since=t)[1]

    def close(self):
        self.alive = False
        self.sim.close()
        self.planner.close()
        self.env.stop()
        time.sleep(0.2)


def stopped(m):
    return m["applied_speed_mm_s"] == 0


def it01(r):
    r.system(lambda m: all(v == "OK" for v in m["services"].values()))


def it02_03(r):
    d = r.drive(200, 0.6)
    assert d["decision"] == "APPROVE", d
    _, st = r.status(lambda m: m["authorization_id"] == d["authorization_id"])
    assert st["applied_speed_mm_s"] == d["approved_speed_mm_s"], st


def it04(r):
    r.drive(100, 0.4)
    d = r.propose(1700)
    assert (d["decision"], d["reason_code"]) == ("REJECT", "SPEED_LIMIT"), d
    r.status(lambda m: m["applied_speed_mm_s"] > 0)


def it05(r):
    r.drive(300, 1.0)
    r.distance = 320  # enough for 300 mm/s (300 mm), not for 345 mm/s (328 mm)
    time.sleep(0.08)
    d = r.propose(345)
    assert d["reason_code"] == "INSUFFICIENT_STOPPING_DISTANCE", d


def it07(r):
    r.drive(200, 0.6)
    t = time.monotonic()
    ts, _ = r.status(stopped, since=t)
    assert ts - t <= 0.150 + 0.020 + 0.080, ts - t  # lease + 2 ticks + status period
    _, ev = r.sim.wait("EVENT", lambda m: m["event_type"] == "LEASE_EXPIRED", since=t)
    assert ev["latency_ns"] <= 20_000_000, ev


def it08(r):
    r.drive(200, 0.6)
    t = time.monotonic()
    r.planner.close()
    ts, _ = r.status(stopped, since=t)
    assert ts - t <= 0.300, ts - t
    r.sim.wait("SYSTEM_STATUS", lambda m: m["safety_state"] == "DEGRADED"
               and m["active_fault"] == "F_PLANNER_TIMEOUT", 1.0, t)


def it09(r):
    r.drive(200, 0.6)
    r.env.kill("safety_core")
    t = time.monotonic()
    ts, st = r.status(stopped, since=t)
    assert ts - t <= 0.150 + 0.020 + 0.080, ts - t


def it10_11(r):
    r.drive(100, 0.4)
    r.sensing = False
    r.system(lambda m: m["safety_state"] == "DEGRADED" and m["active_fault"] == "F_SENSOR_STALE")
    res = r.reset()
    assert (res["accepted"], res["reason_code"]) == (False, "RESET_SENSOR_NOT_FRESH"), res
    r.sensing = True
    time.sleep(0.3)
    res = r.reset()
    assert (res["accepted"], res["safety_state"]) == (True, "READY"), res
    r.seq, r.v = 0, 0
    assert r.propose(30)["decision"] == "APPROVE"


def p99(values):
    return sorted(values)[int(len(values) * 0.99)]


def it12(r):
    def sample():
        out = []
        for _ in range(60):
            d = r.propose(0)
            assert d["decision"] == "APPROVE", d
            out.append(d["core_latency_ns"])
            time.sleep(0.03)
        return out

    before = p99(sample())
    r.env.kill("event_logger")
    after = p99(sample())
    assert after <= max(2 * before, 2_000_000), (before, after)
    r.system(lambda m: m["services"]["logger"] == "LOST")


def it13(r):
    r.drive(200, 0.6)
    r.env.kill("actuator_guard")
    r.system(lambda m: m["safety_state"] == "ESTOP_LATCHED" and m["active_fault"] == "F_GUARD_LOST")
    t = time.monotonic() + 0.1
    time.sleep(0.4)
    assert not r.sim.since(t, "ACTUATOR_STATUS"), "status still published without a guard"


TESTS = [("IT-01", it01), ("IT-02/03", it02_03), ("IT-04", it04), ("IT-05", it05),
         ("IT-07", it07), ("IT-08", it08), ("IT-09", it09), ("IT-10/11", it10_11),
         ("IT-12", it12), ("IT-13", it13)]


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    mode = ap.add_mutually_exclusive_group(required=True)
    mode.add_argument("--local", action="store_true")
    mode.add_argument("--target")
    ap.add_argument("--only", help="run one test id")
    args = ap.parse_args()
    env = Local() if args.local else Target(args.target)

    results = []
    for name, fn in TESTS:
        if args.only and args.only != name:
            continue
        rig = None
        try:
            rig = Rig(env)
            fn(rig)
            results.append((name, "PASS", ""))
        except (AssertionError, OSError, KeyError) as e:
            results.append((name, "FAIL", repr(e)[:300]))
        finally:
            if rig:
                rig.close()
            else:
                env.stop()
        print(*results[-1], flush=True)

    passed = all(r[1] == "PASS" for r in results)
    stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M")
    kind = "host-shim" if args.local else "target"
    base = "artifacts/test-reports" if args.local else "artifacts/runs"
    out = ROOT / base / f"{stamp}-integration-{kind}"
    out.mkdir(parents=True, exist_ok=True)
    env.collect(out)
    sha = subprocess.run(["git", "-C", str(ROOT), "rev-parse", "HEAD"], capture_output=True,
                         text=True).stdout.strip()
    (out / "env.txt").write_text(
        f"mode={kind}\ngit_sha={sha}\nrunner={platform.platform()}\npython={platform.python_version()}\n")
    (out / "host.ndjson").write_text("".join(json.dumps(m) + "\n" for m in LOG))
    note = "**HOST SHIM run: emulated QNX IPC on Linux. NOT QNX evidence.**\n\n" if args.local else ""
    (out / "result.md").write_text(
        f"# Integration results\n\n{note}| Test | Result | Detail |\n|---|---|---|\n"
        + "".join(f"| {n} | {r} | {d} |\n" for n, r, d in results))
    print(f"evidence: {out.relative_to(ROOT)}")
    return 0 if passed else 1


if __name__ == "__main__":
    sys.exit(main())
