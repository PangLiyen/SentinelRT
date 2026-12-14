# SentinelRT

A safety runtime for AI-assisted autonomous systems, built for QNX SDP 8.0.
A planner may propose movement; independent QNX processes decide whether it is allowed.

**Status: scaffolding only.** No safety behaviour is implemented. The services exit
with "not implemented", and nothing has been built with `qcc` or run on QNX.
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

## Quick start (host only)

Needs Python 3.11+, Node.js, and a C compiler.

    ./scripts/build_host.sh
    make test
    ./scripts/run_host.sh

QNX build and open decisions: [docs/build_and_deployment.md](docs/build_and_deployment.md).

## Licence

MIT
