"""Demo policy values shared by the host tools. SIMULATION ONLY, never safety authority."""

import json
import os
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
POLICY = json.loads((ROOT / "configs/safety_policy.example.json").read_text())
CORE = POLICY["core"]


def stopping_distance_mm(speed_mm_s: int) -> int:
    """Spec 6.3.2 arithmetic, used by the mock, the baseline planner and the dashboard arc."""
    v, a = abs(speed_mm_s), CORE["max_decel_mm_s2"]
    brake = (v * v + 2 * a - 1) // (2 * a)
    react = (v * CORE["reaction_budget_ms"] + 999) // 1000
    return brake + react + CORE["stopping_margin_mm"]


def ingress_address() -> tuple[str, int]:
    """SENTINEL_HOST / SENTINEL_PORT, else configs/local.env, else the local mock."""
    env: dict[str, str] = {}
    local = ROOT / "configs/local.env"
    if local.exists():
        for line in local.read_text().splitlines():
            key, sep, value = line.partition("=")
            if sep and not key.startswith("#"):
                env[key.strip()] = value.strip()
    host = os.environ.get("SENTINEL_HOST") or env.get("QNX_TARGET_IP") or "127.0.0.1"
    port = os.environ.get("SENTINEL_PORT") or env.get("QNX_INGRESS_PORT") or "7700"
    return host, int(port)
