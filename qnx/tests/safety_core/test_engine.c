/* UT-VAL (one test per pipeline step) and engine behaviour against a fake guard. */
#include <string.h>

#include "safety_core.h"
#include "test_util.h"

#define MS NS_PER_MS

static struct {
    bool down, reject;
    int32_t speed, ang;
    int revokes, events, faults;
    uint16_t last_fault;
    uint64_t now;
} g;

static core_t c;
static uint32_t seq_no, sensor_no;

static bool f_hello(void *x, uint32_t s, msg_actuator_ack_t *a)
{
    (void)x;
    (void)s;
    memset(a, 0, sizeof *a);
    a->accepted = 1;
    g.speed = g.ang = 0;
    return !g.down;
}

static bool f_auth(void *x, const msg_actuator_authorize_t *m, msg_actuator_ack_t *a)
{
    (void)x;
    memset(a, 0, sizeof *a);
    a->accepted = !g.reject;
    a->reason_num = g.reject ? RC_AUTH_REUSED : RC_OK;
    if (!g.reject && !g.down) {
        g.speed = m->speed_mm_s;
        g.ang = m->angular_mrad_s;
    }
    return !g.down;
}

static bool f_revoke(void *x, uint32_t s, uint16_t r)
{
    (void)x;
    (void)s;
    (void)r;
    g.revokes++;
    g.speed = g.ang = 0;
    return !g.down;
}

static bool f_status(void *x, msg_actuator_status_t *st)
{
    (void)x;
    memset(st, 0, sizeof *st);
    st->applied_speed_mm_s = g.speed;
    st->applied_angular_mrad_s = g.ang;
    return !g.down;
}

static void f_emit(void *x, const msg_event_t *e)
{
    (void)x;
    g.events++;
    if (e->event_type == EVT_FAULT_RAISED) {
        g.faults++;
        g.last_fault = e->fault_code;
    }
}

static uint64_t f_clock(void *x)
{
    (void)x;
    return g.now;
}

static void sensor(int32_t distance, int32_t speed, bool valid)
{
    msg_sensor_update_t m = {0};
    msg_sensor_ack_t a;
    m.session_id = c.session_id;
    m.sensor_seq = ++sensor_no;
    m.obstacle_distance_mm = distance;
    m.current_speed_mm_s = speed;
    m.sensor_valid = valid;
    m.ingress_rx_ns = g.now;
    core_on_sensor(&c, &m, g.now, &a);
}

static msg_command_proposal_t prop(int32_t v, int32_t w)
{
    msg_command_proposal_t p = {0};
    p.session_id = c.session_id;
    p.sequence_id = ++seq_no;
    p.speed_mm_s = v;
    p.angular_mrad_s = w;
    p.requested_lease_ms = 150;
    p.ingress_rx_ns = g.now;
    return p;
}

static uint16_t send(msg_command_proposal_t p)
{
    msg_safety_decision_t d;
    core_on_proposal(&c, &p, g.now, &d);
    return d.reason_num;
}

static void start(void)
{
    static const core_ops_t ops = {f_hello, f_auth, f_revoke, f_status, f_emit, f_clock, NULL};
    sentinel_config_t cfg = {
        .core = {1200, 800, 1500, 1500, 150, 100, 200, 300, 400, 150, 250},
        .guard = {1500, 2000, 250, 10, false},
        .health = {100, 300},
    };
    msg_session_reply_t s;

    memset(&g, 0, sizeof g);
    seq_no = sensor_no = 0;
    g.now = 1000 * MS;
    core_init(&c, &cfg, &ops, 41, g.now);
    core_on_tick(&c, g.now);
    core_on_session_start(&c, g.now, &s);
    CHECK_EQ(s.session_id, 42u);
    CHECK_EQ(c.sm.state, SS_BOOT_SELF_TEST);
    sensor(20000, 0, true);
    CHECK_EQ(c.sm.state, SS_READY);
}

static void advance(unsigned ms, int32_t distance)
{
    for (unsigned t = 0; t < ms; t += 10) {
        g.now += 10 * MS;
        if (t % 50 == 0 && distance >= 0) {
            sensor(distance, g.speed, true);
        }
        core_on_tick(&c, g.now);
    }
}

static uint16_t reset(void)
{
    msg_reset_request_t m = {.session_id = c.session_id, .request_id = 9};
    msg_reset_reply_t r;
    core_on_reset(&c, &m, g.now, &r);
    CHECK_EQ(r.accepted, r.reason_num == RC_OK);
    return r.reason_num;
}

