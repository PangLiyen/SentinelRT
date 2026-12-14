"""Backend, planner subprocess and MOCK ingress together. Exercises tooling, not safety."""

from host.backend import run_log, scenario_service
from host.backend.telemetry_service import Runtime, summarise
from host.tools.mock_ingress import MockIngress


async def test_stalled_link_scenario_does_not_leak_into_the_next(tmp_path, monkeypatch) -> None:
    monkeypatch.setattr(
        scenario_service,
        "RunLog",
        lambda *a: run_log.RunLog(*a, root=tmp_path),
    )
    monkeypatch.setattr(run_log, "RUNS", tmp_path)
    mock = MockIngress()
    rt = Runtime("127.0.0.1", await mock.start(port=0), obs_port=0)
    rt.log = run_log.RunLog("live", "mock", "t", root=tmp_path)
    await rt.start()
    try:
        for scenario_id in ("FI-08", "S1"):
            out = await scenario_service.run_scenario(rt, scenario_id)
            assert out["status"] == "passed", out
            assert out["run_dir"].endswith("-MOCK")
        skipped = await scenario_service.run_scenario(rt, "FI-05")
        assert skipped["status"] == "skipped"
    finally:
        await rt.close()
        await mock.close()


def test_nearest_rank_percentiles() -> None:
    assert summarise([]) is None
    stats = summarise(range(1, 101))
    assert (stats["median"], stats["p95"], stats["p99"], stats["max"]) == (50, 95, 99, 100)
