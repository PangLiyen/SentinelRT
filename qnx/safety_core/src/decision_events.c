/* Build decision, state and fault events (A-13). Pure: the emit op does the queueing. */
#include "safety_core.h"

msg_event_t core_event(const core_t *c, event_type_t type, severity_t sev, uint64_t now_ns)
{
    msg_event_t e = event_make(type, SVC_CORE, sev, now_ns);
    e.session_id = c->session_id;
    e.state_before = e.state_after = (uint16_t)c->sm.state;
    e.appl_speed = c->applied_speed;
    e.appl_ang = c->applied_ang;
    e.fault_code = c->active_fault;
    return e;
}

void core_emit_state(core_t *c, safety_state_t from, safety_state_t to, uint64_t now_ns)
{
    msg_event_t e = core_event(c, EVT_STATE_CHANGE, SEV_INFO, now_ns);
    e.state_before = (uint16_t)from;
    e.state_after = (uint16_t)to;
    c->ops.emit(c->ops.ctx, &e);
}

void core_emit_fault(core_t *c, event_type_t type, uint16_t fault, uint64_t now_ns)
{
    msg_event_t e = core_event(c, type, fault_severity((fault_code_t)fault), now_ns);
    e.fault_code = fault;
    c->ops.emit(c->ops.ctx, &e);
}

void core_emit_decision(core_t *c, const msg_command_proposal_t *p,
                        const msg_safety_decision_t *d, uint64_t now_ns)
{
    msg_event_t e = core_event(c, EVT_PROPOSAL_DECISION, d->decision ? SEV_INFO : SEV_WARNING, now_ns);
    e.reason_num = d->reason_num;
    e.sequence_id = p->sequence_id;
    e.req_speed = p->speed_mm_s;
    e.req_ang = p->angular_mrad_s;
    e.appr_speed = d->approved_speed_mm_s;
    e.appr_ang = d->approved_angular_mrad_s;
    e.authorization_id = d->authorization_id;
    e.latency_ns = d->core_decided_ns - d->core_rx_ns;
    c->ops.emit(c->ops.ctx, &e);
}