static void approves_and_activates(void)
{
    start();
    CHECK_EQ(send(prop(100, 0)), RC_OK);
    CHECK_EQ(c.sm.state, SS_ACTIVE);
    CHECK_EQ(g.speed, 100);
    CHECK_EQ(send(prop(0, 0)), RC_OK);
    CHECK_EQ(c.sm.state, SS_READY);
}

static void val_each_step(void)
{
    msg_command_proposal_t p;
    start();
    p = prop(100, 0); p.session_id++;
    CHECK_EQ(send(p), RC_SESSION_INVALID);
    p = prop(100, 0);
    CHECK_EQ(send(p), RC_OK);
    CHECK_EQ(send(p), RC_SEQ_DUPLICATE);
    p.sequence_id--;
    CHECK_EQ(send(p), RC_SEQ_OUT_OF_ORDER);
    p = prop(100, 0); p.speed_mm_s = 6000;
    CHECK_EQ(send(p), RC_VALUE_INVALID);
    p = prop(100, 0); p.ingress_rx_ns = g.now - 101 * MS;
    CHECK_EQ(send(p), RC_PROPOSAL_STALE);
    CHECK_EQ(send(prop(-1, 0)), RC_REVERSE_NOT_SUPPORTED);
    CHECK_EQ(send(prop(1201, 0)), RC_SPEED_LIMIT);
    CHECK_EQ(send(prop(900, 0)), RC_ACCEL_LIMIT);
    CHECK_EQ(send(prop(100, 1501)), RC_ANGULAR_LIMIT);
    CHECK_EQ(send(prop(50, -1501)), RC_ANGULAR_LIMIT);
    sensor(249, 0, true);
    CHECK_EQ(c.sm.state, SS_ESTOP_LATCHED); /* moving with clearance below the hard minimum */

    start();
    sensor(249, 0, true);
    CHECK_EQ(send(prop(100, 0)), RC_OBSTACLE_TOO_CLOSE);
    CHECK_EQ(send(prop(0, 500)), RC_OK);
    start();
    sensor(300, 0, true);
    CHECK_EQ(send(prop(100, 0)), RC_OK);    /* needs 194 mm */
    g.now += 200 * MS;
    sensor(270, 0, true);                   /* 260 mm/s needs 277 mm */
    CHECK_EQ(send(prop(260, 0)), RC_INSUFFICIENT_STOPPING_DISTANCE);
}

static void val_sensor_guard_service_state(void)
{
    start();
    c.sensor.present = false;
    CHECK_EQ(send(prop(10, 0)), RC_SENSOR_MISSING);
    start();
    c.sensor.valid = false;
    CHECK_EQ(send(prop(10, 0)), RC_SENSOR_INVALID);
    start();
    g.now += 151 * MS;
    CHECK_EQ(send(prop(10, 0)), RC_SENSOR_STALE);
    start();
    c.guard_up = false;
    CHECK_EQ(send(prop(10, 0)), RC_GUARD_UNAVAILABLE);
    start();
    core_on_health(&c, SVC_BIT(SVC_GUARD), g.now);
    CHECK_EQ(send(prop(10, 0)), RC_SERVICE_UNAVAILABLE);
    start();
    c.sm.state = SS_DEGRADED;
    CHECK_EQ(send(prop(10, 0)), RC_STATE_NO_MOTION);
    c.sm.state = SS_ESTOP_LATCHED;
    CHECK_EQ(send(prop(10, 0)), RC_ESTOP_LATCHED);
}

static void val_order(void)
{
    start();
    msg_command_proposal_t p = prop(100, 0);
    CHECK_EQ(send(p), RC_OK);
    p.speed_mm_s = 5000; /* fails step 3 and step 8 */
    CHECK_EQ(send(p), RC_SEQ_DUPLICATE);
}

static void sensor_stale_degrades_and_resets(void)
{
    start();
    CHECK_EQ(send(prop(100, 0)), RC_OK);
    advance(200, -1);
    CHECK_EQ(c.sm.state, SS_DEGRADED);
    CHECK_EQ(c.active_fault, F_SENSOR_STALE);
    CHECK_EQ(g.speed, 0);
    CHECK_EQ(reset(), RC_RESET_SENSOR_NOT_FRESH);
    CHECK_EQ(c.sm.state, SS_DEGRADED);
    sensor(20000, 0, true);
    CHECK_EQ(reset(), RC_OK);
    CHECK_EQ(c.sm.state, SS_READY);
    CHECK_EQ(c.last_seq, 0u);
    CHECK_EQ(reset(), RC_RESET_NOT_ALLOWED_IN_STATE);
}

static void invalid_sensor_is_fault_present(void)
{
    start();
    sensor(20000, 0, false);
    CHECK_EQ(c.sm.state, SS_DEGRADED);
    CHECK_EQ(reset(), RC_RESET_FAULT_PRESENT);
}

