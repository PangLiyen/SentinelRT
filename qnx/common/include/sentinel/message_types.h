/* Internal IPC messages (spec 5.5). Pure (no QNX headers).
 * Draft for protocol freeze (M1, A-03). */
#ifndef SENTINEL_MESSAGE_TYPES_H
#define SENTINEL_MESSAGE_TYPES_H

#include <stddef.h>
#include <stdint.h>

#include "sentinel/ipc_types.h"

/* Values start at 0x1000 to stay clear of the QNX _IO_* range. */
typedef enum {
    MSG_SENSOR_UPDATE       = 0x1001, /* ingress -> core             */
    MSG_COMMAND_PROPOSAL    = 0x1002, /* ingress -> core             */
    MSG_SESSION_START       = 0x1003, /* ingress -> core             */
    MSG_RESET_REQUEST       = 0x1004, /* ingress -> core             */
    MSG_CORE_STATUS_GET     = 0x1005, /* ingress -> core             */
    MSG_CORE_HELLO          = 0x1100, /* core -> guard               */
    MSG_ACTUATOR_AUTHORIZE  = 0x1101, /* core -> guard               */
    MSG_ACTUATOR_REVOKE     = 0x1102, /* core -> guard               */
    MSG_ACTUATOR_STATUS_GET = 0x1103, /* core|ingress -> guard       */
    MSG_EVENT               = 0x1200, /* any sender thread -> logger */
    MSG_EVENT_FETCH         = 0x1201, /* ingress -> logger           */
    MSG_HEALTH_GET          = 0x1300  /* ingress -> health           */
} msg_type_t;

typedef struct {
    sentinel_hdr_t hdr;
    uint32_t session_id, sensor_seq;
    int32_t  obstacle_distance_mm, current_speed_mm_s, current_angular_mrad_s;
    uint8_t  sensor_valid, _pad[3];
    uint64_t ingress_rx_ns;          /* QNX monotonic, stamped by ingress */
} msg_sensor_update_t;

typedef struct {                     /* reply to MSG_SENSOR_UPDATE */
    uint16_t safety_state, reason_num;
    uint32_t _pad;
} msg_sensor_ack_t;

typedef struct {
    sentinel_hdr_t hdr;
    uint32_t session_id, sequence_id;
    int32_t  speed_mm_s, angular_mrad_s;
    uint16_t confidence_milli, _pad;
    uint32_t requested_lease_ms;
    uint64_t ingress_rx_ns;
} msg_command_proposal_t;

typedef struct {                     /* reply to MSG_COMMAND_PROPOSAL */
    uint32_t sequence_id;
    uint16_t decision;               /* 0 reject, 1 approve */
    uint16_t reason_num;
    uint16_t guard_reason_num, safety_state;
    int32_t  approved_speed_mm_s, approved_angular_mrad_s;
    uint32_t _pad0;                  /* explicit: aligns authorization_id */
    uint64_t authorization_id;
    uint32_t lease_ms, _pad;
    uint64_t core_rx_ns, core_decided_ns;
} msg_safety_decision_t;

typedef struct {
    sentinel_hdr_t hdr;
    uint32_t request_id, _pad;
} msg_session_start_t;

typedef struct {                     /* reply to MSG_SESSION_START */
    uint32_t session_id;             /* assigned by core, 0 if refused */
    uint16_t reason_num, safety_state;
} msg_session_reply_t;

typedef struct {
    sentinel_hdr_t hdr;
    uint32_t session_id, request_id;
} msg_reset_request_t;

typedef struct {                     /* reply to MSG_RESET_REQUEST */
    uint32_t request_id;
    uint16_t accepted, reason_num, safety_state, _pad;
} msg_reset_reply_t;

/* Header-only requests: CORE_STATUS_GET, ACTUATOR_STATUS_GET, HEALTH_GET. */
typedef struct {
    sentinel_hdr_t hdr;
} msg_get_t;

typedef struct {                     /* reply to MSG_CORE_STATUS_GET */
    uint32_t session_id;
    uint16_t safety_state, active_fault;
    uint32_t events_dropped, logger_lost_count;
} msg_core_status_t;

typedef struct {
    sentinel_hdr_t hdr;
    uint32_t session_id, _pad;       /* session 0 = no session yet */
} msg_core_hello_t;

