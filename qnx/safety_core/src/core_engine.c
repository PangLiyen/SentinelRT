/* Core behaviour: faults, sessions, reset, timers (A-07, A-10, A-11; spec 5.3, 6.3.3). Pure. */
#include <string.h>

#include "safety_core.h"

static uint64_t age_ns(uint64_t now, uint64_t then)
{
    return now > then ? now - then : 0;
}

static void clear_motion(core_t *c)
{
    c->last_approved_v = 0;
    c->lease_until_ns = 0;
}

static sm_result_t transition(core_t *c, sm_event_t ev, uint64_t now)
{
    sm_result_t r = sm_handle(&c->sm, ev);

    if (r.revoke) {
        if (c->guard_up
            && c->ops.revoke(c->ops.ctx, c->session_id, c->active_fault)) {
            c->applied_speed = c->applied_ang = 0;
        }
        clear_motion(c);
    }
    if (r.changed) {
        core_emit_state(c, r.from, r.to, now);
    }
    return r;
}

static void raise_fault(core_t *c, fault_code_t fault, uint64_t now)
{
    severity_t sev = fault_severity(fault);

    core_emit_fault(c, EVT_FAULT_RAISED, (uint16_t)fault, now);
    if (sev == SEV_WARNING) {
        return; /* observability only */
    }
    /* A degraded fault never masks an earlier critical one. */
    if (c->active_fault == F_NONE || sev >= fault_severity((fault_code_t)c->active_fault)) {
        c->active_fault = (uint16_t)fault;
    }
    transition(c, sev == SEV_CRITICAL ? EV_FAULT_CRITICAL : EV_FAULT_DEGRADED, now);
}

static void guard_lost(core_t *c, uint64_t now)
{
    if (c->guard_up) {
        c->guard_up = false;
        c->applied_speed = c->applied_ang = 0;
        raise_fault(c, F_GUARD_LOST, now);
    }
}

static bool may_move(const core_t *c)
{
    return c->sm.state == SS_READY || c->sm.state == SS_ACTIVE;
}

static void check_imminent(core_t *c, uint64_t now)
{
    if (c->applied_speed > 0 && c->sensor.present && c->sensor.valid
        && (c->sensor.distance_mm < c->cfg.hard_min_clearance_mm
            || stopping_distance_mm(c->sensor.speed_mm_s, &c->cfg) > c->sensor.distance_mm)) {
        raise_fault(c, F_IMMINENT_COLLISION, now);
    }
}

static void check_self_test(core_t *c, uint64_t now)
{
    if (c->sm.state == SS_BOOT_SELF_TEST && c->guard_up && c->session_id != 0
        && sensor_fresh(c, now)) {
        transition(c, EV_SELFTEST_OK, now);
    }
}

void core_init(core_t *c, const sentinel_config_t *cfg, const core_ops_t *ops,
               uint32_t session_seed, uint64_t now_ns)
{
    memset(c, 0, sizeof *c);
    c->cfg = cfg->core;
    c->guard_max_lease_ms = (uint32_t)cfg->guard.max_lease_ms;
    c->health_timeout_ns = 3ull * (uint64_t)cfg->health.heartbeat_period_ms * NS_PER_MS;
    c->ops = *ops;
    c->sm.state = c->sm.prev = SS_BOOT_SELF_TEST;
    c->last_auth_id = now_ns; /* monotonic clock: a restarted core starts higher */
    c->session_id = 0;
    c->last_seq = session_seed; /* holds the seed until the first session */
}

