#!/usr/bin/env python3
"""Build report.md from real run folders (B-12, spec 11.5).

    collect_metrics.py RUN_DIR... [--samples "IPC round-trip=ipc_ns.txt"] [--out DIR]

--samples files hold one integer (nanoseconds) per line, e.g. from ipc_bench (A-15).
A report that includes any MOCK run is marked and never written to benchmark-results.
"""

import argparse
import json
import sys
from datetime import datetime
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))

from host.backend.telemetry_service import summarise  # noqa: E402

MIN_SAMPLES = 1000
# EVENT.latency_ns is read by event type. Confirm this mapping with Role A.
EVENT_METRICS = {
    "PROPOSAL_DECISION": "Safety validation (ns)",
    "AUTH_ISSUED": "Guard application (ns)",
    "LEASE_EXPIRED": "Expiry detection (ns)",
}


def is_mock(run: Path) -> bool:
    env = run / "env.txt"
    return run.name.endswith("-MOCK") or not env.exists() or "server: qnx" not in env.read_text()


def collect(run: Path, metrics: dict[str, list[float]]) -> None:
    log = run / "host.ndjson"
    if not log.exists():
        sys.exit(f"error: {log} not found")
    mock = is_mock(run)
    expiries = None
    for line in log.read_text().splitlines():
        record = json.loads(line)
        data = record["data"]
        kind = data.get("message_type")
        if record["kind"] == "rtt":
            metrics.setdefault("Host RTT (ms)", []).append(data["rtt_ms"])
        elif mock:
            continue  # the mock measures nothing on a target
        elif kind == "SAFETY_DECISION":
            metrics.setdefault("Core latency reported per decision (ns)", []).append(
                data["core_latency_ns"]
            )
        elif kind == "ACTUATOR_STATUS" and "last_expiry_detect_latency_ns" in data:
            if expiries is not None and data["expiries_total"] > expiries:
                metrics.setdefault("Expiry detection from status (ns)", []).append(
                    data["last_expiry_detect_latency_ns"]
                )
            expiries = data["expiries_total"]
        elif kind == "EVENT" and "latency_ns" in data and data["event_type"] in EVENT_METRICS:
            metrics.setdefault(EVENT_METRICS[data["event_type"]], []).append(data["latency_ns"])


def render(runs: list[Path], metrics: dict[str, list[float]]) -> str:
    mock = any(is_mock(r) for r in runs)
    out = ["# SentinelRT measurements", ""]
    if mock:
        out += ["**INCLUDES MOCK RUNS. NOT QNX MEASUREMENTS. NOT EVIDENCE.**", ""]
    out += ["Observed values on the stated setup. Not worst-case execution times.", ""]
    for run in runs:
        env = run / "env.txt"
        text = env.read_text().rstrip() if env.exists() else "env.txt missing"
        out += [f"## Environment: {run.name}", "", "```", text, "```", ""]
    out += ["## Results", "", "| Metric | n | median | p95 | p99 | max | Note |"]
    out += ["|---|---|---|---|---|---|---|"]
    for name, samples in metrics.items():
        s = summarise(samples)
        if s is None:
            continue
        note = "" if s["n"] >= MIN_SAMPLES else f"below {MIN_SAMPLES} samples"
        values = " | ".join(f"{s[k]:g}" for k in ("n", "median", "p95", "p99", "max"))
        out.append(f"| {name} | {values} | {note} |")
    if not metrics:
        out.append("| no samples | 0 | | | | | |")
    return "\n".join(out) + "\n"


def main() -> None:
    parser = argparse.ArgumentParser(description="summarise run folders")
    parser.add_argument("runs", nargs="+", type=Path)
    parser.add_argument("--samples", action="append", default=[], metavar="NAME=FILE")
    parser.add_argument("--out", type=Path)
    args = parser.parse_args()

    metrics: dict[str, list[float]] = {}
    for run in args.runs:
        collect(run, metrics)
    for item in args.samples:
        name, sep, path = item.partition("=")
        if not sep:
            parser.error("--samples needs NAME=FILE")
        metrics[name] = [int(x) for x in Path(path).read_text().split()]

    mock = any(is_mock(r) for r in args.runs)
    benchmarks = ROOT / "artifacts/benchmark-results"
    default = args.runs[0] if mock else benchmarks / datetime.now().strftime("%Y%m%d-%H%M%S")
    out = (args.out or default).resolve()
    if mock and out.is_relative_to(benchmarks):
        sys.exit("error: refusing to write MOCK results into benchmark-results")
    out.mkdir(parents=True, exist_ok=True)
    (out / "report.md").write_text(render(args.runs, metrics))
    print(f"wrote {out / 'report.md'}")


if __name__ == "__main__":
    main()
