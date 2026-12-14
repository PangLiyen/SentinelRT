# SentinelRT

A safety runtime for AI-assisted autonomous systems, built for QNX SDP 8.0.
A planner may propose movement; independent QNX processes decide whether it is allowed.

**Status:** the host side is built and runs against a clearly labelled **mock** server.
The QNX services on this branch are stubs: nothing has run on QNX, and no safety behaviour
or timing shown by the host tools is evidence of the safety runtime.
This is a research demo, not a certified functional-safety system.

## Layout

| Path | Contents |
|---|---|
| `qnx/` | C11 services: ingress, safety core, actuator guard, health monitor, event logger |
| `host/` | Simulator, planner, bridge, FastAPI backend, React dashboard (Python, TypeScript) |
| `shared/` | Wire protocol, reason codes, fixtures |
| `configs/` | Demo-only policy values and local config templates |
| `scripts/` | Build, run and code generation |
| `docs/` | Engineering docs |
| `artifacts/` | Evidence from real runs |

## Quick start (host, with the mock)

Needs Python 3.11+, Node.js, and a C compiler.

    ./scripts/build_host.sh
    make test
    ./scripts/run_host.sh --mock      # dashboard on http://127.0.0.1:8000, then "Start planner"
    ./scripts/run_demo.sh --mock      # all scenarios, one run folder each

More: [architecture](docs/architecture.md), [testing](docs/testing_and_benchmarks.md),
[protocol](shared/protocol/protocol.md), [roles and status](docs/contribution_and_roles.md),
[QNX build](docs/build_and_deployment.md).

## Licence

MIT
