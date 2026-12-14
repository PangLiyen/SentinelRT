/* UT-SEQ, UT-BRK, UT-AUTH, UT-SM-ALL. */
#include "safety_core.h"
#include "test_util.h"

static const core_policy_t P = {1200, 800, 1500, 1500, 150, 100, 200, 300, 400, 150, 250};

static void seq(void)
{
    CHECK_EQ(sequence_check(5, 0, 5, 1), RC_OK);
    CHECK_EQ(sequence_check(5, 1, 5, 2), RC_OK);
    CHECK_EQ(sequence_check(5, 2, 5, 2), RC_SEQ_DUPLICATE);
    CHECK_EQ(sequence_check(5, 9, 5, 2), RC_SEQ_OUT_OF_ORDER);
    CHECK_EQ(sequence_check(5, UINT32_MAX, 5, 1), RC_SEQ_OUT_OF_ORDER);
    CHECK_EQ(sequence_check(5, 0, 6, 1), RC_SESSION_INVALID);
    CHECK_EQ(sequence_check(0, 0, 0, 1), RC_SESSION_INVALID);
}

static void braking(void)
{
    CHECK_EQ(stopping_distance_mm(0, &P), 150);
    CHECK_EQ(stopping_distance_mm(1, &P), 1 + 1 + 150);       /* both terms round up */
    CHECK_EQ(stopping_distance_mm(600, &P), 120 + 240 + 150);
    CHECK_EQ(stopping_distance_mm(1200, &P), 480 + 480 + 150);
    CHECK_EQ(stopping_distance_mm(-100, &P), 150);
    CHECK_EQ(stopping_distance_mm(5000, &P), 8334 + 2000 + 150);
    CHECK_EQ(stopping_distance_mm(INT32_MAX, &P), stopping_distance_mm(5000, &P));
    core_policy_t worst = P;
    worst.max_decel_mm_s2 = 1;
    worst.reaction_budget_ms = 20000;
    worst.stopping_margin_mm = 20000;
    CHECK_EQ(stopping_distance_mm(5000, &worst), 12500000 + 100000 + 20000);
}

static void authorization(void)
{
    CHECK_EQ(lease_clamp(150, 200, 250), 150u);
    CHECK_EQ(lease_clamp(5000, 200, 250), 200u);
    CHECK_EQ(lease_clamp(5000, 300, 250), 250u);
    uint64_t id = 10;
    CHECK_EQ(auth_next(&id), 11u);
    CHECK_EQ(auth_next(&id), 12u);
}

/* Spec 7, every cell. -1 = stays. */
static void state_machine_all(void)
{
    enum { B = SS_BOOT_SELF_TEST, R = SS_READY, A = SS_ACTIVE, D = SS_DEGRADED,
           E = SS_ESTOP_LATCHED, C = SS_RECOVERY_CHECK, S = -1, P_ = -2 };
    static const int want[SS_COUNT][EV_COUNT] = {
        {R, S, S, S, E, S, S, S},
        {S, A, S, D, E, S, S, S},
        {S, S, R, D, E, S, S, S},
        {S, S, S, S, E, C, S, S},
        {S, S, S, S, S, C, S, S},
        {S, S, S, S, E, S, R, P_},
    };
    for (int s = 0; s < SS_COUNT; s++) {
        for (int e = 0; e < EV_COUNT; e++) {
            sm_t sm = {(safety_state_t)s, SS_DEGRADED};
            sm_result_t r = sm_handle(&sm, (sm_event_t)e);
            int w = want[s][e] == S ? s : want[s][e] == P_ ? D : want[s][e];
            CHECK_EQ((int)sm.state, w);
            CHECK_EQ(r.changed, w != s);
            CHECK_EQ(r.revoke, w != s && (w == D || w == E));
            uint16_t reason = RC_OK;
            if (e == EV_RESET_REQUEST && (s == B || s == R || s == A)) {
                reason = RC_RESET_NOT_ALLOWED_IN_STATE;
            }
            if (e == EV_APPROVED_NONZERO) {
                reason = s == E ? RC_ESTOP_LATCHED : (s == D || s == C) ? RC_STATE_NO_MOTION : RC_OK;
            }
            CHECK_EQ(r.reason, reason);
        }
    }
    sm_t sm = {SS_ESTOP_LATCHED, SS_BOOT_SELF_TEST};
    sm_handle(&sm, EV_RESET_REQUEST);
    sm_handle(&sm, EV_RECOVERY_FAIL);
    CHECK_EQ(sm.state, SS_ESTOP_LATCHED);
}

int main(void)
{
    RUN(seq);
    RUN(braking);
    RUN(authorization);
    RUN(state_machine_all);
    return test_failures ? 1 : 0;
}
