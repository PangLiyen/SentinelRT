# Build and deployment

**No QNX command in this file has been run yet** (no SDP on the build machine). Host commands were run on
Linux (WSL Kali, gcc 16).

## Host-only checks (no SDP)

    make -C qnx host-test                               # pure logic, ASan/UBSan
    make -C qnx fuzz                                    # wire parser mutation fuzzing
    make -C qnx shim                                    # all services on the emulated-IPC test shim
    ./scripts/shim_smoke.sh                             # IPC smoke and guard lease expiry
    python3 qnx/tests/integration/it_run.py --local     # IT-01..IT-13 (not IT-06) on the shim

The shim needs Linux. It has no priority inheritance or real-time behaviour, so its timings mean nothing.

## Host stack (Role B, scaffold)

    ./scripts/build_host.sh
    ./scripts/run_host.sh

## Open decisions (M0)

| ID | Question | Answer |
|---|---|---|
| D-01 | Target architecture | `x86_64` QEMU |
| D-02 | Host/target networking | Bridged/tap network from `mkqnximage`; QEMU user-mode port-forward as fallback. Unverified |
| D-03 | Channel priority mode | Default priority inheritance |
| D-04 | Stop on core disconnect | Configurable, default lease-only |

## A-01: SDP and QEMU target (UNVERIFIED)

1. Install QNX SDP 8.0 with QNX Software Center (needs a myQNX account and licence).
2. `source ~/qnx800/qnxsdp-env.sh`
3. In an empty directory: `mkqnximage --type=qemu --arch=x86_64 --run`
4. `mkqnximage --getip` prints the target address.
5. `ssh root@<ip> uname -a`, then `ping <ip>`.
6. Paste the `qcc -V` and `ping` output here as evidence.

## Build, deploy, run (UNVERIFIED)

    ./scripts/build_qnx.sh --arch x86_64
    cp configs/local.env.example configs/local.env      # set QNX_TARGET_IP
    ./scripts/deploy_qnx.sh
    ssh root@<ip> /tmp/sentinel/run_qnx_services.sh start
    python3 qnx/tests/integration/it_run.py --target <ip>

On the target: `/tmp/sentinel/ipc_smoke` (A-04 log), `/tmp/sentinel/guard_client` (A-06, run with only the
guard up), `/tmp/sentinel/ipc_bench /tmp/sentinel/ipc_rtt.csv` (A-15).

Fault injection: `./scripts/qnx_fault.sh kill-core|kill-guard|kill-logger|kill-ingress`.

## For Role B
- Ingress: TCP 7700. Start all services with `run_qnx_services.sh start`.
- `HELLO_ACK.server` is `"qnx"`, `server_build` is `"sentinel-ingress-1.0"`.
- `ACTUATOR_STATUS` every 50 ms, `SYSTEM_STATUS` every 200 ms, `EVENT` polled every 100 ms.
- The planner must ramp speed: at most 800 mm/s² (first step from standstill at most 160 mm/s), or it gets `ACCEL_LIMIT`.
- `safety_state` is `"UNKNOWN"` when ingress cannot reach the core.
- `EVENT` fields are listed in `qnx/common/src/event_json.c`; other frames in `qnx/ingress/src/wire_encoder.c`.
- Raw timing data: `latency_ns` in `/tmp/sentinel/events.ndjson` (`PROPOSAL_DECISION` = validation,
  `AUTH_ISSUED` = guard apply, `LEASE_EXPIRED` = expiry detection), plus `ipc_bench` CSV.
- Fixtures placed in `shared/fixtures/{valid,invalid}_messages/` are picked up by `make -C qnx host-test`;
  invalid file names must contain the expected reason name (e.g. `PROTO_BAD_JSON`).
