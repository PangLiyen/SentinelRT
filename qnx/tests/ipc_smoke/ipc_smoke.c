/* A-04: name_attach/name_open, send/receive/reply, timer pulse, disconnect pulse. */
#include <errno.h>
#include <pthread.h>
#include <stdio.h>

#include "sentinel/event.h"
#include "sentinel/ipc_util.h"

static void *client(void *arg)
{
    (void)arg;
    int coid = sentinel_name_open_retry("sentinel/smoke", 50);
    if (coid == -1) {
        perror("client: name_open");
        return NULL;
    }
    msg_get_t m;
    uint32_t echo = 0;
    msg_hdr_init(&m.hdr, MSG_HEALTH_GET, sizeof m);
    uint64_t t0 = now_ns();
    if (MsgSend(coid, &m, sizeof m, &echo, sizeof echo) == -1) {
        perror("client: MsgSend");
    }
    printf("client: reply=0x%x rtt_ns=%llu\n", (unsigned)echo, (unsigned long long)(now_ns() - t0));
    sleep_ms(100);
    name_close(coid);
    return NULL;
}

int main(void)
{
    name_attach_t *att = name_attach(NULL, "sentinel/smoke", 0);
    pthread_t t;
    int got_msg = 0, got_tick = 0, got_disconnect = 0;

    if (att == NULL || sentinel_timer_pulse_start(att->chid, 20, PULSE_TIMER_TICK) == -1
        || pthread_create(&t, NULL, client, NULL) != 0) {
        perror("smoke: setup");
        return 1;
    }
    uint64_t deadline = now_ns() + 3000000000ull;
    while (now_ns() < deadline && !(got_msg && got_tick && got_disconnect)) {
        union { struct _pulse p; msg_get_t m; } rx;
        struct _msg_info info;
        int rcvid;
        rx_kind_t k = sentinel_receive(att, &rx, sizeof rx, &rcvid, &info);
        if (k == RX_MSG) {
            uint32_t echo = rx.m.hdr.type;
            got_msg = 1;
            puts("server: message received, replying");
            MsgReply(rcvid, EOK, &echo, sizeof echo);
        } else if (k == RX_PULSE && rx.p.code == PULSE_TIMER_TICK && !got_tick) {
            got_tick = 1;
            puts("server: timer pulse");
        } else if (k == RX_PULSE && rx.p.code == _PULSE_CODE_DISCONNECT) {
            got_disconnect = 1;
            puts("server: disconnect pulse");
        }
    }
    pthread_join(t, NULL);
    printf("smoke: %s\n", got_msg && got_tick && got_disconnect ? "PASS" : "FAIL");
    return got_msg && got_tick && got_disconnect ? 0 : 1;
}
