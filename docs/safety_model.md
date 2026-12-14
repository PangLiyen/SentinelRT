# Safety model (QNX side)

Research demo, not a certified functional-safety system. All policy values are simulation-only.

## Boundaries
- **Ingress** is the only network-facing process. Strict schema, integers only, unknown and duplicate keys
  rejected, 1024-byte frames, per-role rate limits, at most 3 connections, one per role. No authentication (v1 limitation).
- **Safety core** decides. It assigns session ids and authorization ids.
- **Actuator guard** enforces. Output is non-zero only under an unexpired lease measured on its own monotonic
  clock, issued by the one process that completed `CORE_HELLO` (checked by pid from the kernel).

## Validation order
Session, sequence, numeric ranges, proposal age, sensor (missing, invalid, stale), guard and services, state,
reverse, speed, acceleration, angular rate, hard minimum clearance, stopping distance, then the guard's own checks.
The first failure wins (`qnx/safety_core/src/command_validator.c`).

## Invariants and their tests
| Invariant | Test |
|---|---|
| INV-01 unapproved proposals never execute | UT-GUARD 02, IT-02/03 |
| INV-02 expired authorizations never execute | UT-GUARD 07, IT-07 |
| INV-03 stale sensor data cannot authorize | UT-VAL, IT-10 |
| INV-04 duplicates and replays rejected | UT-SEQ, UT-VAL |
| INV-05 invalid numerics never reach actuation | UT-WIRE, UT-GUARD 06, fuzz |
| INV-06 no silent return to motion after a critical fault | UT-SM-ALL, IT-11 |
| INV-07 logging cannot block safety | UT-RING, IT-12 |
| INV-08 losing the core stops the guard | UT-GUARD 10, IT-09 |

## Choices made where the spec was silent
- A reset sets the last accepted sequence to 0 (spec "new sequence baseline").
- A lapsed lease returns `ACTIVE` to `READY` only if the planner has spoken since the lapse. A silent planner stays
  `ACTIVE` until `planner_timeout_ms` turns it into `DEGRADED`.
- After a lapse or revoke, the acceleration limit ramps from 0 again.
- Sensor frames with a non-increasing `sensor_sequence_id` are ignored.
- `F_HEALTH_MONITOR_LOST` is armed by the first health pulse.
- D-03: default priority inheritance. D-04: both behaviours, `guard.fast_stop_on_core_disconnect` (default false).

## Known limitations
- A blocking `MsgSend` has no kernel timeout: a hung (not dead) guard would stall the core. The guard's lease
  still drops the output.
- Reason code prefix in C is `RC_` because `R_OK` collides with `unistd.h`.
