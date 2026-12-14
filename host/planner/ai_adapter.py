"""Optional AI planner slot (B-16). Advisory only: it has the same authority as any planner.

No model ships with the repo. Pass `model`, an async callable from observation to Proposal.
Anything late, failing or malformed becomes a stop proposal.
"""

import asyncio
from collections.abc import Awaitable, Callable
from typing import Any

from host.planner.planner_interface import Proposal

TIMEOUT_S = 0.1
STOP = Proposal(speed_mm_s=0, angular_mrad_s=0, confidence_milli=0, lease_ms=150)

Model = Callable[[dict[str, Any]], Awaitable[Proposal]]


class AiAdapter:
    def __init__(self, model: Model | None = None) -> None:
        self.model = model

    async def propose(self, obs: dict[str, Any]) -> Proposal:
        if self.model is None:
            return STOP
        try:
            out = await asyncio.wait_for(self.model(obs), TIMEOUT_S)
            values = (out.speed_mm_s, out.angular_mrad_s, out.confidence_milli, out.lease_ms)
            if not all(type(v) is int for v in values):
                return STOP
            if not (-5000 <= values[0] <= 5000 and -10000 <= values[1] <= 10000):
                return STOP
            if not (0 <= values[2] <= 1000 and 1 <= values[3] <= 5000):
                return STOP
            return out
        except Exception:  # a broken model must never take the planner down
            return STOP
