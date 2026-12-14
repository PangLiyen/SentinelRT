# Testing and benchmarks

**No result from the QNX target exists yet.** Everything run so far used the MOCK, which
exercises the host tooling and says nothing about safety behaviour or timing.

## Commands

    ./scripts/build_host.sh
    make test                                   # C host tests, ruff, typecheck, pytest
    ./scripts/run_demo.sh --mock                # all scenarios against the mock
    ./scripts/run_demo.sh                       # against SENTINEL_HOST or configs/local.env
    .venv/bin/python -m host.tools.conformance  # ingress acceptance test (A-08)
    .venv/bin/python -m host.tools.fuzz_client --duration 600
    .venv/bin/python scripts/collect_metrics.py artifacts/runs/<folder> [--samples "Name=file"]

Run the conformance and fuzz tools with the backend stopped: they need the connection slots.

## Evidence rules

- A test counts only if its run folder exists (`env.txt`, `events.ndjson`, `host.ndjson`, `result.md`).
- Mock folders end in `-MOCK`, are git-ignored, and are refused by `benchmark-results/`.
- Against QNX, fill in SDP version, architecture and QEMU command in `env.txt` by hand.
- `events.ndjson` in a run folder is what the host received. Keep the target's copy too.
- Metrics need at least 1000 samples; the report marks any with fewer. Never quote them as
  worst-case times.

## Not covered by the host tools

- S5 and FI-05 (kill the safety core) are left out of the default run: name them one at a time
  and restart the services after each. They need QNX, and `scripts/qnx_fault.sh` is Role A's and not written.
- FI-09 (kill the logger) is driven on the target.
- FI-08 uses a stalling TCP proxy, because `tc netem` is Linux-only.
- The fuzz client cannot see whether a frame reached the core. Check target events.
