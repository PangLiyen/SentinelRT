# SentinelRT wire protocol, version 1: DRAFT (not frozen)

Freeze needs both roles (J-02). Field names, types and ranges are in
`wire_schema.json` (`x-host-to-qnx`, `x-qnx-to-host`, `x-roles`). Codes are in
`reason_codes.json`. Test frames are in `../fixtures/`.

## Transport

- TCP, one JSON object per line, UTF-8, `\n` terminated, at most 1024 bytes including the newline.
- At most one connection per role (`SIMULATOR`, `PLANNER`, `OBSERVER`). A fourth connection is closed.
- The first frame must be `CLIENT_HELLO`; anything else gets `PROTO_ROLE_VIOLATION` and a close.
- Integers only. Strings use `[A-Za-z0-9_-]`.
- `PLANNER` 50 frames/s, `SIMULATOR` 100 frames/s. More than 10 errors in 1 s closes the connection.

## Check order (first failure wins)

| Step | Check | Code |
|---|---|---|
| 1 | Line longer than 1024 bytes (discard up to the next newline) | `PROTO_FRAME_TOO_LARGE` |
| 2 | Not UTF-8 | `PROTO_BAD_FRAME` |
| 3 | Not JSON (includes NUL, `NaN`, `Infinity`, leading zeros) | `PROTO_BAD_JSON` |
| 4 | Duplicate key | `PROTO_DUPLICATE_KEY` |
| 5 | Top level is not an object | `PROTO_BAD_JSON` |
| 6 | `protocol_version` missing / not an integer / not 1 | `PROTO_MISSING_FIELD` / `PROTO_BAD_TYPE` / `PROTO_UNSUPPORTED_VERSION` |
| 7 | `message_type` missing / not a string / unknown | `PROTO_MISSING_FIELD` / `PROTO_BAD_TYPE` / `PROTO_UNKNOWN_TYPE` |
| 8 | Extra field | `PROTO_UNKNOWN_FIELD` |
| 9 | Missing field | `PROTO_MISSING_FIELD` |
| 10 | Wrong type (`1.5`, `600.0`, `1e3`, `"600"`) | `PROTO_BAD_TYPE` |
| 11 | Range, enum, length or charset | `PROTO_OUT_OF_RANGE` |
| 12 | Message not allowed for the role | `PROTO_ROLE_VIOLATION` |

## Fixtures

- `valid_messages/as-<ROLE>__<name>.json`
- `invalid_messages/<REASON>__as-<ROLE>__<name>.json` (`NONE` = before `CLIENT_HELLO`)

File bytes are sent as they are. `PROTO_RATE_LIMITED` is behavioural, so it is tested by the
conformance runner, not a fixture. A parser unit test can skip `PROTO_ROLE_VIOLATION` files.

## To settle at the protocol freeze

Choices made in this draft that the spec leaves open or gets wrong:

1. Spec 5.2 overlaps `PROTO_BAD_FRAME` ("no newline before the limit") with
   `PROTO_FRAME_TOO_LARGE`. The draft uses `TOO_LARGE` for any long line, so the result
   does not depend on TCP chunking.
2. Added optional `ACTUATOR_STATUS.last_expiry_detect_latency_ns` and `EVENT.latency_ns` (the
   dashboard and metrics need them; both exist in the internal IPC structs).
3. Added optional `EVENT.fault_code`; fault codes are not reason codes.
4. `authorization_id` is capped at 2^53-1 so JavaScript can hold it exactly. The core must
   not derive larger ids from boot time.
5. Spec 7 would send `ACTIVE` to `READY` when the lease lapses, before the planner timeout can
   raise `DEGRADED`. Resolved in Role A's core: a silent planner stays `ACTIVE` until the timeout.
6. `PROPOSAL_STALE` is measured from ingress receipt, so it cannot detect network delay.
   FI-08 shows up as lease expiry.
7. The spec has no handshake timeout, so two idle sockets plus one client fill all three
   slots. Ingress should close a connection with no `CLIENT_HELLO` within 2 s (the mock does).
8. Loosened from spec 5.4 to match Role A's ingress, for QNX-to-host strings only:
   `server_build` may contain `.`, `PROTOCOL_ERROR.detail` may contain spaces, and
   `SYSTEM_STATUS.safety_state` may be `UNKNOWN` when ingress cannot reach the core.
9. A refused `SESSION_START` is answered with `PROTOCOL_ERROR` carrying the core's reason.
