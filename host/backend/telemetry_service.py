"""The backend runtime: simulator loop, SIMULATOR link, observation stream, dashboard state."""

import asyncio
import json
import math
import time
from collections import deque
from typing import Any

from host import policy
from host.backend.planner_supervisor import PlannerSupervisor
from host.backend.run_log import RunLog
from host.bridge.protocol_client import ProtocolClient
from host.bridge.sentinel_client import codec
from host.planner.baseline_planner import MODES
from host.simulator import virtual_sensors
from host.simulator.simulation_loop import TICK_S, Simulation
from host.tools.delay_proxy import DelayProxy

GOAL = {"x": 9000, "y": 3000}


class Runtime:
    def __init__(self, server_host: str, server_port: int, obs_port: int = 7701) -> None:
        self.server = (server_host, server_port)
        self.obs_port = obs_port
        self.sim = Simulation()
        self.client = ProtocolClient("SIMULATOR", server_host, server_port, "backend")
        self.proxy = DelayProxy(server_host, server_port)
        self.planner = PlannerSupervisor(self._on_planner_report)
        self.planner_mode = "NORMAL"
        self.planner_confidence: int | None = None  # advisory, as told by the planner
        self.scenario_state: dict[str, Any] = {"id": None, "status": "idle"}
        self.log: RunLog | None = None
        self.captured: list[dict[str, Any]] | None = None  # set while a scenario records
        self.latest: dict[str, dict[str, Any]] = {}
        self.events: deque[dict[str, Any]] = deque(maxlen=100)
        self.core_latency_ns: deque[int] = deque(maxlen=5000)
        self.rtt_ms: deque[float] = deque(maxlen=5000)
        self.expiry_latency_ns: int | None = None
        self.last_rx = 0.0
        self.session_id = 0
        self.last_sequence_id = 0
        self._last_reading: dict[str, Any] | None = None
        self._identity: tuple[str | None, str] | None = None  # which server the data is from
        self._request_id = 0
        self._waiting: dict[tuple[str, int], asyncio.Future[dict[str, Any]]] = {}
        self._observers: set[asyncio.StreamWriter] = set()
        self._tasks: list[asyncio.Task[None]] = []
        self._obs_server: asyncio.Server | None = None

    async def start(self) -> None:
        self._obs_server = await asyncio.start_server(self._observer, "127.0.0.1", self.obs_port)
        self.obs_port = self._obs_server.sockets[0].getsockname()[1]
        await self.proxy.start()
        self.client.start()
        self._tasks = [asyncio.create_task(self._receive()), asyncio.create_task(self._loop())]

    async def close(self) -> None:
        await self.planner.kill()
        for task in self._tasks:
            task.cancel()
        await asyncio.gather(*self._tasks, return_exceptions=True)
        await self.client.close()
        await self.proxy.close()
        for writer in list(self._observers):
            writer.close()
        if self._obs_server:
            self._obs_server.close()
            await self._obs_server.wait_closed()
        if self.log:
            self.log.close()

    # ---- planner control

    async def start_planner(self, mode: str, via_proxy: bool = False) -> None:
        if mode not in MODES:
            raise ValueError(f"unknown mode {mode}")
        self.planner_mode = mode
        self.planner_confidence = None
        host, port = ("127.0.0.1", self.proxy.port) if via_proxy else self.server
        await self.planner.start(f"{host}:{port}", f"127.0.0.1:{self.obs_port}", mode)

    async def kill_planner(self) -> None:
        await self.planner.kill()

    def _on_planner_report(self, report: dict[str, Any]) -> None:
        if "confidence_milli" in report:
            self.planner_confidence = report["confidence_milli"]
        self._record("planner_report", report)

    # ---- requests to ingress

    async def request(self, message_type: str, reply: str, **fields: Any) -> dict[str, Any] | None:
        self._request_id += 1
        key = (reply, self._request_id)
        future: asyncio.Future[dict[str, Any]] = asyncio.get_running_loop().create_future()
        self._waiting[key] = future
        try:
            if not self.client.send(
                codec.message(message_type, request_id=self._request_id, **fields)
            ):
                return None
            return await asyncio.wait_for(future, 2.0)
        except TimeoutError:
            return None
        finally:
            self._waiting.pop(key, None)

    async def reset(self) -> dict[str, Any] | None:
        if not self.session_id:
            return None
        return await self.request("RESET_REQUEST", "RESET_RESULT", session_id=self.session_id)

    async def new_session(self) -> bool:
        return await self.request("SESSION_START", "SESSION_STARTED") is not None

    @property
    def safety_state(self) -> str | None:
        return self.latest.get("SYSTEM_STATUS", {}).get("safety_state")

    # ---- loops

    def _record(self, kind: str, data: dict[str, Any]) -> None:
        if self.log:
            self.log.write(kind, data)
        if self.captured is not None:
            self.captured.append({"kind": kind, **data})

    async def _receive(self) -> None:
        async for msg in self.client.messages():
            kind = msg["message_type"]
            self.last_rx = time.monotonic()
            self.latest[kind] = msg
            if kind == "ACTUATOR_STATUS":
                self.sim.on_actuator_status(
                    msg["applied_speed_mm_s"], msg["applied_angular_mrad_s"], self.last_rx
                )
                if "last_expiry_detect_latency_ns" in msg:
                    self.expiry_latency_ns = msg["last_expiry_detect_latency_ns"]
            elif kind == "SYSTEM_STATUS":
                # A latched core refuses SESSION_START, and RESET_REQUEST needs its session id.
                if not self.session_id and msg["safety_state"] == "ESTOP_LATCHED":
                    self.session_id = msg["session_id"]
            elif kind == "SESSION_STARTED":
                self.session_id, self.last_sequence_id = msg["session_id"], 0
            elif kind == "SAFETY_DECISION":
                self.last_sequence_id = max(self.last_sequence_id, msg["sequence_id"])
                if self.client.server_kind == "qnx":  # the mock measures nothing
                    self.core_latency_ns.append(msg["core_latency_ns"])
            elif kind == "EVENT":
                self.events.append(msg)
            elif kind == "PONG":
                rtt = time.monotonic() * 1000 - msg["host_time_ms"]
                self.rtt_ms.append(rtt)
                self._record("rtt", {"rtt_ms": round(rtt, 3)})
            if key := (kind, msg.get("request_id", -1)):
                if (future := self._waiting.get(key)) and not future.done():
                    future.set_result(msg)
            self._record("rx", msg)

    async def _loop(self) -> None:
        loop = asyncio.get_running_loop()
        deadline = loop.time()
        n = 0
        while True:
            deadline = max(deadline + TICK_S, loop.time())
            await asyncio.sleep(deadline - loop.time())
            n += 1
            now = time.monotonic()
            connected = self.client.connected.is_set()
            if connected:
                self._note_server((self.client.server_kind, self.client.server_build))
            else:
                self.session_id = 0
                self.latest.clear()
                self.events.clear()  # event ids restart with the server
            if self.sim.tick(now):
                self._record("collision", {"x": self.sim.robot.x, "y": self.sim.robot.y})
            reading = self.sim.sensor_reading()
            if connected and not self.session_id and n % 20 == 1:
                self._request_id += 1
                self.client.send(codec.message("SESSION_START", request_id=self._request_id))
            if connected and self.session_id and reading:
                self.client.send(
                    codec.message("SENSOR_UPDATE", session_id=self.session_id, **reading)
                )
            if connected and n % 4 == 0:
                self.client.send(
                    codec.message("PING", ping_id=n, host_time_ms=int(time.monotonic() * 1000))
                )
            # While the sensor is frozen the planner keeps seeing the last reading, so that
            # stale-sensor handling is what gets tested, not the planner timeout.
            self._last_reading = reading or self._last_reading
            self._publish_observation(self._last_reading)

    def _note_server(self, identity: tuple[str | None, str]) -> None:
        """Start a new run folder and drop old samples when the server changes."""
        if identity == self._identity:
            return
        if self._identity is not None:
            if self.log:
                self.log.close()
                self.log = None
            self.core_latency_ns.clear()
            self.rtt_ms.clear()
            self.expiry_latency_ns = None
        self._identity = identity
        if self.log is None:
            self.log = RunLog("live", identity[0] or "", identity[1])

    @property
    def identity(self) -> tuple[str | None, str] | None:
        return self._identity

    # ---- observation stream (read-only, localhost)

    async def _observer(self, reader: asyncio.StreamReader, writer: asyncio.StreamWriter) -> None:
        self._observers.add(writer)
        try:
            while await reader.read(1024):  # input is ignored
                pass
        except ConnectionError:
            pass
        finally:
            self._observers.discard(writer)
            writer.close()

    def _publish_observation(self, reading: dict[str, Any] | None) -> None:
        if not reading:
            return
        robot = self.sim.robot
        obs = {
            "session_id": self.session_id,
            "last_sequence_id": self.last_sequence_id,
            "mode": self.planner_mode,
            "pose": {"x": robot.x, "y": robot.y, "theta_mrad": robot.theta * 1000},
            "goal": GOAL,
            "distance_mm": reading["obstacle_distance_mm"],
            "speed_mm_s": reading["current_speed_mm_s"],
            "applied_speed_mm_s": self.sim.effective_setpoint(time.monotonic())[0],
            "max_speed_mm_s": policy.CORE["max_speed_mm_s"],
        }
        line = (json.dumps(obs) + "\n").encode()
        for writer in list(self._observers):
            if not writer.is_closing() and writer.transport.get_write_buffer_size() < 16384:
                writer.write(line)

    # ---- dashboard

    def snapshot(self) -> dict[str, Any]:
        """Server values are passed through; nothing here is a safety judgement."""
        robot = self.sim.robot
        decision = self.latest.get("SAFETY_DECISION")
        connected = self.client.connected.is_set()
        return {
            "link": {
                "server_kind": self.client.server_kind,
                "server_build": self.client.server_build if connected else "",
                "age_ms": int((time.monotonic() - self.last_rx) * 1000) if connected else None,
            },
            "goal": GOAL,
            "robot": {"x": robot.x, "y": robot.y, "theta": robot.theta, "v": robot.v},
            "obstacles": [o.as_dict() for o in self.sim.env.obstacles],
            "sensor": {
                "origin": virtual_sensors.front(robot),
                "rays": [
                    (robot.theta + a, d)
                    for a, d in zip(
                        virtual_sensors.ANGLES,
                        virtual_sensors.ranges(self.sim.env, robot),
                        strict=True,
                    )
                ],
                "frozen": self.sim.frozen,
                "valid": self.sim.sensor_valid,
                "model_stopping_mm": policy.stopping_distance_mm(round(robot.v)),
            },
            "decision": decision,
            "reason_text": codec.REASONS[decision["reason_code"]]["meaning"] if decision else None,
            "actuator": self.latest.get("ACTUATOR_STATUS"),
            "system": self.latest.get("SYSTEM_STATUS"),
            "events": list(self.events)[-40:],
            "metrics": self.metrics(),
            "planner": {
                "running": self.planner.running,
                "mode": self.planner_mode,
                "confidence_milli": self.planner_confidence,
            },
            "scenario": self.scenario_state,
        }

    def metrics(self) -> dict[str, Any]:
        return {
            "core_latency_ns": summarise(self.core_latency_ns),
            "rtt_ms": summarise(self.rtt_ms),
            "expiry_detect_latency_ns": self.expiry_latency_ns,
            "collisions": self.sim.collisions,
        }


def summarise(samples: Any) -> dict[str, float] | None:
    """Nearest-rank percentiles; None without samples."""
    if not samples:
        return None
    s = sorted(samples)

    def rank(p: float) -> float:
        return s[max(0, math.ceil(p * len(s)) - 1)]

    return {
        "n": len(s),
        "median": rank(0.5),
        "p95": rank(0.95),
        "p99": rank(0.99),
        "max": s[-1],
    }
