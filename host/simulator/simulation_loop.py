"""20 Hz world step driven by ACTUATOR_STATUS (spec 6.8).

This module never sees planner proposals: the only input is applied output.
"""

import math

from host.simulator import virtual_sensors
from host.simulator.environment import Environment
from host.simulator.obstacle_model import Circle
from host.simulator.robot_model import RADIUS_MM, Robot

TICK_S = 0.05
SUBSTEP_S = 0.005
STATUS_TIMEOUT_S = 0.2
CONTACT_HYSTERESIS_MM = 10  # creeping back into the same contact is not a new collision


class Simulation:
    def __init__(self) -> None:
        self.env = Environment()
        self.reset()

    def reset(self) -> None:
        self.env.reset()
        self.robot = Robot()
        self.applied = (0, 0)
        self.applied_at = -math.inf
        self.collisions = 0
        self.touching = False
        self.frozen = False
        self.sensor_valid = True
        self.sensor_seq = getattr(self, "sensor_seq", 0)

    def on_actuator_status(self, speed_mm_s: int, angular_mrad_s: int, now: float) -> None:
        self.applied, self.applied_at = (speed_mm_s, angular_mrad_s), now

    def effective_setpoint(self, now: float) -> tuple[int, int]:
        """Zero when status is missing or old: a silent guard must not keep us moving."""
        return self.applied if now - self.applied_at <= STATUS_TIMEOUT_S else (0, 0)

    def tick(self, now: float) -> bool:
        """Advance one tick. Returns True when a new collision starts."""
        speed, angular = self.effective_setpoint(now)
        hit = False
        for _ in range(round(TICK_S / SUBSTEP_S)):
            before = (self.robot.x, self.robot.y)
            self.robot.step(SUBSTEP_S, speed, angular)
            clearance = self.env.clearance(self.robot.x, self.robot.y)
            if clearance < RADIUS_MM:
                self.robot.x, self.robot.y = before
                self.robot.v = 0.0
                hit = hit or not self.touching
                self.touching = True
            elif clearance > RADIUS_MM + CONTACT_HYSTERESIS_MM:
                self.touching = False
        self.collisions += hit
        return hit

    def sensor_reading(self) -> dict[str, int | bool] | None:
        """Fields for SENSOR_UPDATE, or None while the sensor is frozen."""
        if self.frozen:
            return None
        self.sensor_seq += 1
        return {
            "sensor_sequence_id": self.sensor_seq,
            "obstacle_distance_mm": virtual_sensors.distance_mm(self.env, self.robot),
            "current_speed_mm_s": round(self.robot.v),
            "current_angular_mrad_s": round(self.robot.w * 1000),
            "sensor_valid": self.sensor_valid,
        }

    # scenario hooks

    def spawn_obstacle_ahead(self, distance_mm: int, radius: int = 200) -> None:
        fx, fy = virtual_sensors.front(self.robot)
        reach = distance_mm + radius
        self.env.add(
            Circle(
                fx + reach * math.cos(self.robot.theta),
                fy + reach * math.sin(self.robot.theta),
                radius,
            )
        )

    def freeze_sensors(self) -> None:
        self.frozen = True

    def set_sensor_invalid(self) -> None:
        self.sensor_valid = False
