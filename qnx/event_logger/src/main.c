/* sentinel_event_logger: leaf server (A-13, spec 6.6). */
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>

#include "event_logger.h"
#include "sentinel/config.h"
#include "sentinel/ipc_util.h"
#include "sentinel/protocol_validation.h"

static event_store_t store;
static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;

typedef union {
    struct _pulse pulse;
    sentinel_hdr_t hdr;
    msg_event_t event;
    msg_event_fetch_t fetch;
} rx_t;

int main(int argc, char **argv)
{
    static event_sender_t sender;
    static msg_event_batch_t batch;
    sentinel_config_t cfg;
    char err[128];
    const char *path = argc > 1 ? argv[1] : SENTINEL_DEFAULT_CONFIG;
    const char *log_path = argc > 2 ? argv[2] : "/tmp/sentinel/events.ndjson";

    if (!config_load(path, &cfg, err, sizeof err)) {
        fprintf(stderr, "logger: F_CONFIG_INVALID: %s\n", err);
        return EXIT_FAILURE;
    }
    store_init(&store);
    name_attach_t *att = name_attach(NULL, SENTINEL_NAME_LOGGER, 0);
    if (att == NULL || writer_start(&store, &mutex, log_path) == -1
        || sentinel_timer_pulse_start(att->chid, 50, PULSE_TIMER_TICK) == -1
        || event_sender_start(&sender, NULL, SVC_LOGGER,
                              (unsigned)cfg.health.heartbeat_period_ms) == -1) {
        perror("logger: startup");
        return EXIT_FAILURE;
    }
    puts("logger: ready");
    fflush(stdout);

    for (;;) {
        rx_t rx;
        struct _msg_info info;
        int rcvid;
        rx_kind_t kind = sentinel_receive(att, &rx, sizeof rx, &rcvid, &info);

        atomic_store(&sender.alive_ns, now_ns());
        if (kind != RX_MSG) {
            continue;
        }
        size_t len = (size_t)info.msglen;
        if (validate_hdr(&rx, len, MSG_EVENT, sizeof rx.event)) {
            pthread_mutex_lock(&mutex);
            store_add(&store, &rx.event);
            pthread_mutex_unlock(&mutex);
            MsgReply(rcvid, EOK, NULL, 0);
        } else if (validate_hdr(&rx, len, MSG_EVENT_FETCH, sizeof rx.fetch)) {
            pthread_mutex_lock(&mutex);
            store_fetch(&store, rx.fetch.since_id, rx.fetch.max_n, &batch);
            pthread_mutex_unlock(&mutex);
            MsgReply(rcvid, EOK, &batch, sizeof batch);
        } else {
            MsgError(rcvid, EINVAL);
        }
    }
}
