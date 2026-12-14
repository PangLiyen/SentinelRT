# Roles, status and joint tasks

Role A owns `qnx/` and QNX scripts. Role B owns `host/`, `shared/fixtures/`, host scripts
and demo docs. Changes under `shared/` need both. Branches: `role-a`, `role-b`.

## Role B status

| Task | State |
|---|---|
| B-01 host skeleton | Done |
| B-02 wire protocol and fixtures | Drafted; needs Role A approval |
| B-03 client, B-04 mock | Done |
| B-05 simulator, B-06 planner, B-07 backend | Done, verified against the mock |
| B-08 conformance runner | Passes against the mock; not yet run against ingress |
| B-09 dashboard v1 | Built; not yet shown against real ingress |
| B-10 scenarios | Run against the mock. S5/FI-05 wait for `qnx_fault.sh`. FI-08 uses a proxy |
| B-11 dashboard v2 | Panels built; not yet populated by real QNX messages |
| B-12 metrics report | Built; no real run to report on |
| B-13 fuzz client | Built; 10-minute run against real ingress still required |
| B-14 docs | These files; keep them matching reality |
| B-15 video | Script only; needs real runs |
| B-16 AI adapter | Interface with timeout and stop fallback; no model |

## Joint tasks (none done yet)

**J-02 protocol freeze.** Review "To settle at the protocol freeze" in
`shared/protocol/protocol.md` against Role A's `ipc_types.h` and `message_types.h`. Also
decide how a refused `SESSION_START` is reported: the core replies with session 0 and a
reason, but the wire has no message for it. Then tag `protocol-v1`.

**J-03 first end-to-end session.** Role A provides the target address and one start command.

    cp configs/local.env.example configs/local.env   # set QNX_TARGET_IP
    .venv/bin/python -m host.tools.conformance       # fix failures first
    ./scripts/run_host.sh                            # banner must read QNX LIVE
    ./scripts/run_demo.sh S1

**J-04 fault runs.** `./scripts/run_demo.sh` plus FI-09 on the target; link run folders from
`fault_matrix.md`. **J-05** walk the invariant table. **J-06** release checklist, licence and
secrets audit.
