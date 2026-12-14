# Architecture: host side

The QNX side is owned by Role A and documented separately.

    browser dashboard  <-- /ws, 20 Hz --  backend (FastAPI, one asyncio process)
                       -- scenario/planner/reset -->  |  simulator, scenario runner, run logs
                                                      |-- SIMULATOR connection --> ingress :7700
                                                      |-- observations, 127.0.0.1:7701 -+
                                                      '-- starts/kills --> planner process
                                                                              |
                                                            PLANNER connection '--> ingress :7700

`ingress` is the QNX service, or `host/tools/mock_ingress.py` until it exists.

## Trust boundaries

- The simulator moves only on `ACTUATOR_STATUS.applied_*`, and treats status older than
  200 ms as zero. It cannot import the planner (tested).
- The planner is a separate process with its own connection and no actuator access.
- The backend has no endpoint that sets actuator output (tested). Mutating requests from
  non-local web origins are refused.
- The dashboard shows received values. Its one derived figure, the stopping-distance arc,
  is labelled as a host estimate.

## Modules

| Path | Role |
|---|---|
| `host/bridge/` | Strict codec and reconnecting client |
| `host/simulator/` | World, robot, range sensor, collision count |
| `host/planner/` | Baseline planner, fault modes, optional AI slot (no model included) |
| `host/backend/` | Runtime, scenario runner, run folders, HTTP and WebSocket |
| `host/tools/` | Mock, conformance, fuzz client, delay proxy, scenario CLI |
| `host/dashboard/` | React UI |

The dashboard is served from the built files by the backend (decision D-05). The Vite dev
server (`run_host.sh --dev`) is for development.
