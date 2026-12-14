"""Malformed-frame fuzz client (B-13). Only point it at a mock or your own simulation target.

    python -m host.tools.fuzz_client --duration 600

Checks, from the host side only:
  * an observer connection keeps getting PONGs (no crash, no hang);
  * every frame our codec calls invalid draws the same PROTOCOL_ERROR code.
Whether a frame reached the core cannot be seen from here: check the target's events.
"""

import argparse
import asyncio
import json
import random
import sys
import time
from collections import Counter
from datetime import datetime
from typing import Any

from host import policy
from host.bridge.sentinel_client import codec
from host.tools.conformance import FIXTURES, Connection

SEEDS = [p.read_bytes().rstrip(b"\n") for p in sorted(FIXTURES.glob("*valid_messages/*.json"))]
TOKENS = [
    b"NaN",
    b"1e309",
    b"-1",
    b"4294967296",
    b'"',
    b"{",
    b"}",
    b"[",
    b"\x00",
    b"\xff",
    b",",
    b'"x":1',
    b"null",
    b"1.5",
    b"\\u0000",
]


def mutate(rng: random.Random) -> bytes:
    data = bytearray(rng.choice(SEEDS))
    for _ in range(rng.randint(1, 4)):
        at = rng.randrange(len(data) + 1)
        op = rng.randrange(5)
        if op == 0:
            data[at:at] = rng.choice(TOKENS)
        elif op == 1:
            del data[at : at + rng.randint(1, 20)]
        elif op == 2 and at < len(data):
            data[at] = rng.randrange(256)
        elif op == 3:
            data[at:at] = data[at : at + rng.randint(1, 30)]
        else:
            data[at:at] = b"9" * rng.choice([1, 25, 1100])
    return bytes(data).replace(b"\n", b" ") + b"\n"


def expected_code(frame: bytes, role: str) -> str | None:
    try:
        msg = codec.decode(frame, codec.HOST_TO_QNX)
    except codec.ProtocolError as exc:
        return exc.code
    kind = msg["message_type"]
    if kind == "CLIENT_HELLO" or not codec.role_allowed(kind, role):
        return "PROTO_ROLE_VIOLATION"
    return None


