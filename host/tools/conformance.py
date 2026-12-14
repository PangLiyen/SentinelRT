"""Replay every fixture against an ingress and check PROTOCOL_ERROR codes (B-08).

    python -m host.tools.conformance [--host H] [--port P]

Each case is followed by a PING: errors that arrive before the PONG belong to the case.
"""

import argparse
import asyncio
import sys
from pathlib import Path
from typing import Any

from host import policy
from host.bridge.sentinel_client import codec

FIXTURES = codec.ROOT / "shared/fixtures"
TIMEOUT = 3.0
# Fixtures and mutations of them use small ids, so theirs are never mistaken for ours.
MARKER_BASE = 0xF0000000


class Connection:
    def __init__(self, reader: asyncio.StreamReader, writer: asyncio.StreamWriter) -> None:
        self.reader, self.writer = reader, writer
        self.splitter = codec.LineSplitter()
        self.pending: list[dict[str, Any]] = []
        self.marker = MARKER_BASE

    @classmethod
    async def open(cls, host: str, port: int, role: str | None) -> "Connection":
        """Connect and greet, retrying while the previous case's role slot is still held."""
        last: Exception | None = None
        for _ in range(20):
            conn = cls(*await asyncio.open_connection(host, port))
            if role is None:
                return conn
            conn.send(codec.message("CLIENT_HELLO", role=role, client_name="conformance"))
            try:
                reply = await conn.receive()
                if reply and reply["message_type"] == "HELLO_ACK":
                    return conn
            except (ConnectionError, TimeoutError) as exc:
                last = exc
            conn.close()
            await asyncio.sleep(0.05)
        raise ConnectionError(f"no HELLO_ACK for {role}: {last}")

    def send(self, msg: dict[str, Any]) -> None:
        self.writer.write(codec.encode(msg, codec.HOST_TO_QNX))

    async def receive(self) -> dict[str, Any] | None:
        """Next server message, or None once the server closes."""
        while not self.pending:
            try:
                data = await asyncio.wait_for(self.reader.read(4096), TIMEOUT)
            except ConnectionError:
                return None
            if not data:
                return None
            for frame in self.splitter.feed(data):
                if frame is not None:
                    self.pending.append(codec.decode(frame, codec.QNX_TO_HOST))
        return self.pending.pop(0)

    async def errors_until_pong(self) -> tuple[list[str], bool]:
        """(error codes, PONG arrived). No PONG means the server closed the connection."""
        self.marker += 1
        self.send(codec.message("PING", ping_id=self.marker, host_time_ms=0))
        errors = []
        while msg := await self.receive():
            if msg["message_type"] == "PROTOCOL_ERROR":
                errors.append(msg["reason_code"])
            elif msg["message_type"] == "PONG" and msg["ping_id"] == self.marker:
                return errors, True
        return errors, False

    def close(self) -> None:
        self.writer.close()


async def run_case(host: str, port: int, path: Path) -> tuple[bool, str]:
    valid = path.parent.name == "valid_messages"
    parts = path.stem.split("__")
    expected = None if valid else parts[0]
    role = parts[0 if valid else 1].removeprefix("as-")
    conn = await Connection.open(host, port, None if role == "NONE" else role)
    try:
        conn.writer.write(path.read_bytes())
        errors, ponged = await conn.errors_until_pong()
    except TimeoutError:
        return False, f"{path.name}: timed out"
    finally:
        conn.close()
    # Before CLIENT_HELLO the server may close; the PING can then add nothing.
    ok = ponged and not errors if valid else errors[:1] == [expected]
    return ok, f"{path.name}: got {errors}, pong={ponged}"


async def check_rate_limit(host: str, port: int) -> tuple[bool, str]:
    conn = await Connection.open(host, port, "PLANNER")
    try:
        # A few over the 50/s limit, but not enough errors (>10/s) to be disconnected.
        for i in range(1, 57):
            conn.send(codec.message("PING", ping_id=i, host_time_ms=0))
        while msg := await conn.receive():
            if msg.get("reason_code") == "PROTO_RATE_LIMITED":
                return True, "rate limit"
    except TimeoutError:
        pass
    finally:
        conn.close()
    return False, "rate limit: PROTO_RATE_LIMITED never received"


async def run(host: str, port: int) -> list[str]:
    """Return failure descriptions (empty means conformant)."""
    cases = sorted(FIXTURES.glob("*valid_messages/*.json"))
    results = [await run_case(host, port, p) for p in cases]
    results.append(await check_rate_limit(host, port))
    failures = [detail for ok, detail in results if not ok]
    print(f"conformance: {len(results) - len(failures)}/{len(results)} passed")
    return failures


def main() -> None:
    host, port = policy.ingress_address()
    parser = argparse.ArgumentParser(description="ingress conformance runner")
    parser.add_argument("--host", default=host)
    parser.add_argument("--port", type=int, default=port)
    args = parser.parse_args()
    failures = asyncio.run(run(args.host, args.port))
    for failure in failures:
        print("FAIL", failure)
    sys.exit(1 if failures else 0)


if __name__ == "__main__":
    main()
