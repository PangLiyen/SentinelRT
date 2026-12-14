/* A-15: 10 000 MsgSend echo round trips (spec 11.5). Usage: ipc_bench [raw.csv] */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>

#include "sentinel/event.h"
#include "sentinel/ipc_util.h"

#define N 10000

static void *server(void *arg)
{
    name_attach_t *att = arg;
    for (;;) {
        union { struct _pulse p; msg_event_t e; } rx;
        struct _msg_info info;
        int rcvid;
        if (sentinel_receive(att, &rx, sizeof rx, &rcvid, &info) == RX_MSG) {
            MsgReply(rcvid, EOK, &rx.e, sizeof rx.e);
        }
    }
    return NULL;
}

static int cmp(const void *a, const void *b)
{
    uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return x < y ? -1 : x > y;
}

int main(int argc, char **argv)
{
    static uint64_t rtt[N];
    pthread_t t;
    name_attach_t *att = name_attach(NULL, "sentinel/bench", 0);

    if (att == NULL || pthread_create(&t, NULL, server, att) != 0) {
        perror("bench: setup");
        return 1;
    }
    int coid = sentinel_name_open_retry("sentinel/bench", 50);
    msg_event_t m = event_make(EVT_STATE_CHANGE, SVC_CORE, SEV_INFO, 0), r;
    if (coid == -1) {
        perror("bench: name_open");
        return 1;
    }
    for (int i = 0; i < N; i++) {
        uint64_t t0 = now_ns();
        if (MsgSend(coid, &m, sizeof m, &r, sizeof r) == -1) {
            perror("bench: MsgSend");
            return 1;
        }
        rtt[i] = now_ns() - t0;
    }
    if (argc > 1) {
        FILE *f = fopen(argv[1], "w");
        if (f != NULL) {
            fputs("ipc_rtt_ns\n", f);
            for (int i = 0; i < N; i++) {
                fprintf(f, "%llu\n", (unsigned long long)rtt[i]);
            }
            fclose(f);
        }
    }
    qsort(rtt, N, sizeof rtt[0], cmp);
    printf("ipc_bench: n=%d bytes=%zu median_ns=%llu p95_ns=%llu p99_ns=%llu max_ns=%llu\n", N,
           sizeof m, (unsigned long long)rtt[N / 2], (unsigned long long)rtt[N * 95 / 100],
           (unsigned long long)rtt[N * 99 / 100], (unsigned long long)rtt[N - 1]);
    return 0;
}
