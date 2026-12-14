/* Ingress: framing, strict parser, encoder and forwarder interfaces (spec 6.4). */
#ifndef SENTINEL_INGRESS_H
#define SENTINEL_INGRESS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "sentinel/message_types.h"
#include "sentinel/reason_codes.h"
#include "sentinel/units.h"

#define WIRE_MAX_FRAME   1024
#define WIRE_OUT_MAX     1024
#define WIRE_NAME_MAX    32
#define SERVER_BUILD     "sentinel-ingress-1.0"

typedef enum { ROLE_NONE = 0, ROLE_SIMULATOR, ROLE_PLANNER, ROLE_OBSERVER, ROLE_COUNT } role_t;

typedef enum {
    W_CLIENT_HELLO = 0,
    W_SESSION_START,
    W_SENSOR_UPDATE,
    W_AI_PROPOSAL,
    W_RESET_REQUEST,
    W_PING,
    W_COUNT
} wire_type_t;

typedef struct {
    wire_type_t type;
    role_t role;                       /* CLIENT_HELLO */
    char client_name[WIRE_NAME_MAX + 1];
    uint32_t session_id, request_id, sensor_seq, sequence_id, lease_ms, ping_id;
    int32_t distance_mm, speed_mm_s, angular_mrad_s;
    uint16_t confidence_milli;
    bool sensor_valid;
    uint64_t host_time_ms;
} wire_msg_t;

/* One frame without its newline. conn_role is ROLE_NONE until CLIENT_HELLO succeeded.
 * Returns RC_OK and fills out, or a PROTO_* reason. */
uint16_t wire_parse(const char *line, size_t len, role_t conn_role, wire_msg_t *out);
const char *role_name(role_t r);

/* Per-connection line framing, rate limit and error budget. Pure. */
typedef struct {
    char buf[WIRE_MAX_FRAME];
    size_t len;
    bool discarding;               /* oversized frame: skip to the next newline */
    uint64_t rate_window_ns, err_window_ns;
    uint32_t frames, errors;
} framer_t;

typedef enum { FRAME_NONE, FRAME_LINE, FRAME_TOO_LARGE } frame_result_t;

/* Consumes bytes from *data until one event is produced or the input is exhausted. */
frame_result_t framer_next(framer_t *f, const char **data, size_t *n, size_t max_frame,
                           const char **line, size_t *line_len);
bool rate_allow(framer_t *f, role_t role, uint64_t now_ns);
/* False once more than 10 errors happened within one second: close the connection. */
bool error_allow(framer_t *f, uint64_t now_ns);

/* Encoders write one newline-terminated JSON object. Return its length, or 0 if it did not fit. */
size_t enc_hello_ack(char *o, size_t cap, role_t role);
size_t enc_session_started(char *o, size_t cap, uint32_t request_id, uint32_t session_id,
                           uint16_t safety_state);
size_t enc_decision(char *o, size_t cap, const msg_command_proposal_t *p,
                    const msg_safety_decision_t *d);
size_t enc_actuator_status(char *o, size_t cap, const msg_actuator_status_t *s);
/* core may be NULL (unreachable); services is indexed by service_id_t. */
size_t enc_system_status(char *o, size_t cap, const msg_core_status_t *core,
                         const uint8_t *services, uint32_t events_dropped);
size_t enc_reset_result(char *o, size_t cap, const msg_reset_reply_t *r);
size_t enc_pong(char *o, size_t cap, uint32_t ping_id, uint64_t host_time_ms, uint64_t rx_ns);
size_t enc_protocol_error(char *o, size_t cap, uint16_t reason, const char *detail);

#endif
