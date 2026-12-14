/* Build guard events and push to the ring (A-13). Never blocks. */
#include "actuator_guard.h"
#include "sentinel/event.h"

void guard_emit(ring_t *ring, const guard_t *g, event_type_t type, severity_t sev, uint64_t now_ns,
                uint16_t reason, uint16_t fault, uint64_t auth_id, uint64_t latency_ns)
{
    msg_event_t e = event_make(type, SVC_GUARD, sev, now_ns);
    e.reason_num = reason;
    e.fault_code = fault;
    e.session_id = g->session_id;
    e.authorization_id = auth_id;
    e.appl_speed = g->applied_speed;
    e.appl_ang = g->applied_ang;
    e.latency_ns = latency_ns;
    ring_push_nonblocking(ring, &e);
}
