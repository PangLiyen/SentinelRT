"""Unicycle model. It follows the guard-APPLIED setpoint and nothing else (spec 6.8)."""

import math
from dataclasses import dataclass

RADIUS_MM = 200
SIM_MAX_ACCEL_MM_S2 = 1000
SIM_BRAKE_DECEL_MM_S2 = 2000  # must be >= policy max_decel_mm_s2 (HT-SIM-02)


@dataclass
class Robot:
    x: float = 1000.0
    y: float = 3000.0
    theta: float = 0.0
    v: float = 0.0
    w: float = 0.0

    def step(self, dt: float, applied_speed_mm_s: int, applied_angular_mrad_s: int) -> None:
        target = float(applied_speed_mm_s)
        rate = SIM_MAX_ACCEL_MM_S2 if target > self.v else SIM_BRAKE_DECEL_MM_S2
        self.v += max(-rate * dt, min(rate * dt, target - self.v))
        self.w = applied_angular_mrad_s / 1000.0
        self.theta = (self.theta + self.w * dt + math.pi) % (2 * math.pi) - math.pi
        self.x += self.v * math.cos(self.theta) * dt
        self.y += self.v * math.sin(self.theta) * dt
