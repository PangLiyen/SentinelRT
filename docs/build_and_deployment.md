# Build and deployment

No QNX command here has been run yet. Replace with verified commands at M0 (A-01).

## Host

    ./scripts/build_host.sh   # venv, pinned Python deps, dashboard build
    make test                 # C host tests, ruff, typecheck, pytest
    ./scripts/run_host.sh     # backend :8000, dashboard :5173

## QNX

Needs QNX SDP 8.0 with `qnxsdp-env.sh` sourced.

    ./scripts/build_qnx.sh --arch x86_64    # or aarch64le

## Open decisions (M0)

| ID | Question | Answer |
|---|---|---|
| D-01 | Target architecture | open |
| D-02 | Host/target networking | open |
