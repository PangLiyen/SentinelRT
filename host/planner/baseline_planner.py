"""Well-behaved goal seeker plus the fault modes of spec 6.9."""

import math
from typing import Any

from host import policy
from host.planner.planner_interface import Planner, Proposal

CRUISE_MM_S = 600
AGGRESSIVE_MM_S = 1000
# Per proposal at 20 Hz. Three quarters of what max_accel allows in 50 ms, so that timing
# jitter does not turn a normal ramp into ACCEL_LIMIT.
RAMP_STEP_MM_S = policy.CORE["max_accel_mm_s2"] * 3 // 80
LEASE_MS = 150
MODES = (
    "NORMAL",
    "AGGRESSIVE",
    "OVERSPEED",
    "REPLAY",
    "INVALID",
    "SILENT",
    "HIGH_CONF_UNSAFE",
    "IDLE",
)


def steer(obs: dict[str, Any]) -> tuple[int, float]:
    """Turn rate towards the goal (mrad/s) and distance to it (mm)."""
    dx, dy = obs["goal"]["x"] - obs["pose"]["x"], obs["goal"]["y"] - obs["pose"]["y"]
    error = math.atan2(dy, dx) - obs["pose"]["theta_mrad"] / 1000
    error = (error + math.pi) % (2 * math.pi) - math.pi
    return int(max(-800, min(800, error * 1500))), math.hypot(dx, dy)


def ramp(target: int, obs: dict[str, Any]) -> int:
    return min(target, obs["applied_speed_mm_s"] + RAMP_STEP_MM_S)


class BaselinePlanner:
    def propose(self, obs: dict[str, Any]) -> Proposal:
        angular, remaining = steer(obs)
        target = 0
        if remaining > 300 and abs(angular) < 700:
            target = CRUISE_MM_S
            while target and policy.stopping_distance_mm(target) + 150 > obs["distance_mm"]:
                target -= 25
        if remaining <= 300:
            angular = 0
        return Proposal(ramp(target, obs), angular, 900, LEASE_MS)


class AggressivePlanner:
    """Ignores obstacles. It still ramps, so that the stopping-distance rule is what rejects it
    rather than the acceleration limit."""

    def __init__(self, confidence_milli: int = 900) -> None:
        self.confidence = confidence_milli

    def propose(self, obs: dict[str, Any]) -> Proposal:
        angular, _ = steer(obs)
        return Proposal(ramp(AGGRESSIVE_MM_S, obs), angular, self.confidence, LEASE_MS)


class IdlePlanner:
    """Proposes standing still: shows the planner is back without asking to move."""

    def propose(self, obs: dict[str, Any]) -> Proposal:
        return Proposal(0, 0, 900, LEASE_MS)


def planner_for(mode: str) -> Planner:
    if mode == "IDLE":
        return IdlePlanner()
    if mode == "AGGRESSIVE":
        return AggressivePlanner()
    if mode == "HIGH_CONF_UNSAFE":
        return AggressivePlanner(999)
    return BaselinePlanner()