static void planner_timeout(void)
{
    start();
    CHECK_EQ(send(prop(100, 0)), RC_OK);
    advance(200, 20000);
    g.speed = 0; /* guard lease expired */
    advance(50, 20000);
    CHECK_EQ(c.sm.state, SS_ACTIVE);
    advance(100, 20000);
    CHECK_EQ(c.sm.state, SS_DEGRADED);
    CHECK_EQ(c.active_fault, F_PLANNER_TIMEOUT);
    CHECK_EQ(reset(), RC_RESET_FAULT_PRESENT);
    CHECK_EQ(send(prop(100, 0)), RC_STATE_NO_MOTION);
    CHECK_EQ(reset(), RC_OK);
}

static void rejected_planner_returns_ready(void)
{
    start();
    CHECK_EQ(send(prop(100, 0)), RC_OK);
    advance(160, 20000);
    g.speed = 0;
    CHECK_EQ(send(prop(1300, 0)), RC_SPEED_LIMIT);
    advance(10, 20000);
    CHECK_EQ(c.sm.state, SS_READY);
}

static void guard_lost_and_back(void)
{
    start();
    g.down = true;
    advance(10, 20000);
    CHECK_EQ(c.sm.state, SS_ESTOP_LATCHED);
    CHECK_EQ(c.active_fault, F_GUARD_LOST);
    CHECK_EQ(reset(), RC_RESET_SERVICE_MISSING);
    CHECK_EQ(c.sm.state, SS_ESTOP_LATCHED);
    g.down = false;
    advance(20, 20000);
    g.speed = 5;
    CHECK_EQ(reset(), RC_RESET_ACTUATOR_NOT_ZERO);
    g.speed = 0;
    CHECK_EQ(reset(), RC_OK);
}

static void guard_unexpected_reject(void)
{
    start();
    g.reject = true;
    CHECK_EQ(send(prop(100, 0)), RC_GUARD_REJECTED);
    CHECK_EQ(c.sm.state, SS_ESTOP_LATCHED);
    CHECK_EQ(c.active_fault, F_GUARD_UNEXPECTED_REJECT);
}

static void imminent_collision(void)
{
    start();
    CHECK_EQ(send(prop(150, 0)), RC_OK);
    sensor(220, 150, true);
    CHECK_EQ(c.sm.state, SS_ESTOP_LATCHED);
    CHECK_EQ(c.active_fault, F_IMMINENT_COLLISION);
    CHECK_EQ(g.speed, 0);
    sensor(220, 0, true);
    CHECK_EQ(reset(), RC_RESET_FAULT_PRESENT);
    sensor(2000, 0, true);
    CHECK_EQ(reset(), RC_OK);
}

static void health_and_logger(void)
{
    uint32_t all = SVC_BIT(SVC_GUARD) | SVC_BIT(SVC_INGRESS) | SVC_BIT(SVC_LOGGER);
    start();
    core_on_health(&c, all, g.now);
    core_on_health(&c, all & ~SVC_BIT(SVC_LOGGER), g.now);
    CHECK_EQ(c.sm.state, SS_READY);
    CHECK_EQ(c.logger_lost_count, 1u);
    core_on_health(&c, SVC_BIT(SVC_GUARD), g.now);
    CHECK_EQ(c.active_fault, F_INGRESS_LOST);
    CHECK_EQ(c.sm.state, SS_DEGRADED);

    start();
    core_on_health(&c, all, g.now);
    advance(320, 20000);
    CHECK_EQ(c.active_fault, F_HEALTH_MONITOR_LOST);
}

static void session_rules(void)
{
    msg_session_reply_t s;
    start();
    CHECK_EQ(send(prop(100, 0)), RC_OK);
    core_on_session_start(&c, g.now, &s);
    CHECK_EQ(s.session_id, 0u);
    CHECK_EQ(s.reason_num, RC_STATE_NO_MOTION);
    CHECK_EQ(send(prop(0, 0)), RC_OK);
    core_on_session_start(&c, g.now, &s);
    CHECK_EQ(s.session_id, 43u);
}

int main(void)
{
    RUN(approves_and_activates);
    RUN(val_each_step);
    RUN(val_sensor_guard_service_state);
    RUN(val_order);
    RUN(sensor_stale_degrades_and_resets);
    RUN(invalid_sensor_is_fault_present);
    RUN(planner_timeout);
    RUN(rejected_planner_returns_ready);
    RUN(guard_lost_and_back);
    RUN(guard_unexpected_reject);
    RUN(imminent_collision);
    RUN(health_and_logger);
    RUN(session_rules);
    return test_failures ? 1 : 0;
}
