/* Bounded in-memory event store and NDJSON writer (spec 6.6). */
#ifndef SENTINEL_EVENT_LOGGER_H
#define SENTINEL_EVENT_LOGGER_H

#include <stdbool.h>
#include <stdint.h>

#include "sentinel/message_types.h"

#define STORE_CAP 4096u

/* Pure. Ids start at 1 and are assigned here, giving one global order. */
typedef struct {
    msg_event_t ev[STORE_CAP];
    uint64_t next_id, written_id;
    uint32_t overwritten;                 /* lost before reaching the file */
    uint32_t sender_dropped[SVC_COUNT];   /* latest cumulative count per source */
} event_store_t;

void store_init(event_store_t *s);
void store_add(event_store_t *s, const msg_event_t *e);
uint32_t store_dropped(const event_store_t *s);
void store_fetch(const event_store_t *s, uint64_t since_id, uint32_t max_n, msg_event_batch_t *out);
/* Next event not yet written to the file. */
bool store_next_unwritten(event_store_t *s, msg_event_t *out);

/* Lowest-priority thread appending NDJSON, flushed every 250 ms. */
int writer_start(event_store_t *s, void *mutex, const char *path);

#endif
