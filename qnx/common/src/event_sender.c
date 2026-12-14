/* QNX-only: low-priority event drain and heartbeat thread (spec 3.1, 6.6). */
#include <pthread.h>
#include <stdbool.h>

#include "sentinel/ipc_util.h"

#define SENDER_PRIO     10
#define SENDER_POLL_MS  5
#define RECONNECT_NS    500000000ull

static void *run(void *arg)
{
    event_sender_t *s = arg;
    int logger = -1, health = -1;
    uint64_t next_logger = 0, next_health = 0, next_hb = 0;

    pthread_setschedprio(pthread_self(), SENDER_PRIO);
    for (;;) {
        uint64_t now = now_ns();
        msg_event_t ev;

        if (s->ring != NULL && logger == -1 && now >= next_logger) {
            logger = name_open(SENTINEL_NAME_LOGGER, 0);
            next_logger = now + RECONNECT_NS;
        }
        while (s->ring != NULL && ring_pop(s->ring, &ev)) {
            ev.sender_dropped = ring_dropped(s->ring) + atomic_load(&s->send_dropped);
            if (logger != -1 && MsgSend(logger, &ev, sizeof ev, NULL, 0) == -1) {
                name_close(logger);
                logger = -1;
                atomic_fetch_add(&s->logger_lost, 1);
            }
            if (logger == -1) {
                atomic_fetch_add(&s->send_dropped, 1);
            }
        }
        if (s->hb_period_ms != 0 && now >= next_hb) {
            next_hb = now + (uint64_t)s->hb_period_ms * 1000000ull;
            uint64_t alive = atomic_load(&s->alive_ns);
            bool fresh = now < alive + (uint64_t)s->hb_period_ms * 1000000ull;
            if (health == -1 && now >= next_health) {
                health = name_open(SENTINEL_NAME_HEALTH, 0);
                next_health = now + RECONNECT_NS;
            }
            if (fresh && health != -1
                && MsgSendPulse(health, -1, PULSE_HEARTBEAT, (int)s->svc) == -1) {
                name_close(health);
                health = -1;
            }
        }
        sleep_ms(SENDER_POLL_MS);
    }
    return NULL;
}

int event_sender_start(event_sender_t *s, ring_t *ring, service_id_t svc, unsigned hb_period_ms)
{
    pthread_t t;
    s->ring = ring;
    s->svc = svc;
    s->hb_period_ms = hb_period_ms;
    atomic_init(&s->alive_ns, now_ns());
    atomic_init(&s->logger_lost, 0);
    atomic_init(&s->send_dropped, 0);
    return pthread_create(&t, NULL, run, s) == 0 ? 0 : -1;
}
