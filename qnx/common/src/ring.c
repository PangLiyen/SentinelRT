/* SPSC ring with non-blocking push and drop counter (A-05, spec 6.1). Pure. */
#include "sentinel/ring.h"

bool ring_init(ring_t *r, msg_event_t *slots, uint32_t cap)
{
    if (slots == NULL || cap < 2 || (cap & (cap - 1)) != 0) {
        return false;
    }
    r->slots = slots;
    r->cap = cap;
    atomic_init(&r->head, 0);
    atomic_init(&r->tail, 0);
    atomic_init(&r->dropped, 0);
    return true;
}

bool ring_push_nonblocking(ring_t *r, const msg_event_t *ev)
{
    unsigned head = atomic_load_explicit(&r->head, memory_order_relaxed);
    unsigned tail = atomic_load_explicit(&r->tail, memory_order_acquire);
    if (head - tail >= r->cap) {
        atomic_fetch_add_explicit(&r->dropped, 1, memory_order_relaxed);
        return false;
    }
    r->slots[head & (r->cap - 1)] = *ev;
    atomic_store_explicit(&r->head, head + 1, memory_order_release);
    return true;
}

bool ring_pop(ring_t *r, msg_event_t *out)
{
    unsigned tail = atomic_load_explicit(&r->tail, memory_order_relaxed);
    unsigned head = atomic_load_explicit(&r->head, memory_order_acquire);
    if (head == tail) {
        return false;
    }
    *out = r->slots[tail & (r->cap - 1)];
    atomic_store_explicit(&r->tail, tail + 1, memory_order_release);
    return true;
}

uint32_t ring_dropped(const ring_t *r)
{
    return atomic_load_explicit(&((ring_t *)r)->dropped, memory_order_relaxed);
}