void core_on_session_start(core_t *c, uint64_t now_ns, msg_session_reply_t *out)
{
    static const uint32_t STEP = 1;
    msg_actuator_ack_t ack;

    memset(out, 0, sizeof *out);
    out->safety_state = (uint16_t)c->sm.state;
    if (c->sm.state == SS_ESTOP_LATCHED) {
        out->reason_num = RC_ESTOP_LATCHED;
        return;
    }
    if (c->sm.state != SS_BOOT_SELF_TEST && c->sm.state != SS_READY && c->sm.state != SS_DEGRADED) {
        out->reason_num = RC_STATE_NO_MOTION;
        return;
    }
    uint32_t id = (c->session_id != 0 ? c->session_id : c->last_seq) + STEP;
    id = id != 0 ? id : 1;
    if (!c->guard_up || !c->ops.hello(c->ops.ctx, id, &ack) || !ack.accepted) {
        out->reason_num = RC_GUARD_UNAVAILABLE;
        return;
    }
    c->session_id = id; /* assigned here, never by the host */
    c->last_seq = 0;
    memset(&c->sensor, 0, sizeof c->sensor);
    c->applied_speed = c->applied_ang = 0;
    c->last_approved_ns = 0;
    c->last_proposal_ns = now_ns;
    clear_motion(c);
    out->session_id = id;
    msg_event_t e = core_event(c, EVT_SESSION_STARTED, SEV_INFO, now_ns);
    c->ops.emit(c->ops.ctx, &e);
}

void core_on_sensor(core_t *c, const msg_sensor_update_t *m, uint64_t now_ns, msg_sensor_ack_t *out)
{
    memset(out, 0, sizeof *out);
    if (c->session_id == 0 || m->session_id != c->session_id) {
        out->reason_num = RC_SESSION_INVALID;
    } else if (c->sensor.present && m->sensor_seq <= c->sensor.seq) {
        out->reason_num = RC_SEQ_OUT_OF_ORDER; /* old data must not refresh the sensor age */
    } else {
        c->sensor.present = true;
        c->sensor.valid = m->sensor_valid != 0;
        c->sensor.distance_mm = m->obstacle_distance_mm;
        c->sensor.speed_mm_s = m->current_speed_mm_s;
        c->sensor.angular_mrad_s = m->current_angular_mrad_s;
        c->sensor.seq = m->sensor_seq;
        c->sensor.rx_ns = m->ingress_rx_ns;
        if (!c->sensor.valid && may_move(c)) {
            raise_fault(c, F_SENSOR_INVALID, now_ns);
        }
        check_imminent(c, now_ns);
        check_self_test(c, now_ns);
    }
    out->safety_state = (uint16_t)c->sm.state;
}

void core_on_proposal(core_t *c, const msg_command_proposal_t *p, uint64_t now_ns,
                      msg_safety_decision_t *out)
{
    memset(out, 0, sizeof *out);
    out->sequence_id = p->sequence_id;
    out->core_rx_ns = now_ns;

    uint16_t reason = validate_proposal(c, p, now_ns);
    if (reason != RC_SESSION_INVALID && reason != RC_SEQ_DUPLICATE && reason != RC_SEQ_OUT_OF_ORDER) {
        c->last_seq = p->sequence_id; /* consumed, even if rejected later */
        c->last_proposal_ns = now_ns;
    }
    if (reason == RC_OK) { /* step 13 */
        msg_actuator_authorize_t a;
        msg_actuator_ack_t ack;
        memset(&a, 0, sizeof a);
        msg_hdr_init(&a.hdr, MSG_ACTUATOR_AUTHORIZE, sizeof a);
        a.session_id = c->session_id;
        a.proposal_seq = p->sequence_id;
        a.authorization_id = auth_next(&c->last_auth_id);
        a.speed_mm_s = p->speed_mm_s;
        a.angular_mrad_s = p->angular_mrad_s;
        a.lease_ms = lease_clamp(p->requested_lease_ms,
                                 (uint32_t)c->cfg.max_authorization_lease_ms, c->guard_max_lease_ms);
        if (!c->ops.authorize(c->ops.ctx, &a, &ack)) {
            reason = RC_GUARD_UNAVAILABLE;
            guard_lost(c, now_ns);
        } else if (!ack.accepted) {
            reason = RC_GUARD_REJECTED;
            out->guard_reason_num = ack.reason_num;
            msg_event_t e = core_event(c, EVT_AUTH_REJECTED_BY_GUARD, SEV_CRITICAL, now_ns);
            e.reason_num = ack.reason_num;
            e.authorization_id = a.authorization_id;
            c->ops.emit(c->ops.ctx, &e);
            raise_fault(c, F_GUARD_UNEXPECTED_REJECT, now_ns);
        } else {
            out->decision = 1;
            out->approved_speed_mm_s = c->last_approved_v = c->applied_speed = a.speed_mm_s;
            out->approved_angular_mrad_s = c->applied_ang = a.angular_mrad_s;
            out->authorization_id = a.authorization_id;
            out->lease_ms = a.lease_ms;
            c->last_approved_ns = now_ns;
            c->lease_until_ns = now_ns + (uint64_t)a.lease_ms * NS_PER_MS;
            msg_event_t e = core_event(c, EVT_AUTH_ISSUED, SEV_INFO, now_ns);
            e.authorization_id = a.authorization_id;
            e.sequence_id = p->sequence_id;
            e.latency_ns = age_ns(ack.guard_applied_ns, ack.guard_rx_ns);
            c->ops.emit(c->ops.ctx, &e);
        }
    }
    out->reason_num = reason;
    out->core_decided_ns = c->ops.clock(c->ops.ctx);
    if (out->decision) {
        bool moving = out->approved_speed_mm_s != 0 || out->approved_angular_mrad_s != 0;
        transition(c, moving ? EV_APPROVED_NONZERO : EV_IDLE, now_ns);
    }
    out->safety_state = (uint16_t)c->sm.state;
    core_emit_decision(c, p, out, now_ns);
}

