/* A-06 test client: authorize once, then show the lease expiring to zero. Run with only the
 * guard up (the guard accepts one core). */
#include <errno.h>
#include <stdio.h>

#include "sentinel/event.h"
#include "sentinel/ipc_util.h"

static int status(int coid, msg_actuator_status_t *st, const char *label)
{
    msg_get_t g;
    msg_hdr_init(&g.hdr, MSG_ACTUATOR_STATUS_GET, sizeof g);
    if (MsgSend(coid, &g, sizeof g, st, sizeof *st) == -1) {
        perror("status");
        return -1;
    }
    printf("%s: applied=%d lease_state=%u remaining_ms=%u expiries=%u detect_ns=%llu\n", label,
           st->applied_speed_mm_s, st->lease_state, st->lease_remaining_ms, st->expiries_total,
           (unsigned long long)st->last_expiry_detect_latency_ns);
    return 0;
}

int main(void)
{
    int coid = sentinel_name_open_retry(SENTINEL_NAME_GUARD, 50);
    msg_core_hello_t h = {.session_id = 1};
    msg_actuator_authorize_t a = {.session_id = 1, .proposal_seq = 1, .speed_mm_s = 500,
                                  .lease_ms = 200};
    msg_actuator_ack_t ack = {0};
    msg_actuator_status_t st;

    if (coid == -1) {
        perror("guard not found");
        return 1;
    }
    msg_hdr_init(&h.hdr, MSG_CORE_HELLO, sizeof h);
    msg_hdr_init(&a.hdr, MSG_ACTUATOR_AUTHORIZE, sizeof a);
    a.authorization_id = now_ns();
    if (MsgSend(coid, &h, sizeof h, &ack, sizeof ack) == -1 || !ack.accepted
        || MsgSend(coid, &a, sizeof a, &ack, sizeof ack) == -1 || !ack.accepted) {
        fprintf(stderr, "hello/authorize failed: accepted=%u reason=%u errno=%d\n", ack.accepted,
                ack.reason_num, errno);
        return 1;
    }
    if (status(coid, &st, "after authorize") != 0 || st.applied_speed_mm_s != 500) {
        return 1;
    }
    sleep_ms(300);
    if (status(coid, &st, "after 300 ms") != 0 || st.applied_speed_mm_s != 0) {
        puts("FAIL");
        return 1;
    }
    puts("PASS");
    return 0;
}
