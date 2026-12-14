/* UT-GUARD-01..10. */
#include "actuator_guard.h"
#include "test_util.h"

#define MS 1000000ull
#define PID 100

static guard_t g;

static void setup(void)
{
    guard_limits_t lim = {1500, 2000, 250};
    guard_init(&g, &lim);
    CHECK_EQ(guard_core_hello(&g, PID, 7, 1), RC_OK);
}

static msg_actuator_authorize_t auth(uint64_t id, int32_t speed, uint32_t lease)
{
    msg_actuator_authorize_t a = {0};
    a.session_id = 1;
    a.authorization_id = id;
    a.speed_mm_s = speed;
    a.lease_ms = lease;
    return a;
}

static uint16_t send(int32_t pid, msg_actuator_authorize_t a, uint64_t now)
{
    return guard_authorize(&g, pid, &a, now);
}

static void ut01_zero_on_start(void)
{
    setup();
    CHECK_EQ(g.applied_speed, 0);
    CHECK_EQ(g.lease_state, LEASE_NONE);
}

static void ut02_bad_sender(void)
{
    setup();
    CHECK_EQ(send(PID + 1, auth(1, 100, 100), 0), RC_AUTH_BAD_SENDER);
    CHECK_EQ(g.applied_speed, 0);
    CHECK_EQ(g.auth_rejects_total, 1u);
}

static void ut03_session_mismatch(void)
{
    setup();
    msg_actuator_authorize_t a = auth(1, 100, 100);
    a.session_id = 2;
    CHECK_EQ(send(PID, a, 0), RC_AUTH_SESSION_MISMATCH);
}

static void ut04_reused_id(void)
{
    setup();
    CHECK_EQ(send(PID, auth(5, 100, 100), 0), RC_OK);
    CHECK_EQ(send(PID, auth(5, 100, 100), 1), RC_AUTH_REUSED);
    CHECK_EQ(send(PID, auth(4, 100, 100), 1), RC_AUTH_REUSED);
}

static void ut05_lease_range(void)
{
    setup();
    CHECK_EQ(send(PID, auth(1, 100, 0), 0), RC_AUTH_LEASE_OUT_OF_RANGE);
    CHECK_EQ(send(PID, auth(1, 100, 251), 0), RC_AUTH_LEASE_OUT_OF_RANGE);
    CHECK_EQ(send(PID, auth(1, 100, 250), 0), RC_OK);
}

static void ut06_setpoint_range(void)
{
    setup();
    CHECK_EQ(send(PID, auth(1, -1, 100), 0), RC_AUTH_SETPOINT_OUT_OF_RANGE);
    CHECK_EQ(send(PID, auth(1, 1501, 100), 0), RC_AUTH_SETPOINT_OUT_OF_RANGE);
    msg_actuator_authorize_t a = auth(1, 100, 100);
    a.angular_mrad_s = -2001;
    CHECK_EQ(send(PID, a, 0), RC_AUTH_SETPOINT_OUT_OF_RANGE);
    a.angular_mrad_s = INT32_MIN;
    CHECK_EQ(send(PID, a, 0), RC_AUTH_SETPOINT_OUT_OF_RANGE);
}

static void ut07_expiry_boundary(void)
{
    setup();
    CHECK_EQ(send(PID, auth(1, 500, 200), 1000 * MS), RC_OK);
    CHECK(!lease_check(&g, 1200 * MS - 1));
    CHECK_EQ(g.applied_speed, 500);
    CHECK(lease_check(&g, 1200 * MS));
    CHECK_EQ(g.applied_speed, 0);
    CHECK_EQ(g.lease_state, LEASE_EXPIRED);
    CHECK_EQ(g.expiries_total, 1u);
    CHECK(!lease_check(&g, 1300 * MS));
}

static void ut08_replace_not_extend(void)
{
    setup();
    CHECK_EQ(send(PID, auth(1, 500, 200), 0), RC_OK);
    CHECK_EQ(send(PID, auth(2, 500, 50), 10 * MS), RC_OK);
    CHECK(lease_check(&g, 60 * MS));
}

static void ut09_revoke(void)
{
    setup();
    CHECK_EQ(send(PID, auth(1, 500, 200), 0), RC_OK);
    CHECK_EQ(guard_revoke(&g, PID + 1), RC_AUTH_BAD_SENDER);
    CHECK_EQ(g.applied_speed, 500);
    CHECK_EQ(guard_revoke(&g, PID), RC_OK);
    CHECK_EQ(g.applied_speed, 0);
    CHECK_EQ(g.lease_state, LEASE_REVOKED);
}

static void ut10_core_loss_and_takeover(void)
{
    setup();
    CHECK_EQ(guard_core_hello(&g, 200, 8, 0), RC_AUTH_BAD_SENDER); /* old core alive */
    CHECK_EQ(send(PID, auth(1, 500, 200), 0), RC_OK);
    guard_core_disconnected(&g, 99, false); /* someone else */
    CHECK(!g.core_gone);
    guard_core_disconnected(&g, 7, false);  /* lease-only: keeps running until expiry */
    CHECK_EQ(g.applied_speed, 500);
    CHECK_EQ(guard_core_hello(&g, 200, 8, 0), RC_AUTH_BAD_SENDER); /* output not zero */
    CHECK(lease_check(&g, 200 * MS));
    CHECK_EQ(g.guard_state, GUARD_CORE_LOST);
    CHECK_EQ(guard_core_hello(&g, 200, 8, 0), RC_OK);
    CHECK_EQ(g.guard_state, GUARD_OK);

    setup();
    CHECK_EQ(send(PID, auth(1, 500, 200), 0), RC_OK);
    guard_core_disconnected(&g, 7, true);   /* fast stop */
    CHECK_EQ(g.applied_speed, 0);
    CHECK_EQ(g.guard_state, GUARD_CORE_LOST);
}

int main(void)
{
    RUN(ut01_zero_on_start);
    RUN(ut02_bad_sender);
    RUN(ut03_session_mismatch);
    RUN(ut04_reused_id);
    RUN(ut05_lease_range);
    RUN(ut06_setpoint_range);
    RUN(ut07_expiry_boundary);
    RUN(ut08_replace_not_extend);
    RUN(ut09_revoke);
    RUN(ut10_core_loss_and_takeover);
    return test_failures ? 1 : 0;
}
