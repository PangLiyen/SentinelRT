"""MOCK ingress (spec 6.7.2). NOT QNX, NOT the safety policy, NEVER evidence.

It identifies itself as server="mock". Its rules are deliberately crude, just enough
to drive the host stack. It reports no service health and no core latency, because
there are no services and nothing to measure.

    python -m host.tools.mock_ingress [--port 7700]
"""

import argparse
import asyncio
import time
from typing import Any

from host import policy
from host.bridge.sentinel_client import codec

C = policy.CORE
CRITICAL = {"F_IMMINENT_COLLISION"}
HELLO_TIMEOUT_S = 2.0  # proposed in protocol.md: idle sockets must not hold the three slots


class Client:
    def __init__(self, writer: asyncio.StreamWriter) -> None:
        self.writer = writer
        self.role: str | None = None
        self.frames: list[float] = []
        self.errors: list[float] = []

    def send(self, msg: dict[str, Any]) -> None:
        if self.writer.is_closing():
            return
        if self.writer.transport.get_write_buffer_size() > 16384:
            self.writer.close()
            return
        self.writer.write(codec.encode(msg, codec.QNX_TO_HOST))


class MockIngress:
    def __init__(self) -> None:
        self.clients: set[Client] = set()
        self.state, self.fault = "READY", "NONE"
        self.session_id = 0
        self.last_seq = 0
        self.sensor: dict[str, Any] | None = None
        self.sensor_at = 0.0
        self.applied = (0, 0)
        self.expiry = 0.0
        self.lease_state = "NONE"
        self.auth_id = 0
        self.proposal_at = 0.0
        self.expiries = 0
        self.status_seq = 0
        self.event_id = 0
        self._server: asyncio.Server | None = None
        self._ticker: asyncio.Task[None] | None = None

    async def start(self, host: str = "127.0.0.1", port: int = 7700) -> int:
        self._server = await asyncio.start_server(self._handle, host, port)
        self._ticker = asyncio.create_task(self._tick())
        return self._server.sockets[0].getsockname()[1]

    async def close(self) -> None:
        assert self._server and self._ticker
        self._ticker.cancel()
        self._server.close()
        for client in list(self.clients):
            client.writer.close()
        await self._server.wait_closed()

    # ---- connection handling

    def broadcast(self, msg: dict[str, Any], roles: tuple[str, ...] | None = None) -> None:
        for client in list(self.clients):
            if client.role and (roles is None or client.role in roles):
                client.send(msg)

    def _error(self, client: Client, code: str, detail: str = "") -> None:
        now = time.monotonic()
        client.errors = [t for t in client.errors if now - t < 1.0] + [now]
        client.send(
            codec.message(
                "PROTOCOL_ERROR",
                reason_code=code,
                reason_num=codec.REASONS[code]["num"],
                detail=detail[:64],
            )
        )
        if len(client.errors) > 10:
            client.writer.close()

    async def _handle(self, reader: asyncio.StreamReader, writer: asyncio.StreamWriter) -> None:
        client = Client(writer)
        if len(self.clients) >= 3:
            writer.close()
            return
        self.clients.add(client)
        splitter = codec.LineSplitter()
        deadline = asyncio.get_running_loop().call_later(
            HELLO_TIMEOUT_S, lambda: client.role or writer.close()
        )
        try:
            while not writer.is_closing() and (data := await reader.read(4096)):
                for frame in splitter.feed(data):
                    if writer.is_closing():
                        break
                    self._frame(client, frame)
        except ConnectionError:
            pass
        finally:
            deadline.cancel()
            self.clients.discard(client)
            writer.close()

    def _frame(self, client: Client, frame: bytes | None) -> None:
        now = time.monotonic()
        if client.role in ("PLANNER", "SIMULATOR"):
            limit = 50 if client.role == "PLANNER" else 100
            client.frames = [t for t in client.frames if now - t < 1.0]
            if len(client.frames) >= limit:
                self._error(client, "PROTO_RATE_LIMITED")
                return
            client.frames.append(now)
        try:
            if frame is None:
                raise codec.ProtocolError("PROTO_FRAME_TOO_LARGE")
            msg = codec.decode(frame, codec.HOST_TO_QNX)
        except codec.ProtocolError as exc:
            self._error(client, exc.code, exc.detail)
            return
        kind = msg["message_type"]
        if client.role is None:
            taken = {c.role for c in self.clients}
            if kind != "CLIENT_HELLO" or msg["role"] in taken:
                self._error(client, "PROTO_ROLE_VIOLATION")
                client.writer.close()
                return
            client.role = msg["role"]
            client.send(
                codec.message(
                    "HELLO_ACK",
                    server="mock",
                    server_build="mock-NOT-QNX",
                    accepted_role=client.role,
                )
            )
        elif kind == "CLIENT_HELLO" or not codec.role_allowed(kind, client.role):
            self._error(client, "PROTO_ROLE_VIOLATION")
        else:
            getattr(self, "_on_" + kind.lower())(client, msg)

    # ---- crude behaviour

    def _on_ping(self, client: Client, msg: dict[str, Any]) -> None:
        client.send(
            codec.message(
                "PONG",
                ping_id=msg["ping_id"],
                host_time_ms=msg["host_time_ms"],
                qnx_rx_mono_ns=time.monotonic_ns(),
            )
        )

    def _on_session_start(self, client: Client, msg: dict[str, Any]) -> None:
        if self.state not in ("READY", "DEGRADED"):
            return
        self.session_id += 1
        self.last_seq = 0
        self.sensor = None
        self._stop("NONE")
        self._state("READY", "NONE")
        self.broadcast(
            codec.message(
                "SESSION_STARTED",
                request_id=msg["request_id"],
                session_id=self.session_id,
                safety_state=self.state,
            )
        )
        self._event("SESSION_STARTED", "INFO")

    def _on_sensor_update(self, client: Client, msg: dict[str, Any]) -> None:
        if msg["session_id"] != self.session_id:
            return
        self.sensor, self.sensor_at = msg, time.monotonic()
        if not msg["sensor_valid"]:
            if self.state in ("READY", "ACTIVE"):
                self._fail("F_SENSOR_INVALID")
        elif self.applied[0] > 0 and msg["obstacle_distance_mm"] < C["hard_min_clearance_mm"]:
            self._fail("F_IMMINENT_COLLISION")

    def _sensor_problem(self) -> str | None:
        if self.sensor is None:
            return "SENSOR_MISSING"
        if not self.sensor["sensor_valid"]:
            return "SENSOR_INVALID"
        if (time.monotonic() - self.sensor_at) * 1000 > C["max_sensor_age_ms"]:
            return "SENSOR_STALE"
        return None

    def _judge(self, msg: dict[str, Any]) -> str:
        v, w = msg["requested_speed_mm_s"], msg["requested_angular_mrad_s"]
        if msg["session_id"] != self.session_id or not self.session_id:
            return "SESSION_INVALID"
        if msg["sequence_id"] <= self.last_seq:
            return "SEQ_DUPLICATE" if msg["sequence_id"] == self.last_seq else "SEQ_OUT_OF_ORDER"
        self.last_seq = msg["sequence_id"]
        if problem := self._sensor_problem():
            return problem
        if self.state == "ESTOP_LATCHED":
            return "ESTOP_LATCHED"
        if self.state not in ("READY", "ACTIVE"):
            return "STATE_NO_MOTION"
        if v < 0:
            return "REVERSE_NOT_SUPPORTED"
        if v > C["max_speed_mm_s"]:
            return "SPEED_LIMIT"
        if abs(w) > C["max_angular_mrad_s"]:
            return "ANGULAR_LIMIT"
        if v > 0:
            assert self.sensor
            clearance = self.sensor["obstacle_distance_mm"]
            if clearance < C["hard_min_clearance_mm"]:
                return "OBSTACLE_TOO_CLOSE"
            current = self.sensor["current_speed_mm_s"]
            if clearance < policy.stopping_distance_mm(max(v, current)):
                return "INSUFFICIENT_STOPPING_DISTANCE"
        return "OK"

    def _on_ai_proposal(self, client: Client, msg: dict[str, Any]) -> None:
        self.proposal_at = time.monotonic()
        reason = self._judge(msg)
        approved = reason == "OK"
        v = msg["requested_speed_mm_s"] if approved else 0
        w = msg["requested_angular_mrad_s"] if approved else 0
        lease = min(msg["requested_lease_ms"], C["max_authorization_lease_ms"]) if approved else 0
        if approved:
            self.auth_id += 1
            self.applied, self.lease_state = (v, w), "ACTIVE"
            self.expiry = time.monotonic() + lease / 1000
            if v or w:
                self._state("ACTIVE", "NONE")
        decision = codec.message(
            "SAFETY_DECISION",
            session_id=msg["session_id"],
            sequence_id=msg["sequence_id"],
            decision="APPROVE" if approved else "REJECT",
            reason_code=reason,
            reason_num=codec.REASONS[reason]["num"],
            safety_state=self.state,
            requested_speed_mm_s=msg["requested_speed_mm_s"],
            requested_angular_mrad_s=msg["requested_angular_mrad_s"],
            approved_speed_mm_s=v,
            approved_angular_mrad_s=w,
            authorization_id=self.auth_id if approved else 0,
            lease_ms=lease,
            core_latency_ns=0,
        )
        self.broadcast(decision)

    def _on_reset_request(self, client: Client, msg: dict[str, Any]) -> None:
        if self.state not in ("DEGRADED", "ESTOP_LATCHED"):
            reason = "RESET_NOT_ALLOWED_IN_STATE"
        elif msg["session_id"] != self.session_id:
            reason = "SESSION_INVALID"
        elif (problem := self._sensor_problem()) == "SENSOR_INVALID":
            reason = "RESET_FAULT_PRESENT"
        elif problem:
            reason = "RESET_SENSOR_NOT_FRESH"
        elif (
            self.fault == "F_PLANNER_TIMEOUT"
            and (time.monotonic() - self.proposal_at) * 1000 > C["planner_timeout_ms"]
        ):
            reason = "RESET_FAULT_PRESENT"
        elif self.applied != (0, 0):
            reason = "RESET_ACTUATOR_NOT_ZERO"
        else:
            reason = "OK"
            self.last_seq = 0
            self._state("READY", "NONE")
        result = codec.message(
            "RESET_RESULT",
            request_id=msg["request_id"],
            accepted=reason == "OK",
            reason_code=reason,
            reason_num=codec.REASONS[reason]["num"],
            safety_state=self.state,
        )
        self.broadcast(result)
        self._event("RESET_RESULT", "INFO", reason)

    def _stop(self, lease_state: str) -> None:
        self.applied, self.lease_state, self.expiry = (0, 0), lease_state, 0.0

    def _fail(self, fault: str) -> None:
        self._stop("REVOKED")
        critical = fault in CRITICAL
        self._event("FAULT_RAISED", "CRITICAL" if critical else "DEGRADED", fault=fault)
        self._state("ESTOP_LATCHED" if critical else "DEGRADED", fault)

    def _state(self, new: str, fault: str) -> None:
        old, self.state, self.fault = self.state, new, fault
        if old != new:
            self._event("STATE_CHANGE", "INFO", before=old)

    def _event(
        self,
        event_type: str,
        severity: str,
        reason: str = "OK",
        before: str | None = None,
        fault: str | None = None,
    ) -> None:
        self.event_id += 1
        extra = {"fault_code": fault} if fault else {}
        v, w = self.applied
        self.broadcast(
            codec.message(
                "EVENT",
                event_id=self.event_id,
                event_type=event_type,
                source="guard" if event_type == "LEASE_EXPIRED" else "core",
                severity=severity,
                reason_code=reason,
                reason_num=codec.REASONS[reason]["num"],
                state_before=before or self.state,
                state_after=self.state,
                session_id=self.session_id,
                sequence_id=self.last_seq,
                requested_speed_mm_s=0,
                requested_angular_mrad_s=0,
                approved_speed_mm_s=v,
                approved_angular_mrad_s=w,
                applied_speed_mm_s=v,
                applied_angular_mrad_s=w,
                authorization_id=self.auth_id,
                mono_ns=time.monotonic_ns(),
                **extra,
            )
        )

    async def _tick(self) -> None:
        n = 0
        while True:
            await asyncio.sleep(0.01)
            n += 1
            now = time.monotonic()
            if self.lease_state == "ACTIVE" and now >= self.expiry:
                self._stop("EXPIRED")
                self.expiries += 1
                self._event("LEASE_EXPIRED", "WARNING")
            if self.state in ("READY", "ACTIVE") and self.sensor:
                if self._sensor_problem() == "SENSOR_STALE":
                    self._fail("F_SENSOR_STALE")
            if self.state == "ACTIVE":
                silent_ms = (now - self.proposal_at) * 1000
                if silent_ms > C["planner_timeout_ms"]:
                    self._fail("F_PLANNER_TIMEOUT")
                elif self.applied == (0, 0) and silent_ms < C["max_proposal_age_ms"]:
                    self._state("READY", "NONE")
            if n % 5 == 0:
                self.status_seq += 1
                remaining = int(max(0.0, self.expiry - now) * 1000) if self.expiry else 0
                self.broadcast(
                    codec.message(
                        "ACTUATOR_STATUS",
                        status_seq=self.status_seq,
                        guard_state="OK",
                        lease_state=self.lease_state,
                        authorization_id=self.auth_id,
                        applied_speed_mm_s=self.applied[0],
                        applied_angular_mrad_s=self.applied[1],
                        lease_remaining_ms=remaining,
                        expiries_total=self.expiries,
                        auth_rejects_total=0,
                    )
                )
            if n % 20 == 0:
                self.broadcast(
                    codec.message(
                        "SYSTEM_STATUS",
                        safety_state=self.state,
                        active_fault=self.fault,
                        session_id=self.session_id,
                        services={},
                        events_dropped=0,
                    )
                )


async def _serve(host: str, port: int) -> None:
    mock = MockIngress()
    await mock.start(host, port)
    print(f"MOCK ingress (not QNX) listening on {host}:{port}", flush=True)
    await asyncio.Event().wait()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description="MOCK ingress, not QNX")
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=7700)
    args = parser.parse_args()
    try:
        asyncio.run(_serve(args.host, args.port))
    except KeyboardInterrupt:
        pass
