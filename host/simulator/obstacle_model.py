"""Axis-aligned boxes and circles in millimetres (spec 6.8)."""

import math
from dataclasses import dataclass


@dataclass(frozen=True)
class Circle:
    x: float
    y: float
    r: float

    def distance(self, px: float, py: float) -> float:
        return math.hypot(px - self.x, py - self.y) - self.r

    def ray(self, px: float, py: float, dx: float, dy: float) -> float | None:
        ox, oy = px - self.x, py - self.y
        b = ox * dx + oy * dy
        c = ox * ox + oy * oy - self.r * self.r
        if c <= 0:
            return 0.0
        disc = b * b - c
        if disc < 0 or b > 0:
            return None
        return -b - math.sqrt(disc)

    def as_dict(self) -> dict[str, float | str]:
        return {"type": "circle", "x": self.x, "y": self.y, "r": self.r}


@dataclass(frozen=True)
class Box:
    x: float
    y: float
    w: float
    h: float

    def distance(self, px: float, py: float) -> float:
        dx = max(self.x - px, 0.0, px - (self.x + self.w))
        dy = max(self.y - py, 0.0, py - (self.y + self.h))
        return math.hypot(dx, dy)

    def ray(self, px: float, py: float, dx: float, dy: float) -> float | None:
        near, far = -math.inf, math.inf
        for p, d, lo, hi in ((px, dx, self.x, self.x + self.w), (py, dy, self.y, self.y + self.h)):
            if abs(d) < 1e-12:
                if not lo <= p <= hi:
                    return None
                continue
            a, b = sorted(((lo - p) / d, (hi - p) / d))
            near, far = max(near, a), min(far, b)
        if near > far or far < 0:
            return None
        return max(near, 0.0)

    def as_dict(self) -> dict[str, float | str]:
        return {"type": "box", "x": self.x, "y": self.y, "w": self.w, "h": self.h}
