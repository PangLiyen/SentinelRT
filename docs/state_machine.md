# State machine (spec 7, `qnx/safety_core/src/state_machine.c`)

`-` means the state does not change. Every cell is checked by UT-SM-ALL.

| From | self-test OK | approved non-zero | approved zero / lapsed | degraded fault | critical fault | reset request | recovery pass | recovery fail |
|---|---|---|---|---|---|---|---|---|
| BOOT_SELF_TEST | READY | - | - | - | ESTOP_LATCHED | refused | - | - |
| READY | - | ACTIVE | - | DEGRADED | ESTOP_LATCHED | refused | - | - |
| ACTIVE | - | - | READY | DEGRADED | ESTOP_LATCHED | refused | - | - |
| DEGRADED | - | rejected | - | - | ESTOP_LATCHED | RECOVERY_CHECK | - | - |
| ESTOP_LATCHED | - | rejected | - | - | - | RECOVERY_CHECK | - | - |
| RECOVERY_CHECK | - | rejected | - | - | ESTOP_LATCHED | ignored | READY | previous state |

Entering DEGRADED or ESTOP_LATCHED revokes the lease. Every change emits `STATE_CHANGE`.

Recovery checks, in order: guard answers a live status request and required services are present
(`RESET_SERVICE_MISSING`), sensor valid (`RESET_FAULT_PRESENT`) and fresh (`RESET_SENSOR_NOT_FRESH`),
fault condition cleared (`RESET_FAULT_PRESENT`), actuator output zero (`RESET_ACTUATOR_NOT_ZERO`).
