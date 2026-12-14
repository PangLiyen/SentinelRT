# Fault matrix

"Host shim" means the emulated-IPC run on Linux. It is **not** QNX evidence. Target runs (J-04) are still to be done.

| Fault | Severity | Response | Host shim | QNX target |
|---|---|---|---|---|
| F_CONFIG_INVALID | critical | service exits | UT-CFG | not run |
| F_SENSOR_STALE | degraded | revoke, DEGRADED | IT-10 pass | not run |
| F_SENSOR_INVALID | degraded | revoke, DEGRADED | unit only | not run |
| F_PLANNER_TIMEOUT | degraded | lease lapses, DEGRADED | IT-08 pass | not run |
| F_IMMINENT_COLLISION | critical | revoke, ESTOP_LATCHED | unit only | not run |
| F_GUARD_LOST | critical | ESTOP_LATCHED | IT-13 pass | not run |
| F_GUARD_UNEXPECTED_REJECT | critical | ESTOP_LATCHED | unit only | not run |
| F_INGRESS_LOST | degraded | DEGRADED | unit only | not run |
| F_HEALTH_MONITOR_LOST | degraded | DEGRADED | unit only | not run |
| F_LOGGER_LOST | warning | counter only | IT-12 pass | not run |
| F_CORE_LOST (guard) | critical | output zero at expiry | IT-09 pass | not run |

| FI | Trigger | Needs |
|---|---|---|
| FI-01, 02, 06, 07 | planner fault modes | Role B planner |
| FI-03 | sim `freeze_sensors()` | Role B simulator (IT-10 covers the core side) |
| FI-04 | backend `/planner/kill` | IT-08 covers the core side |
| FI-05 | `scripts/qnx_fault.sh kill-core` | target |
| FI-08 | `tc netem` | Role B |
| FI-09 | `scripts/qnx_fault.sh kill-logger` | target |
| FI-10 | reset during active fault | IT-10 |
