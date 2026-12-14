/* Actuator guard state and pure interfaces (spec 6.2). */
#ifndef SENTINEL_ACTUATOR_GUARD_H
#define SENTINEL_ACTUATOR_GUARD_H

#include <stdbool.h>
#include <stdint.h>

#include "sentinel/message_types.h"
#include "sentinel/reason_codes.h"
#include "sentinel/ring.h"

typedef struct {
    int32_t max_speed_mm_s, max_angular_mrad_s;
    uint32_t max_lease_ms;
} guard_limits_t;

typedef struct {
    guard_limits_t lim;
    int32_t  core_pid;              /* locked by MSG_CORE_HELLO, 0 = none */
    int32_t  core_scoid;
    bool     core_gone;             /* disconnect pulse seen */
    uint32_t session_id;
    uint64_t last_auth_id;
    int32_t  applied_speed, applied_ang; /* the virtual actuator */
    uint64_t lease_expiry_ns;       /* guard's own clock */
    uint16_t lease_state, guard_state;
    uint32_t status_seq, expiries_total, auth_rejects_total;
    uint64_t last_expiry_detect_latency_ns;
} guard_t;

void guard_init(guard_t *g, const guard_limits_t *lim);
/* Each returns RC_OK or the AUTH_* reason. */
uint16_t guard_core_hello(guard_t *g, int32_t pid, int32_t scoid, uint32_t session_id);
uint16_t authorization_check(const guard_t *g, int32_t pid, const msg_actuator_authorize_t *m);
uint16_t guard_authorize(guard_t *g, int32_t pid, const msg_actuator_authorize_t *m, uint64_t now_ns);
uint16_t guard_revoke(guard_t *g, int32_t pid);
void guard_core_disconnected(guard_t *g, int32_t scoid, bool fast_stop);
/* True if the lease expired during this call. */
bool lease_check(guard_t *g, uint64_t now_ns);
void output_apply(guard_t *g, int32_t speed, int32_t ang);
void output_zero(guard_t *g);
void guard_status(guard_t *g, uint64_t now_ns, msg_actuator_status_t *out);
void guard_emit(ring_t *ring, const guard_t *g, event_type_t type, severity_t sev, uint64_t now_ns,
                uint16_t reason, uint16_t fault, uint64_t auth_id, uint64_t latency_ns);

#endif
