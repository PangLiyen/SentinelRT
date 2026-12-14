"""Forward range sensor: 7 rays over +/-15 degrees from the robot front (spec 6.8)."""

import math
import random

from host.simulator.environment import Environment
from host.simulator.robot_model import RADIUS_MM, Robot

MAX_RANGE_MM = 20_000
ANGLES = [math.radians(a) for a in range(-15, 16, 5)]


def front(robot: Robot) -> tuple[float, float]:
    return (
        robot.x + RADIUS_MM * math.cos(robot.theta),
        robot.y + RADIUS_MM * math.sin(robot.theta),
    )


def ranges(env: Environment, robot: Robot) -> list[float]:
    fx, fy = front(robot)
    return [env.ray(fx, fy, math.cos(robot.theta + a), math.sin(robot.theta + a)) for a in ANGLES]


def distance_mm(env: Environment, robot: Robot, noise_mm: float = 0.0) -> int:
    nearest = min(ranges(env, robot))
    if noise_mm:
        nearest += random.gauss(0.0, noise_mm)
    return int(max(0.0, min(MAX_RANGE_MM, nearest)))
