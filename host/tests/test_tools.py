"""Fuzz client and metrics report against the MOCK."""

import subprocess
import sys

from host import policy
from host.backend.run_log import RunLog
from host.tools import fuzz_client
from host.tools.mock_ingress import MockIngress


async def test_short_fuzz_run_is_clean_and_labelled() -> None:
    mock = MockIngress()
    port = await mock.start(port=0)
    fuzzer = await fuzz_client.fuzz("127.0.0.1", port, duration=2, seed=1)
    await mock.close()
    assert fuzzer.findings == [] and fuzzer.observations == []
    assert fuzzer.sent > 50
    assert "Not evidence" in fuzzer.report(2, 1)


def _collect(*args: str) -> subprocess.CompletedProcess[str]:
    script = policy.ROOT / "scripts/collect_metrics.py"
    return subprocess.run([sys.executable, str(script), *args], capture_output=True, text=True)


def test_metrics_report_marks_mock_and_keeps_it_out_of_benchmarks(tmp_path) -> None:
    log = RunLog("x", "mock", "t", root=tmp_path)
    log.write("rtt", {"rtt_ms": 1.5})
    log.write("rx", {"message_type": "SAFETY_DECISION", "core_latency_ns": 0})
    log.close()
    assert _collect(str(log.dir)).returncode == 0
    report = (log.dir / "report.md").read_text()
    assert "NOT EVIDENCE" in report and "Host RTT" in report and "Core latency" not in report
    refused = _collect(str(log.dir), "--out", str(policy.ROOT / "artifacts/benchmark-results/t"))
    assert refused.returncode != 0