class Fuzzer:
    def __init__(self, host: str, port: int, seed: int) -> None:
        self.host, self.port = host, port
        self.rng = random.Random(seed)
        self.sent = 0
        self.codes: Counter[str] = Counter()
        self.findings: list[str] = []
        self.observations: list[str] = []
        self.max_pong_ms = 0.0
        self.alive = True
        self.server = "unknown"
        self.last_frame = b""

    def finding(self, text: str) -> None:
        if len(self.findings) < 50:
            self.findings.append(text)

    async def canary(self, conn: Connection) -> None:
        while True:
            start = time.monotonic()
            try:
                _, ponged = await conn.errors_until_pong()
            except (TimeoutError, ConnectionError, codec.ProtocolError) as exc:
                self.finding(f"canary lost: {exc!r}")
                self.alive = False
                return
            if not ponged:
                self.finding("canary connection closed by server")
                self.alive = False
                return
            self.max_pong_ms = max(self.max_pong_ms, (time.monotonic() - start) * 1000)
            await asyncio.sleep(0.2)

    async def mutation_round(self) -> None:
        role = self.rng.choice(["PLANNER", "SIMULATOR"])
        conn = await Connection.open(self.host, self.port, role)
        try:
            for _ in range(8):
                frame = mutate(self.rng)
                want = expected_code(frame, role)
                self.last_frame = frame
                conn.writer.write(frame)
                errors, ponged = await conn.errors_until_pong()
                self.sent += 1
                self.codes.update(errors[:1] or ["accepted"])
                got = errors[0] if errors else None
                if not ponged:
                    self.finding(f"{role} connection closed after: {frame[:200].hex()}")
                    break
                if got != want:
                    self.finding(f"{role} expected {want}, got {got}: {frame[:200].hex()}")
                    break
        except TimeoutError:
            self.finding(f"no reply within timeout: {frame[:200].hex()}")
        except ConnectionError:
            self.codes["disconnected"] += 1
        finally:
            conn.close()

    async def slowloris(self) -> None:
        conn = await Connection.open(self.host, self.port, None)
        try:
            for _ in range(10):
                conn.writer.write(b"{")
                await asyncio.sleep(0.3)
        finally:
            conn.close()

    async def flood(self) -> None:
        """Three slots in total and the canary holds one, so most of these must be closed."""
        conns = [await Connection.open(self.host, self.port, None) for _ in range(20)]
        await asyncio.sleep(0.3)
        still_open = 0
        for conn in conns:
            try:
                if await asyncio.wait_for(conn.reader.read(1), 0.02) == b"":
                    continue
            except TimeoutError:
                still_open += 1
            except ConnectionError:
                pass
        if still_open > 2:
            self.finding(f"flood: {still_open} extra connections left open")
        for conn in conns:
            conn.close()
        await asyncio.sleep(0.2)

    async def idle_slot_probe(self) -> None:
        idle = [await Connection.open(self.host, self.port, None) for _ in range(2)]
        await asyncio.sleep(2.5)  # past the proposed handshake timeout
        try:
            (await Connection.open(self.host, self.port, "SIMULATOR")).close()
        except ConnectionError:
            self.observations.append(
                "Connections idle for 2.5 s without CLIENT_HELLO locked out a real client. "
                "Ingress needs a handshake timeout."
            )
        finally:
            for conn in idle:
                conn.close()
            await asyncio.sleep(0.2)

    async def run(self, duration: float) -> None:
        observer = await Connection.open(self.host, self.port, "OBSERVER")
        watch = asyncio.create_task(self.canary(observer))
        try:
            await self.idle_slot_probe()
            await self.flood()
            await self.slowloris()
            end = time.monotonic() + duration
            rounds = 0
            while time.monotonic() < end and self.alive:
                rounds += 1
                await self.mutation_round()
                if rounds % 500 == 0:
                    await self.slowloris()
                    await self.flood()
                await asyncio.sleep(0.01)
        except (OSError, TimeoutError, codec.ProtocolError) as exc:
            # A dead or misbehaving target is the result we are looking for: report it.
            self.alive = False
            self.finding(f"run aborted: {exc!r}; last frame: {self.last_frame[:200].hex()}")
        finally:
            watch.cancel()
            await asyncio.gather(watch, return_exceptions=True)
            observer.close()

    def report(self, duration: float, seed: int) -> str:
        lines = ["# Fuzz run", ""]
        if self.server != "qnx":
            lines += [f"**Target identified itself as `{self.server}`. Not evidence.**", ""]
        lines += [
            f"Target {self.host}:{self.port}, {duration:g} s, seed {seed}.",
            f"Mutated frames: {self.sent}. Longest PONG: {self.max_pong_ms:.1f} ms.",
            f"Result: **{'FAIL' if self.findings else 'PASS'}** (host-side checks only)",
            "",
            "## Replies",
            *[f"- {code}: {n}" for code, n in self.codes.most_common()],
            "",
            "## Findings",
            *([f"- {f}" for f in self.findings] or ["- none"]),
            "",
            "## Observations",
            *([f"- {o}" for o in self.observations] or ["- none"]),
        ]
        return "\n".join(lines) + "\n"


async def server_kind(host: str, port: int) -> str:
    reader, writer = await asyncio.open_connection(host, port)
    hello: dict[str, Any] = codec.message("CLIENT_HELLO", role="OBSERVER", client_name="probe")
    writer.write(codec.encode(hello, codec.HOST_TO_QNX))
    reply = json.loads(await asyncio.wait_for(reader.readline(), 3))
    writer.close()
    await asyncio.sleep(0.2)
    return reply.get("server", "unknown")


async def fuzz(host: str, port: int, duration: float, seed: int) -> Fuzzer:
    fuzzer = Fuzzer(host, port, seed)
    fuzzer.server = await server_kind(host, port)
    await fuzzer.run(duration)
    return fuzzer


def main() -> None:
    host, port = policy.ingress_address()
    parser = argparse.ArgumentParser(description="fuzz the ingress")
    parser.add_argument("--host", default=host)
    parser.add_argument("--port", type=int, default=port)
    parser.add_argument("--duration", type=float, default=600)
    parser.add_argument("--seed", type=int, default=random.randrange(2**31))
    args = parser.parse_args()
    fuzzer = asyncio.run(fuzz(args.host, args.port, args.duration, args.seed))
    suffix = "" if fuzzer.server == "qnx" else "-MOCK"
    out = policy.ROOT / "artifacts/test-reports" / f"fuzz-{datetime.now():%Y%m%d-%H%M%S}{suffix}"
    out.mkdir(parents=True, exist_ok=True)
    (out / "report.md").write_text(fuzzer.report(args.duration, args.seed))
    print((out / "report.md").read_text())
    print(f"written to {out / 'report.md'}")
    sys.exit(1 if fuzzer.findings else 0)


if __name__ == "__main__":
    main()
