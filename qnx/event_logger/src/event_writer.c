/* NDJSON writer thread (A-13, spec 6.6). */
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <sys/stat.h>

#include "event_logger.h"
#include "sentinel/event_json.h"
#include "sentinel/ipc_util.h"

#define WRITER_PRIO 5
#define FLUSH_MS    250

typedef struct {
    event_store_t *store;
    pthread_mutex_t *mutex;
    FILE *file;
} writer_t;

static void *run(void *arg)
{
    writer_t *w = arg;
    char line[1024];

    pthread_setschedprio(pthread_self(), WRITER_PRIO);
    for (;;) {
        msg_event_t e;
        for (;;) {
            /* Never hold the lock across file I/O. */
            pthread_mutex_lock(w->mutex);
            bool more = store_next_unwritten(w->store, &e);
            pthread_mutex_unlock(w->mutex);
            if (!more) {
                break;
            }
            size_t n = enc_event(line, sizeof line, &e);
            fwrite(line, 1, n, w->file);
        }
        fflush(w->file);
        sleep_ms(FLUSH_MS);
    }
    return NULL;
}

int writer_start(event_store_t *s, void *mutex, const char *path)
{
    static writer_t w;
    pthread_t t;

    if (mkdir("/tmp/sentinel", 0755) == -1 && errno != EEXIST) {
        return -1;
    }
    w.store = s;
    w.mutex = mutex;
    w.file = fopen(path, "a");
    if (w.file == NULL) {
        return -1;
    }
    return pthread_create(&t, NULL, run, &w) == 0 ? 0 : -1;
}
