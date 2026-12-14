# Internal IPC (QNX side)

Source of truth: `qnx/common/include/sentinel/{ipc_types,message_types}.h`. Every struct is
fixed-width with a `_Static_assert` on its size. Status: draft for protocol freeze (M1); needs Role B approval.

| Type | Value | From -> To | Request | Reply |
|---|---|---|---|---|
| SENSOR_UPDATE | 0x1001 | ingress -> core | msg_sensor_update_t | msg_sensor_ack_t |
| COMMAND_PROPOSAL | 0x1002 | ingress -> core | msg_command_proposal_t | msg_safety_decision_t |
| SESSION_START | 0x1003 | ingress -> core | msg_session_start_t | msg_session_reply_t |
| RESET_REQUEST | 0x1004 | ingress -> core | msg_reset_request_t | msg_reset_reply_t |
| CORE_STATUS_GET | 0x1005 | ingress -> core | msg_get_t | msg_core_status_t |
| CORE_HELLO | 0x1100 | core -> guard | msg_core_hello_t | msg_actuator_ack_t |
| ACTUATOR_AUTHORIZE | 0x1101 | core -> guard | msg_actuator_authorize_t | msg_actuator_ack_t |
| ACTUATOR_REVOKE | 0x1102 | core -> guard | msg_actuator_revoke_t | msg_actuator_ack_t |
| ACTUATOR_STATUS_GET | 0x1103 | core, ingress -> guard | msg_get_t | msg_actuator_status_t |
| EVENT | 0x1200 | sender threads -> logger | msg_event_t | empty |
| EVENT_FETCH | 0x1201 | ingress -> logger | msg_event_fetch_t | msg_event_batch_t |
| HEALTH_GET | 0x1300 | ingress -> health | msg_get_t | msg_health_status_t |

Pulses: `TIMER_TICK` (+0), `HEARTBEAT` (+1, value = service id), `HEALTH_CHANGED` (+2, value = bitmask of
services that are not LOST, bit n = service id n), all relative to `_PULSE_CODE_MINAVAIL`.

## Send hierarchy
Blocking `MsgSend` only goes down: ingress -> core -> guard; logger is reached only from low-priority
sender threads; pulses may go up.

## Fault table
See [fault_matrix.md](fault_matrix.md). Fault codes are `fault_code_t` in `ipc_types.h`.
