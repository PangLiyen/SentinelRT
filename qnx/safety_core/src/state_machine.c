/* Table-driven safety state machine (A-10, spec 7). Pure. */
#include "safety_core.h"

#define STAY    SS_COUNT       /* no change */
#define TO_PREV (SS_COUNT + 1) /* back to the state recovery started from */

typedef struct {
    uint8_t next;
    uint16_t reason;
} cell_t;

#define GO(s)   {s, RC_OK}
#define NOP     {STAY, RC_OK}
#define NO(r)   {STAY, r}
#define NOPASS  NO(RC_RESET_NOT_ALLOWED_IN_STATE)

static const cell_t TABLE[SS_COUNT][EV_COUNT] = {
    /*               SELFTEST      APPROVED_NZ               IDLE          DEGRADED         CRITICAL             RESET                     PASS          FAIL */
    [SS_BOOT_SELF_TEST] = {GO(SS_READY), NOP,                NOP,          NOP,             GO(SS_ESTOP_LATCHED), NOPASS,                  NOP,          NOP},
    [SS_READY]          = {NOP,          GO(SS_ACTIVE),      NOP,          GO(SS_DEGRADED), GO(SS_ESTOP_LATCHED), NOPASS,                  NOP,          NOP},
    [SS_ACTIVE]         = {NOP,          NOP,                GO(SS_READY), GO(SS_DEGRADED), GO(SS_ESTOP_LATCHED), NOPASS,                  NOP,          NOP},
    [SS_DEGRADED]       = {NOP,          NO(RC_STATE_NO_MOTION), NOP,      NOP,             GO(SS_ESTOP_LATCHED), GO(SS_RECOVERY_CHECK),   NOP,          NOP},
    [SS_ESTOP_LATCHED]  = {NOP,          NO(RC_ESTOP_LATCHED),   NOP,      NOP,             NOP,                  GO(SS_RECOVERY_CHECK),   NOP,          NOP},
    [SS_RECOVERY_CHECK] = {NOP,          NO(RC_STATE_NO_MOTION), NOP,      NOP,             GO(SS_ESTOP_LATCHED), NOP,                     GO(SS_READY), GO(TO_PREV)},
};

sm_result_t sm_handle(sm_t *sm, sm_event_t ev)
{
    sm_result_t r = {false, false, RC_OK, sm->state, sm->state};

    if ((unsigned)sm->state >= SS_COUNT || (unsigned)ev >= EV_COUNT) {
        sm->state = SS_ESTOP_LATCHED; /* corrupted input: fail safe */
        r.changed = r.revoke = true;
        r.to = sm->state;
        return r;
    }
    cell_t c = TABLE[sm->state][ev];
    r.reason = c.reason;
    if (c.next == STAY) {
        return r;
    }
    safety_state_t next = c.next == TO_PREV ? sm->prev : (safety_state_t)c.next;
    if (next == SS_RECOVERY_CHECK) {
        sm->prev = sm->state;
    }
    sm->state = next;
    r.to = next;
    r.changed = true;
    r.revoke = next == SS_DEGRADED || next == SS_ESTOP_LATCHED;
    return r;
}
