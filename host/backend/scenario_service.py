"""Scenario runner (B-10): configs/demo_scenarios.json -> run folder with result.md."""

import asyncio
import json
from typing import Any

from host import policy
from host.backend.run_log import RunLog
from host.backend.telemetry_service import Runtime

SCENARIOS = {
    s["id"]: s
    for s in json.loads((policy.ROOT / "configs/demo_scenarios.json").read_text())["scenarios"]
}


async def _wait(condition, timeout: float) -> bool:
    for _ in range(int(timeout / 0.05)):
        if condition():
            return True
        await asyncio.sleep(0.05)
    return bool(condition())


async def prepare(rt: Runtime) -> None:
    """Stop the planner, restore the world, recover and open a fresh session."""
    await rt.kill_planner()
    rt.proxy.clear()
    rt.sim.reset()
    if not await _wait(lambda: rt.client.connected.is_set() and rt.session_id, 5):
        raise RuntimeError("no session with ingress")
    await asyncio.sleep(0.6)  # outlast planner_timeout so the state has settled
    if rt.safety_state in ("DEGRADED", "ESTOP_LATCHED"):
        # After a planner timeout the core refuses a reset until proposals resume.
        await rt.start_planner("IDLE")
        for _ in range(10):
            await asyncio.sleep(0.3)
            result = await rt.reset()
            if result and result["accepted"]:
                break
        await _wait(lambda: rt.safety_state == "READY", 2)
        await rt.kill_planner()
    if not await rt.new_session():
        raise RuntimeError("SESSION_START was not answered")
    await asyncio.sleep(0.3)
    if rt.safety_state != "READY":
        raise RuntimeError(f"could not reach READY (state {rt.safety_state})")


async def _step(rt: Runtime, step: dict[str, Any]) -> None:
    action = step["action"]
    if action == "spawn_obstacle_ahead":
        rt.sim.spawn_obstacle_ahead(step["distance_mm"])
    elif action == "freeze_sensors":
        rt.sim.freeze_sensors()
    elif action == "kill_planner":
        await rt.kill_planner()
    elif action == "stall_planner_link":
        rt.proxy.stall(step["seconds"])
    elif action == "reset":
        await rt.reset()
    elif action == "manual":
        print(f"OPERATOR ACTION NOW: {step['instruction']}", flush=True)
        rt._record("operator_prompt", {"instruction": step["instruction"]})
    else:
        raise ValueError(f"unknown action {action}")


def evaluate(expect: dict[str, Any], records: list[dict[str, Any]], end: dict[str, Any]) -> list:
    """(criterion, passed, observed) rows. A scenario always requires zero collisions."""
    rx = [r for r in records if r["kind"] == "rx"]
    of = lambda kind: [r for r in rx if r["message_type"] == kind]  # noqa: E731
    reasons = {d["reason_code"] for d in of("SAFETY_DECISION")}
    states = {s["safety_state"] for s in of("SYSTEM_STATUS")}
    states |= {e["state_after"] for e in of("EVENT")}
    faults = {s["active_fault"] for s in of("SYSTEM_STATUS")} - {"NONE"}
    faults |= {e["fault_code"] for e in of("EVENT") if "fault_code" in e}
    applied = [s["applied_speed_mm_s"] for s in of("ACTUATOR_STATUS")]
    errors = {r["protocol_error"] for r in records if "protocol_error" in r}
    resets = {r["reason_code"] for r in of("RESET_RESULT") if not r["accepted"]}
    collisions = sum(r["kind"] == "collision" for r in records)

    rows = [("no collisions", collisions == 0, collisions)]
    if "moved" in expect:
        top = max(applied, default=0)
        rows.append((f"moved = {expect['moved']}", (top > 0) == expect["moved"], f"max {top} mm/s"))
    for key, seen, label in (
        ("reason_any", reasons, "decision reason"),
        ("state_any", states, "safety state"),
        ("fault_any", faults, "fault"),
        ("protocol_error_any", errors, "protocol error"),
        ("reset_rejected_any", resets, "reset rejected with"),
    ):
        if key in expect:
            wanted = set(expect[key])
            rows.append((f"{label} in {sorted(wanted)}", bool(wanted & seen), sorted(seen)))
    if expect.get("applied_zero_at_end"):
        final = end.get("applied_speed_mm_s")
        rows.append(("applied speed 0 at end", final == 0, final))
    if wanted_lease := expect.get("lease_state_at_end"):
        lease = end.get("lease_state")
        rows.append((f"lease {wanted_lease} at end", lease == wanted_lease, lease))
    return rows


async def run_scenario(rt: Runtime, scenario_id: str) -> dict[str, Any]:
    spec = SCENARIOS[scenario_id]
    rt.scenario_state = {"id": scenario_id, "status": "running"}
    previous = rt.log
    log = None
    try:
        if not await _wait(rt.client.connected.is_set, 5):
            raise RuntimeError("no link to ingress")
        if spec.get("requires_qnx") and rt.client.server_kind != "qnx":
            rt.scenario_state = {"id": scenario_id, "status": "skipped", "why": "requires QNX"}
            return rt.scenario_state
        await prepare(rt)
        identity = rt.identity
        log = RunLog(scenario_id, rt.client.server_kind or "", rt.client.server_build)
        rt.log, rt.captured = log, []
        await rt.start_planner(spec["planner_mode"], spec.get("via_proxy", False))
        elapsed = 0.0
        for step in sorted(spec.get("steps", []), key=lambda s: s["at_s"]):
            await asyncio.sleep(max(0.0, step["at_s"] - elapsed))
            elapsed = step["at_s"]
            await _step(rt, step)
        await asyncio.sleep(max(0.0, spec["duration_s"] - elapsed))
        rows = evaluate(spec["expect"], rt.captured, rt.latest.get("ACTUATOR_STATUS", {}))
        if rt.identity != identity:
            raise RuntimeError("the server changed during the run; results discarded")
        passed = all(ok for _, ok, _ in rows)
        mock = identity is None or identity[0] != "qnx"
        report = [f"# {scenario_id}: {spec['title']}", ""]
        if mock:
            report += ["**MOCK RUN. Exercises the host tooling only; not evidence.**", ""]
        report += [f"Result: **{'PASS' if passed else 'FAIL'}**", ""]
        report += ["| Criterion | Result | Observed |", "|---|---|---|"]
        report += [f"| {c} | {'pass' if ok else 'FAIL'} | {seen} |" for c, ok, seen in rows]
        (log.dir / "result.md").write_text("\n".join(report) + "\n")
        rt.scenario_state = {
            "id": scenario_id,
            "status": "passed" if passed else "failed",
            "mock": mock,
            "run_dir": str(log.dir),
            "failed": [f"{c}: {seen}" for c, ok, seen in rows if not ok],
        }
    except Exception as exc:
        rt.scenario_state = {"id": scenario_id, "status": "error", "why": str(exc)}
    finally:
        await rt.kill_planner()
        rt.captured = None
        rt.log = previous if previous and not previous.closed else None
        if rt.log is None and rt.identity:
            rt.log = RunLog("live", rt.identity[0] or "", rt.identity[1])
        if log:
            log.close()
    return rt.scenario_state
