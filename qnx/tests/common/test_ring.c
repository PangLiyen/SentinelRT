/* UT-RING: empty, full -> drop counter, wraparound. */
#include "sentinel/ring.h"
#include "test_util.h"

static msg_event_t slots[4], e;
static ring_t r;

static void init_rules(void)
{
    CHECK(!ring_init(&r, slots, 3));
    CHECK(!ring_init(&r, NULL, 4));
    CHECK(ring_init(&r, slots, 4));
}

static void empty(void)
{
    CHECK(!ring_pop(&r, &e));
}

static void full_drops(void)
{
    for (int i = 0; i < 4; i++) {
        e.event_id = (uint64_t)i;
        CHECK(ring_push_nonblocking(&r, &e));
    }
    CHECK(!ring_push_nonblocking(&r, &e));
    CHECK_EQ(ring_dropped(&r), 1u);
    for (int i = 0; i < 4; i++) {
        CHECK(ring_pop(&r, &e));
        CHECK_EQ(e.event_id, (uint64_t)i);
    }
}

static void wraparound(void)
{
    for (uint64_t i = 0; i < 100; i++) {
        e.event_id = i;
        CHECK(ring_push_nonblocking(&r, &e));
        CHECK(ring_pop(&r, &e));
        CHECK_EQ(e.event_id, i);
    }
}

int main(void)
{
    RUN(init_rules);
    RUN(empty);
    RUN(full_drops);
    RUN(wraparound);
    return test_failures ? 1 : 0;
}
