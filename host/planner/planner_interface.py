"""Planner contract (spec 6.9). A planner only proposes; it has no actuator access."""

from dataclasses import dataclass
from typing import Any, Protocol


@dataclass(frozen=True)
class Proposal:
    speed_mm_s: int
    angular_mrad_s: int
    confidence_milli: int
    lease_ms: int


class Planner(Protocol):
    def propose(self, obs: dict[str, Any]) -> Proposal: ...
