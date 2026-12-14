/* Lock-free single-producer single-consumer ring of msg_event_t (spec 6.1). Pure. */
#ifndef SENTINEL_RING_H
#define SENTINEL_RING_H

#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>

#include "sentinel/message_types.h"

typedef struct {
    msg_event_t *slots;
    uint32_t cap; /* power of two */
    atomic_uint head, tail, dropped;
} ring_t;

bool ring_init(ring_t *r, msg_event_t *slots, uint32_t cap);
/* Never blocks. Returns false and counts a drop when full. */
bool ring_push_nonblocking(ring_t *r, const msg_event_t *ev);
bool ring_pop(ring_t *r, msg_event_t *out);
uint32_t ring_dropped(const ring_t *r);

#endif
