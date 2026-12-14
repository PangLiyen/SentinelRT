/* Virtual actuator state, zero by default; core lock and status (A-06, spec 6.2). Pure. */
#include <string.h>

#include "actuator_guard.h"

void output_apply(guard_t *g, int32_t speed, int32_t ang)
{
    g->applied_speed = speed;
    g->applied_ang = ang;
}

void output_zero(guard_t *g)
{
    output_apply(g, 0, 0);
}

void guard_init(guard_t *g, const guard_limits_t *lim)
{
    memset(g, 0, sizeof *g);
    g->lim = *lim;
    g->lease_state = LEASE_NONE;
    g->guard_state = GUARD_OK;
    output_zero(g);
}

uint16_t guard_core_hello(guard_t *g, int32_t pid, int32_t scoid, uint32_t session_id)
{
    bool same_core = g->core_pid == pid && !g->core_gone;

    if (!same_core) {
        /* A different core may take over only once the old one is gone and output is zero. */
        bool free_slot = g->core_pid == 0
            || (g->core_gone && g->applied_speed == 0 && g->applied_ang == 0);
        if (!free_slot) {
            return RC_AUTH_BAD_SENDER;
        }
    }
    if (!same_core || g->session_id != session_id) {
        output_zero(g);
        g->lease_state = LEASE_NONE;
    }
    g->core_pid = pid;
    g->core_scoid = scoid;
    g->core_gone = false;
    g->guard_state = GUARD_OK;
    g->session_id = session_id;
    return RC_OK;
}

uint16_t guard_revoke(guard_t *g, int32_t pid)
{
    if (g->core_pid == 0 || pid != g->core_pid || g->core_gone) {
        g->auth_rejects_total++;
        return RC_AUTH_BAD_SENDER;
    }
    output_zero(g);
    g->lease_state = LEASE_REVOKED;
    return RC_OK;
}

void guard_core_disconnected(guard_t *g, int32_t scoid, bool fast_stop)
{
    if (g->core_pid == 0 || scoid != g->core_scoid) {
        return;
    }
    g->core_gone = true;
    if (fast_stop && g->lease_state == LEASE_ACTIVE) {
        output_zero(g);
        g->lease_state = LEASE_REVOKED;
    }
    if (g->lease_state != LEASE_ACTIVE) {
        output_zero(g);
        g->guard_state = GUARD_CORE_LOST;
    }
}

void guard_status(guard_t *g, uint64_t now_ns, msg_actuator_status_t *out)
{
    memset(out, 0, sizeof *out);
    out->status_seq = ++g->status_seq;
    out->guard_state = g->guard_state;
    out->lease_state = g->lease_state;
    out->authorization_id = g->last_auth_id;
    out->applied_speed_mm_s = g->applied_speed;
    out->applied_angular_mrad_s = g->applied_ang;
    if (g->lease_state == LEASE_ACTIVE && g->lease_expiry_ns > now_ns) {
        out->lease_remaining_ms = (uint32_t)((g->lease_expiry_ns - now_ns) / 1000000ull);
    }
    out->expiries_total = g->expiries_total;
    out->auth_rejects_total = g->auth_rejects_total;
    out->last_expiry_detect_latency_ns = g->last_expiry_detect_latency_ns;
}
