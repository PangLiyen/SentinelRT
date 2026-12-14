# SentinelRT wire protocol: DRAFT (not frozen)

Freeze target: M1, as `protocol_version` 1 (tasks B-02, J-02). Changes under
`shared/` need approval from both roles.

- TCP, one UTF-8 JSON object per line, `\n` terminated, at most 1024 bytes.
- One connection per role (`SIMULATOR`, `PLANNER`, `OBSERVER`). The first frame is `CLIENT_HELLO`.
- Every frame has `protocol_version` (int, 1) and `message_type` (string).
- Numbers are integers only. Unknown and duplicate keys are rejected.
- Rate limits: `PLANNER` 50 frames/s, `SIMULATOR` 100 frames/s. More than 10 errors in 1 s closes the connection.

| Direction | Messages |
|---|---|
| Host to QNX | `CLIENT_HELLO`, `SESSION_START`, `SENSOR_UPDATE`, `AI_PROPOSAL`, `RESET_REQUEST`, `PING` |
| QNX to host | `HELLO_ACK`, `SESSION_STARTED`, `SAFETY_DECISION`, `ACTUATOR_STATUS`, `SYSTEM_STATUS`, `EVENT`, `RESET_RESULT`, `PONG`, `PROTOCOL_ERROR` |

TODO(B-02): per-message field tables, `wire_schema.json`, fixtures.
Reason codes live in `reason_codes.json`.