typedef struct {
    sentinel_hdr_t hdr;
    uint32_t session_id, proposal_seq;
    uint64_t authorization_id;       /* strictly increasing per core boot */
    int32_t  speed_mm_s, angular_mrad_s;
    uint32_t lease_ms, _pad;
} msg_actuator_authorize_t;

typedef struct {
    sentinel_hdr_t hdr;
    uint32_t session_id;
    uint16_t reason_num, _pad;
} msg_actuator_revoke_t;

typedef struct {                     /* reply to HELLO / AUTHORIZE / REVOKE */
    uint16_t accepted, reason_num;
    uint32_t _pad;
    uint64_t guard_rx_ns, guard_applied_ns;
} msg_actuator_ack_t;

typedef struct {                     /* reply to MSG_ACTUATOR_STATUS_GET */
    uint32_t status_seq;
    uint16_t guard_state, lease_state;
    uint64_t authorization_id;
    int32_t  applied_speed_mm_s, applied_angular_mrad_s;
    uint32_t lease_remaining_ms, expiries_total, auth_rejects_total, _pad;
    uint64_t last_expiry_detect_latency_ns;
} msg_actuator_status_t;

typedef struct {                     /* fixed 128 bytes, spec 6.6 */
    sentinel_hdr_t hdr;
    uint64_t event_id, mono_ns;
    uint16_t event_type, source, severity, reason_num;
    uint16_t state_before, state_after;
    uint32_t session_id, sequence_id;
    int32_t  req_speed, req_ang, appr_speed, appr_ang, appl_speed, appl_ang;
    uint64_t authorization_id;
    uint64_t latency_ns;             /* decision, apply or expiry-detect latency */
    uint32_t sender_dropped;         /* sender ring drops so far */
    uint16_t fault_code, service_mask;
    uint8_t  _reserved[128 - 96];
} msg_event_t;

#define SENTINEL_FETCH_MAX 32u

typedef struct {
    sentinel_hdr_t hdr;
    uint64_t since_id;
    uint32_t max_n, _pad;
} msg_event_fetch_t;

typedef struct {                     /* reply to MSG_EVENT_FETCH */
    uint32_t count, events_dropped;
    msg_event_t events[SENTINEL_FETCH_MAX];
} msg_event_batch_t;

typedef struct {                     /* reply to MSG_HEALTH_GET */
    uint8_t  status[8];              /* service_status_t, indexed by service_id_t */
    uint32_t bitmask, _pad;
} msg_health_status_t;

_Static_assert(sizeof(msg_sensor_update_t) == 40, "msg_sensor_update_t size");
_Static_assert(sizeof(msg_sensor_ack_t) == 8, "msg_sensor_ack_t size");
_Static_assert(sizeof(msg_command_proposal_t) == 40, "msg_command_proposal_t size");
_Static_assert(sizeof(msg_safety_decision_t) == 56, "msg_safety_decision_t size");
_Static_assert(sizeof(msg_session_start_t) == 16, "msg_session_start_t size");
_Static_assert(sizeof(msg_session_reply_t) == 8, "msg_session_reply_t size");
_Static_assert(sizeof(msg_reset_request_t) == 16, "msg_reset_request_t size");
_Static_assert(sizeof(msg_reset_reply_t) == 12, "msg_reset_reply_t size");
_Static_assert(sizeof(msg_get_t) == 8, "msg_get_t size");
_Static_assert(sizeof(msg_core_status_t) == 16, "msg_core_status_t size");
_Static_assert(sizeof(msg_core_hello_t) == 16, "msg_core_hello_t size");
_Static_assert(sizeof(msg_actuator_authorize_t) == 40, "msg_actuator_authorize_t size");
_Static_assert(sizeof(msg_actuator_revoke_t) == 16, "msg_actuator_revoke_t size");
_Static_assert(sizeof(msg_actuator_ack_t) == 24, "msg_actuator_ack_t size");
_Static_assert(sizeof(msg_actuator_status_t) == 48, "msg_actuator_status_t size");
_Static_assert(sizeof(msg_event_t) == 128, "msg_event_t size");
_Static_assert(sizeof(msg_event_fetch_t) == 24, "msg_event_fetch_t size");
_Static_assert(sizeof(msg_event_batch_t) == 8 + 128 * SENTINEL_FETCH_MAX, "msg_event_batch_t size");
_Static_assert(sizeof(msg_health_status_t) == 16, "msg_health_status_t size");

#endif