static uint16_t recovery_checks(core_t *c, uint64_t now)
{
    msg_actuator_status_t st;
    uint32_t required = SVC_BIT(SVC_GUARD) | SVC_BIT(SVC_INGRESS);

    if (!c->guard_up || !c->ops.status(c->ops.ctx, &st)) { /* live reply, never cached */
        return RC_RESET_SERVICE_MISSING;
    }
    if (c->health_seen && ((c->health_mask & required) != required
                           || age_ns(now, c->health_rx_ns) > c->health_timeout_ns)) {
        return RC_RESET_SERVICE_MISSING;
    }
    if (c->sensor.present && !c->sensor.valid) {
        return RC_RESET_FAULT_PRESENT;
    }
    if (!sensor_fresh(c, now)) {
        return RC_RESET_SENSOR_NOT_FRESH;
    }
    if (c->active_fault == F_CONFIG_INVALID
        || (c->active_fault == F_IMMINENT_COLLISION
            && (c->sensor.speed_mm_s != 0
                || c->sensor.distance_mm < c->cfg.hard_min_clearance_mm))
        || (c->active_fault == F_PLANNER_TIMEOUT
            && age_ns(now, c->last_proposal_ns)
                > (uint64_t)c->cfg.planner_timeout_ms * NS_PER_MS)) {
        return RC_RESET_FAULT_PRESENT;
    }
    if (st.applied_speed_mm_s != 0 || st.applied_angular_mrad_s != 0) {
        return RC_RESET_ACTUATOR_NOT_ZERO;
    }
    return RC_OK;
}

void core_on_reset(core_t *c, const msg_reset_request_t *m, uint64_t now_ns, msg_reset_reply_t *out)
{
    uint16_t reason;

    memset(out, 0, sizeof *out);
    out->request_id = m->request_id;
    if (c->session_id == 0 || m->session_id != c->session_id) {
        reason = RC_SESSION_INVALID;
    } else {
        sm_result_t r = transition(c, EV_RESET_REQUEST, now_ns);
        reason = r.reason;
        if (r.changed) {
            reason = recovery_checks(c, now_ns);
            transition(c, reason == RC_OK ? EV_RECOVERY_PASS : EV_RECOVERY_FAIL, now_ns);
            if (reason == RC_OK) {
                core_emit_fault(c, EVT_FAULT_CLEARED, c->active_fault, now_ns);
                c->active_fault = F_NONE;
                c->last_seq = 0; /* new sequence baseline */
                c->last_approved_ns = 0;
                clear_motion(c);
            }
        }
    }
    out->accepted = reason == RC_OK;
    out->reason_num = reason;
    out->safety_state = (uint16_t)c->sm.state;
    msg_event_t e = core_event(c, EVT_RESET_RESULT, out->accepted ? SEV_INFO : SEV_WARNING, now_ns);
    e.reason_num = reason;
    c->ops.emit(c->ops.ctx, &e);
}

