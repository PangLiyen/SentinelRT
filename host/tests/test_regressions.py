"""Regressions found in review: each of these could have produced a false pass."""

import asyncio

from host.backend import run_log, scenario_service, telemetry_service
from host.backend.planner_supervisor import PlannerSupervisor
from host.bridge.sentinel_client import codec
from host.tools import conformance, fuzz_client, run_scenarios
from host.tools.mock_ingress import MockIngress


class ClosesOnProposal(MockIngress):
    def _on_ai_proposal(self, client, msg) -> None:
        client.writer.close()


class BlindToStaleSensors(MockIngress):
    def _sensor_problem(self):
        problem = super()._sensor_problem()
        return None if problem == "SENSOR_STALE" else problem


async def test_conformance_fails_when_a_valid_frame_drops_the_connection() -> None:
    mock = ClosesOnProposal()
    port = await mock.start(port=0)
    path = conformance.FIXTURES / "valid_messages/as-PLANNER__proposal.json"
    ok, detail = await conformance.run_case("127.0.0.1", port, path)
    await mock.close()
    assert not ok, detail


async def test_fuzz_run_still_reports_when_the_target_dies() -> None:
    mock = MockIngress()
    port = await mock.start(port=0)
    run = asyncio.create_task(fuzz_client.fuzz("127.0.0.1", port, duration=8, seed=1))
    await asyncio.sleep(4)
    await mock.close()
    fuzzer = await run
    assert fuzzer.findings and "FAIL" in fuzzer.report(8, 1)


async def test_stale_sensor_scenario_fails_against_a_server_blind_to_it(
    tmp_path, monkeypatch
) -> None:
    make = lambda *a: run_log.RunLog(*a, root=tmp_path)  # noqa: E731
    monkeypatch.setattr(scenario_service, "RunLog", make)
    monkeypatch.setattr(telemetry_service, "RunLog", make)
    mock = BlindToStaleSensors()
    rt = telemetry_service.Runtime("127.0.0.1", await mock.start(port=0), obs_port=0)
    await rt.start()
    try:
        out = await scenario_service.run_scenario(rt, "FI-03")
    finally:
        await rt.close()
        await mock.close()
    assert out["status"] == "failed", out


def test_a_new_server_gets_a_new_run_folder_and_no_old_samples(tmp_path, monkeypatch) -> None:
    make = lambda *a: run_log.RunLog(*a, root=tmp_path)  # noqa: E731
    monkeypatch.setattr(telemetry_service, "RunLog", make)
    rt = telemetry_service.Runtime("127.0.0.1", 1)
    rt._note_server(("qnx", "a"))
    first = rt.log
    rt.rtt_ms.append(1.0)
    rt._note_server(("mock", "b"))
    assert first.closed and rt.log is not first
    assert rt.log.dir.name.endswith("-MOCK") and not rt.rtt_ms
    rt.log.close()


async def test_overlapping_planner_starts_leave_one_tracked_process(monkeypatch) -> None:
    spawned = []
    real = asyncio.create_subprocess_exec

    async def record(*args, **kwargs):
        spawned.append(await real(*args, **kwargs))
        return spawned[-1]

    monkeypatch.setattr(asyncio, "create_subprocess_exec", record)
    supervisor = PlannerSupervisor(lambda report: None)
    args = ("127.0.0.1:1", "127.0.0.1:1", "SILENT")
    await asyncio.gather(supervisor.start(*args), supervisor.start(*args))
    await supervisor.kill()
    assert len(spawned) == 2 and all(p.returncode is not None for p in spawned)


def test_default_run_leaves_out_scenarios_that_kill_the_core() -> None:
    assert {"S5", "FI-05"}.isdisjoint(run_scenarios.default_ids())


async def test_a_pong_from_an_earlier_frame_is_not_taken_as_the_marker() -> None:
    mock = MockIngress()
    port = await mock.start(port=0)
    conn = await conformance.Connection.open("127.0.0.1", port, "PLANNER")
    conn.send(codec.message("PING", ping_id=3, host_time_ms=1))  # as a mutated frame might
    await conn.errors_until_pong()
    conn.writer.write(b"not json\n")
    errors, ponged = await conn.errors_until_pong()
    conn.close()
    await mock.close()
    assert (errors, ponged) == (["PROTO_BAD_JSON"], True)
