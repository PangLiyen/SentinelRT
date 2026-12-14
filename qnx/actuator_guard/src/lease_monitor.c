/* Lease expiry on the guard's own monotonic clock (A-06, spec 6.2). Pure. */
#include "actuator_guard.h"

bool lease_check(guard_t *g, uint64_t now_ns)
{
    if (g->lease_state != LEASE_ACTIVE || now_ns < g->lease_expiry_ns) {
        return false;
    }
    output_zero(g);
    g->lease_state = LEASE_EXPIRED;
    g->expiries_total++;
    g->last_expiry_detect_latency_ns = now_ns - g->lease_expiry_ns;
    if (g->core_gone) {
        g->guard_state = GUARD_CORE_LOST;
    }
    return true;
}