void core_on_tick(core_t *c, uint64_t now_ns)
{
    msg_actuator_status_t st;
    msg_actuator_ack_t ack;

    if (c->guard_up) {
        if (c->ops.status(c->ops.ctx, &st)) {
            c->applied_speed = st.applied_speed_mm_s;
            c->applied_ang = st.applied_angular_mrad_s;
        } else {
            guard_lost(c, now_ns);
        }
    } else if (c->ops.hello(c->ops.ctx, c->session_id, &ack) && ack.accepted) {
        c->guard_up = true;
        c->applied_speed = c->applied_ang = 0;
    }
    if (c->lease_until_ns != 0 && now_ns >= c->lease_until_ns) {
        c->last_approved_v = 0; /* output has lapsed: ramp from standstill again */
    }
    if (c->health_seen && may_move(c) && age_ns(now_ns, c->health_rx_ns) > c->health_timeout_ns) {
        raise_fault(c, F_HEALTH_MONITOR_LOST, now_ns);
    }
    if (may_move(c) && c->sensor.present
        && age_ns(now_ns, c->sensor.rx_ns) > (uint64_t)c->cfg.max_sensor_age_ms * NS_PER_MS) {
        raise_fault(c, F_SENSOR_STALE, now_ns);
    }
    check_imminent(c, now_ns);
    if (c->sm.state == SS_ACTIVE) {
        if (age_ns(now_ns, c->last_proposal_ns)
            >= (uint64_t)c->cfg.planner_timeout_ms * NS_PER_MS) {
            raise_fault(c, F_PLANNER_TIMEOUT, now_ns);
        } else if (c->applied_speed == 0 && c->applied_ang == 0 && now_ns >= c->lease_until_ns
                   && c->last_proposal_ns >= c->lease_until_ns) {
            /* Planner still talking but nothing is authorized. A silent planner stays ACTIVE
             * until the timeout above turns it into DEGRADED. */
            transition(c, EV_IDLE, now_ns);
        }
    }
    check_self_test(c, now_ns);
}

void core_on_health(core_t *c, uint32_t mask, uint64_t now_ns)
{
    uint32_t lost = c->health_seen ? c->health_mask & ~mask : 0;
    bool changed = !c->health_seen || mask != c->health_mask;

    c->health_seen = true;
    c->health_mask = mask;
    c->health_rx_ns = now_ns;
    if (changed) {
        msg_event_t e = core_event(c, EVT_SERVICE_HEALTH, SEV_INFO, now_ns);
        e.service_mask = (uint16_t)mask;
        c->ops.emit(c->ops.ctx, &e);
    }
    if (lost & SVC_BIT(SVC_GUARD)) {
        c->guard_up = false;
        c->applied_speed = c->applied_ang = 0;
        raise_fault(c, F_GUARD_LOST, now_ns);
    }
    if (lost & SVC_BIT(SVC_INGRESS)) {
        raise_fault(c, F_INGRESS_LOST, now_ns);
    }
    if (lost & SVC_BIT(SVC_LOGGER)) {
        core_on_logger_lost(c, now_ns);
    }
}

void core_on_logger_lost(core_t *c, uint64_t now_ns)
{
    c->logger_lost_count++;
    raise_fault(c, F_LOGGER_LOST, now_ns); /* warning: no state change */
}
