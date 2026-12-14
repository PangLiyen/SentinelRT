"""Planner process (spec 6.9): observations in, proposals to ingress on its own connection.

Separate from the backend so it can be killed (FI-04).
"""

import argparse
import asyncio
import json
from typing import Any

from host.bridge.protocol_client import ProtocolClient
from host.bridge.sentinel_client import codec
from host.planner.baseline_planner import MODES, planner_for

INVALID_FIXTURES = [
    "PROTO_BAD_JSON__as-PLANNER__nan.json",
    "PROTO_BAD_TYPE__as-PLANNER__huge_exponent.json",
    "PROTO_BAD_TYPE__as-PLANNER__float.json",
    "PROTO_BAD_TYPE__as-PLANNER__string_nan.json",
    "PROTO_UNKNOWN_FIELD__as-PLANNER__override.json",
]


class FrameMaker:
    """Turns observations into the frames each mode sends."""

    def __init__(self) -> None:
        self.session_id = 0
        self.sequence = 0
        self.ticks = 0
        self.confidence: int | None = None

    def frames(self, mode: str, obs: dict[str, Any]) -> list[bytes]:
        self.ticks += 1
        if mode == "SILENT" or not obs["session_id"]:
            return []
        if mode == "INVALID":
            if self.ticks % 4:  # 5 frames/s: stays under the 10 errors/s disconnect
                return []
            name = INVALID_FIXTURES[(self.ticks // 4) % len(INVALID_FIXTURES)]
            return [(codec.ROOT / "shared/fixtures/invalid_messages" / name).read_bytes()]
        if obs["session_id"] != self.session_id:
            self.session_id, self.sequence = obs["session_id"], 0
        self.sequence = max(self.sequence, obs["last_sequence_id"]) + 1
        p = planner_for(mode).propose(obs)
        self.confidence = p.confidence_milli
        speed = p.speed_mm_s
        if mode == "OVERSPEED":
            speed = obs["max_speed_mm_s"] + 500
        frame = codec.encode(
            codec.message(
                "AI_PROPOSAL",
                session_id=self.session_id,
                sequence_id=self.sequence,
                requested_speed_mm_s=speed,
                requested_angular_mrad_s=p.angular_mrad_s,
                confidence_milli=p.confidence_milli,
                requested_lease_ms=p.lease_ms,
            ),
            codec.HOST_TO_QNX,
        )
        return [frame, frame] if mode == "REPLAY" else [frame]


def report(**fields: Any) -> None:
    """One JSON line to the backend supervisor."""
    print(json.dumps(fields), flush=True)


async def drain(client: ProtocolClient) -> None:
    async for msg in client.messages():
        if msg["message_type"] == "PROTOCOL_ERROR":
            report(protocol_error=msg["reason_code"])


async def run(server: tuple[str, int], obs_addr: tuple[str, int], mode: str) -> None:
    client = ProtocolClient("PLANNER", *server, name="planner")
    client.start()
    errors = asyncio.create_task(drain(client))
    maker = FrameMaker()
    reader, _ = await asyncio.open_connection(*obs_addr)
    shown = None
    try:
        while line := await reader.readline():
            obs = json.loads(line)
            for frame in maker.frames(obs.get("mode") or mode, obs):
                client.send_raw(frame)
            if maker.confidence != shown:
                shown = maker.confidence
                report(confidence_milli=shown)
    finally:
        errors.cancel()
        await client.close()


def address(text: str) -> tuple[str, int]:
    host, _, port = text.rpartition(":")
    return host, int(port)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description="SentinelRT planner")
    parser.add_argument("--server", type=address, default=("127.0.0.1", 7700))
    parser.add_argument("--obs", type=address, default=("127.0.0.1", 7701))
    parser.add_argument("--mode", choices=MODES, default="NORMAL")
    args = parser.parse_args()
    try:
        asyncio.run(run(args.server, args.obs, args.mode))
    except KeyboardInterrupt:
        pass
