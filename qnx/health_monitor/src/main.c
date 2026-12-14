/* sentinel_health_monitor: heartbeats in, HEALTH_CHANGED pulses to the core (A-14, spec 6.5). */
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "health_monitor.h"
#include "sentinel/config.h"
#include "sentinel/ipc_util.h"
#include "sentinel/protocol_validation.h"

#define CHECK_MS 50u

static atomic_int core_coid = -1;

/* name_open() to the core blocks until it answers, so it never runs on the main thread:
 * the monitor only ever sends pulses upward (spec 3.1). */
static void *connect_core(void *arg)
{
    (void)arg;
    for (;;) {
        if (atomic_load(&core_coid) == -1) {
            atomic_store(&core_coid, name_open(SENTINEL_NAME_CORE, 0));
        }
        sleep_ms(100);
    }
    return NULL;
}

typedef union {
    struct _pulse pulse;
    sentinel_hdr_t hdr;
    msg_get_t get;
} rx_t;

int main(int argc, char **argv)
{
    static heartbeats_t hb;
    sentinel_config_t cfg;
    char err[128];
    const char *path = argc > 1 ? argv[1] : SENTINEL_DEFAULT_CONFIG;
    pthread_t connector;

    if (!config_load(path, &cfg, err, sizeof err)) {
        fprintf(stderr, "health: F_CONFIG_INVALID: %s\n", err);
        return EXIT_FAILURE;
    }
    hb_init(&hb, (uint32_t)cfg.health.heartbeat_period_ms,
            (uint32_t)cfg.health.heartbeat_timeout_ms);
    name_attach_t *att = name_attach(NULL, SENTINEL_NAME_HEALTH, 0);
    if (att == NULL || sentinel_timer_pulse_start(att->chid, CHECK_MS, PULSE_TIMER_TICK) == -1
        || pthread_create(&connector, NULL, connect_core, NULL) != 0) {
        perror("health: startup");
        return EXIT_FAILURE;
    }
    puts("health: ready");
    fflush(stdout);

    uint32_t last_mask = 0;
    uint64_t next_keepalive = 0, last_check = 0;
    for (;;) {
        rx_t rx;
        struct _msg_info info;
        int rcvid;
        rx_kind_t kind = sentinel_receive(att, &rx, sizeof rx, &rcvid, &info);
        uint64_t now = now_ns();

        if (kind == RX_PULSE && rx.pulse.code == PULSE_HEARTBEAT) {
            hb_seen(&hb, rx.pulse.value.sival_int, now);
        } else if (kind == RX_MSG) {
            if (validate_hdr(&rx, (size_t)info.msglen, MSG_HEALTH_GET, sizeof rx.get)) {
                msg_health_status_t out = {0};
                for (int s = SVC_INGRESS; s < SVC_COUNT; s++) {
                    out.status[s] = (uint8_t)hb_status(&hb, s, now);
                }
                out.bitmask = hb_bitmask(&hb, now);
                MsgReply(rcvid, EOK, &out, sizeof out);
            } else {
                MsgError(rcvid, EINVAL);
            }
        }
        if (now - last_check < (uint64_t)CHECK_MS * 1000000ull) {
            continue;
        }
        last_check = now;
        uint32_t mask = hb_bitmask(&hb, now);
        int coid = atomic_load(&core_coid);
        if (coid != -1 && (mask != last_mask || now >= next_keepalive)) {
            for (int s = SVC_INGRESS; s < SVC_COUNT; s++) {
                if ((last_mask & ~mask) & SVC_BIT(s)) {
                    printf("health: %s lost (%s)\n", service_name((unsigned)s),
                           fault_name(classify_fault((service_id_t)s, SVC_LOST)));
                    fflush(stdout);
                }
            }
            if (MsgSendPulse(coid, -1, PULSE_HEALTH_CHANGED, (int)mask) == -1) {
                name_close(coid);
                atomic_store(&core_coid, -1);
            } else {
                last_mask = mask;
                next_keepalive = now + (uint64_t)cfg.health.heartbeat_period_ms * 1000000ull;
            }
        }
    }
}
