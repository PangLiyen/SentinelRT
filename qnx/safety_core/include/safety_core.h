/* Safety core: state machine, validation pipeline and engine (spec 6.3, 7). Pure. */
#ifndef SENTINEL_SAFETY_CORE_H
#define SENTINEL_SAFETY_CORE_H

#include <stdbool.h>
#include <stdint.h>

#include "safety_policy.h"
#include "sentinel/event.h"
#include "sentinel/message_types.h"
#include "sentinel/reason_codes.h"

typedef enum {
    EV_SELFTEST_OK,      /* guard reachable + session + fresh sensor */
    EV_APPROVED_NONZERO, /* approved non-zero proposal + guard ack */
    EV_IDLE,             /* approved zero proposal, or lease lapsed with applied = 0 */
    EV_FAULT_DEGRADED,
    EV_FAULT_CRITICAL,
    EV_RESET_REQUEST,
    EV_RECOVERY_PASS,
    EV_RECOVERY_FAIL,
    EV_COUNT
} sm_event_t;

typedef struct {
    safety_state_t state, prev; /* prev: where a failed recovery returns to */
} sm_t;

typedef struct {
    bool changed, revoke;
    uint16_t reason;            /* RC_OK, or why the event was refused */
    safety_state_t from, to;
} sm_result_t;

sm_result_t sm_handle(sm_t *sm, sm_event_t ev);

typedef struct {
    bool present, valid;
    int32_t distance_mm, speed_mm_s, angular_mrad_s;
    uint32_t seq;
    uint64_t rx_ns;
} sensor_t;

/* Everything the engine needs from the outside world. false means the guard is unreachable. */
typedef struct {
    bool (*hello)(void *ctx, uint32_t session_id, msg_actuator_ack_t *ack);
    bool (*authorize)(void *ctx, const msg_actuator_authorize_t *m, msg_actuator_ack_t *ack);
    bool (*revoke)(void *ctx, uint32_t session_id, uint16_t reason);
    bool (*status)(void *ctx, msg_actuator_status_t *st);
    void (*emit)(void *ctx, const msg_event_t *ev);
    uint64_t (*clock)(void *ctx);
    void *ctx;
} core_ops_t;

typedef struct {
    core_policy_t cfg;
    uint32_t guard_max_lease_ms;
    uint64_t health_timeout_ns;  /* 3 x heartbeat period */
    core_ops_t ops;
    sm_t sm;
    uint16_t active_fault;
    uint32_t session_id, last_seq;
    sensor_t sensor;
    int32_t last_approved_v, applied_speed, applied_ang;
    uint64_t last_approved_ns, last_proposal_ns, lease_until_ns, last_auth_id;
    uint32_t health_mask, logger_lost_count;
    bool health_seen, guard_up;
    uint64_t health_rx_ns;
} core_t;

/* Steps 2-3 of the pipeline. */
uint16_t sequence_check(uint32_t current_session, uint32_t last_seq,
                        uint32_t session_id, uint32_t sequence_id);
/* Ordered pipeline steps 2-12, first failure wins. */
uint16_t validate_proposal(const core_t *c, const msg_command_proposal_t *p, uint64_t now_ns);
bool sensor_fresh(const core_t *c, uint64_t now_ns);

void core_init(core_t *c, const sentinel_config_t *cfg, const core_ops_t *ops,
               uint32_t session_seed, uint64_t now_ns);
void core_on_proposal(core_t *c, const msg_command_proposal_t *p, uint64_t now_ns,
                      msg_safety_decision_t *out);
void core_on_sensor(core_t *c, const msg_sensor_update_t *m, uint64_t now_ns, msg_sensor_ack_t *out);
void core_on_session_start(core_t *c, uint64_t now_ns, msg_session_reply_t *out);
void core_on_reset(core_t *c, const msg_reset_request_t *m, uint64_t now_ns, msg_reset_reply_t *out);
void core_on_tick(core_t *c, uint64_t now_ns);
void core_on_health(core_t *c, uint32_t mask, uint64_t now_ns);
void core_on_logger_lost(core_t *c, uint64_t now_ns);

/* decision_events.c */
msg_event_t core_event(const core_t *c, event_type_t type, severity_t sev, uint64_t now_ns);
void core_emit_state(core_t *c, safety_state_t from, safety_state_t to, uint64_t now_ns);
void core_emit_fault(core_t *c, event_type_t type, uint16_t fault, uint64_t now_ns);
void core_emit_decision(core_t *c, const msg_command_proposal_t *p,
                        const msg_safety_decision_t *d, uint64_t now_ns);

#endif
