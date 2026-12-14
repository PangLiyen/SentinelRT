/* In-memory ring of 4096 events (A-13, spec 6.6). Pure. */
#include <string.h>

#include "event_logger.h"

void store_init(event_store_t *s)
{
    memset(s, 0, sizeof *s);
    s->next_id = 1;
}

static uint64_t oldest_id(const event_store_t *s)
{
    return s->next_id > STORE_CAP ? s->next_id - STORE_CAP : 1;
}

void store_add(event_store_t *s, const msg_event_t *e)
{
    uint64_t id = s->next_id++;
    msg_event_t *slot = &s->ev[id % STORE_CAP];

    if (id > STORE_CAP && id - STORE_CAP > s->written_id) {
        s->overwritten++;
    }
    *slot = *e;
    slot->event_id = id;
    if (e->source < SVC_COUNT) {
        s->sender_dropped[e->source] = e->sender_dropped;
    }
}

uint32_t store_dropped(const event_store_t *s)
{
    uint32_t n = s->overwritten;
    for (int i = 0; i < SVC_COUNT; i++) {
        n += s->sender_dropped[i];
    }
    return n;
}

void store_fetch(const event_store_t *s, uint64_t since_id, uint32_t max_n, msg_event_batch_t *out)
{
    uint64_t id = since_id + 1;

    if (since_id >= s->next_id) {
        id = oldest_id(s); /* the caller is ahead of us: we restarted */
    }
    if (id < oldest_id(s)) {
        id = oldest_id(s);
    }
    max_n = max_n < SENTINEL_FETCH_MAX ? max_n : SENTINEL_FETCH_MAX;
    out->count = 0;
    out->events_dropped = store_dropped(s);
    while (id < s->next_id && out->count < max_n) {
        out->events[out->count++] = s->ev[id++ % STORE_CAP];
    }
}

bool store_next_unwritten(event_store_t *s, msg_event_t *out)
{
    uint64_t id = s->written_id + 1;

    if (id < oldest_id(s)) {
        id = oldest_id(s);
    }
    if (id >= s->next_id) {
        return false;
    }
    *out = s->ev[id % STORE_CAP];
    s->written_id = id;
    return true;
}
