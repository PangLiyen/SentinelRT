/* Ordered validation pipeline, first failure wins (A-09, spec 6.3.1). Pure.
 * Step 1 (header) is checked at the IPC boundary; step 13 is in the engine. */
#include "safety_core.h"

#define REQUIRED_SERVICES (SVC_BIT(SVC_GUARD) | SVC_BIT(SVC_INGRESS))

static uint64_t age_ns(uint64_t now, uint64_t then)
{
    return now > then ? now - then : 0;
}

bool sensor_fresh(const core_t *c, uint64_t now_ns)
{
    return c->sensor.present && c->sensor.valid
        && age_ns(now_ns, c->sensor.rx_ns) <= (uint64_t)c->cfg.max_sensor_age_ms * NS_PER_MS;
}

uint16_t validate_proposal(const core_t *c, const msg_command_proposal_t *p, uint64_t now_ns)
{
    const core_policy_t *cfg = &c->cfg;
    int32_t v = p->speed_mm_s, w = p->angular_mrad_s;

    uint16_t r = sequence_check(c->session_id, c->last_seq, p->session_id, p->sequence_id); /* 2, 3 */
    if (r != RC_OK) {
        return r;
    }
    if (v < WIRE_SPEED_MIN_MM_S || v > WIRE_SPEED_MAX_MM_S || w < WIRE_ANGULAR_MIN_MRAD_S
        || w > WIRE_ANGULAR_MAX_MRAD_S || p->requested_lease_ms < WIRE_LEASE_MIN_MS
        || p->requested_lease_ms > WIRE_LEASE_MAX_MS || p->confidence_milli > WIRE_CONFIDENCE_MAX) {
        return RC_VALUE_INVALID; /* 4 */
    }
    if (age_ns(now_ns, p->ingress_rx_ns) > (uint64_t)cfg->max_proposal_age_ms * NS_PER_MS) {
        return RC_PROPOSAL_STALE; /* 5 */
    }
    if (!c->sensor.present) { /* 5b */
        return RC_SENSOR_MISSING;
    }
    if (!c->sensor.valid) {
        return RC_SENSOR_INVALID;
    }
    if (!sensor_fresh(c, now_ns)) {
        return RC_SENSOR_STALE;
    }
    if (!c->guard_up) { /* 6 */
        return RC_GUARD_UNAVAILABLE;
    }
    if (c->health_seen && (c->health_mask & REQUIRED_SERVICES) != REQUIRED_SERVICES) {
        return RC_SERVICE_UNAVAILABLE;
    }
    if (c->sm.state == SS_ESTOP_LATCHED) { /* 7 */
        return RC_ESTOP_LATCHED;
    }
    if (c->sm.state != SS_READY && c->sm.state != SS_ACTIVE) {
        return RC_STATE_NO_MOTION;
    }
    if (v < 0) { /* 8 */
        return RC_REVERSE_NOT_SUPPORTED;
    }
    if (v > cfg->max_speed_mm_s) {
        return RC_SPEED_LIMIT;
    }
    bool zero_motion = v == 0 && w == 0; /* stopping is always allowed: skip 9-12 */
    if (!zero_motion && v > c->last_approved_v) { /* 9 */
        uint64_t max_dt = (uint64_t)cfg->max_authorization_lease_ms;
        uint64_t dt_ms = c->last_approved_ns == 0 ? max_dt
                                                  : age_ns(now_ns, c->last_approved_ns) / NS_PER_MS;
        dt_ms = dt_ms < max_dt ? dt_ms : max_dt;
        if ((int64_t)(v - c->last_approved_v) * 1000
            > (int64_t)cfg->max_accel_mm_s2 * (int64_t)dt_ms) {
            return RC_ACCEL_LIMIT;
        }
    }
    if (w > cfg->max_angular_mrad_s || w < -cfg->max_angular_mrad_s) { /* 10 */
        return RC_ANGULAR_LIMIT;
    }
    if (v > 0) {
        if (c->sensor.distance_mm < cfg->hard_min_clearance_mm) { /* 11 */
            return RC_OBSTACLE_TOO_CLOSE;
        }
        int32_t worst = v > c->sensor.speed_mm_s ? v : c->sensor.speed_mm_s; /* 12 */
        if (c->sensor.distance_mm < stopping_distance_mm(worst, cfg)) {
            return RC_INSUFFICIENT_STOPPING_DISTANCE;
        }
    }
    return RC_OK;
}
