"""10 m x 6 m world with obstacles (spec 6.8)."""

from host.simulator.obstacle_model import Box, Circle

WIDTH_MM = 10_000
HEIGHT_MM = 6_000


class Environment:
    def __init__(self) -> None:
        self.obstacles: list[Box | Circle] = []
        self.reset()

    def reset(self) -> None:
        # Kept off the centre line so the default route is clear.
        self.obstacles = [Box(3500, 4400, 900, 500), Circle(6500, 1300, 350)]

    def clearance(self, x: float, y: float) -> float:
        """Distance from a point to the nearest wall or obstacle."""
        walls = min(x, y, WIDTH_MM - x, HEIGHT_MM - y)
        return min([walls, *(o.distance(x, y) for o in self.obstacles)])

    def ray(self, x: float, y: float, dx: float, dy: float) -> float:
        """Distance along a unit ray to the first wall or obstacle."""
        hits = []
        if dx:
            hits.append(((WIDTH_MM if dx > 0 else 0) - x) / dx)
        if dy:
            hits.append(((HEIGHT_MM if dy > 0 else 0) - y) / dy)
        hits += [h for o in self.obstacles if (h := o.ray(x, y, dx, dy)) is not None]
        return max(0.0, min(hits))

    def add(self, obstacle: Box | Circle) -> None:
        self.obstacles.append(obstacle)
