/* Guard-side authorization checks (A-06, spec 6.2). Pure. */
#include "actuator_guard.h"

uint16_t authorization_check(const guard_t *g, int32_t pid, const msg_actuator_authorize_t *m)
{
    if (g->core_pid == 0 || pid != g->core_pid || g->core_gone) {
        return RC_AUTH_BAD_SENDER;
    }
    if (m->session_id != g->session_id || m->session_id == 0) {
        return RC_AUTH_SESSION_MISMATCH;
    }
    if (m->authorization_id <= g->last_auth_id) {
        return RC_AUTH_REUSED;
    }
    if (m->lease_ms == 0 || m->lease_ms > g->lim.max_lease_ms) {
        return RC_AUTH_LEASE_OUT_OF_RANGE;
    }
    if (m->speed_mm_s < 0 || m->speed_mm_s > g->lim.max_speed_mm_s
        || m->angular_mrad_s > g->lim.max_angular_mrad_s
        || m->angular_mrad_s < -g->lim.max_angular_mrad_s) {
        return RC_AUTH_SETPOINT_OUT_OF_RANGE;
    }
    return RC_OK;
}

uint16_t guard_authorize(guard_t *g, int32_t pid, const msg_actuator_authorize_t *m, uint64_t now_ns)
{
    uint16_t reason = authorization_check(g, pid, m);
    if (reason != RC_OK) {
        g->auth_rejects_total++;
        return reason;
    }
    g->last_auth_id = m->authorization_id;
    g->lease_expiry_ns = now_ns + (uint64_t)m->lease_ms * 1000000ull; /* replaces, never adds */
    g->lease_state = LEASE_ACTIVE;
    output_apply(g, m->speed_mm_s, m->angular_mrad_s);
    return RC_OK;
}
