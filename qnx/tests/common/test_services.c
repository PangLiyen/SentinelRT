/* Heartbeat classification and the logger's bounded store. */
#include "event_logger.h"
#include "health_monitor.h"
#include "sentinel/event.h"
#include "sentinel/event_json.h"
#include "test_util.h"

#define MS 1000000ull

static void heartbeats(void)
{
    heartbeats_t h;
    hb_init(&h, 100, 300);
    CHECK_EQ(hb_status(&h, SVC_GUARD, 1000 * MS), SVC_LOST);
    hb_seen(&h, SVC_GUARD, 1000 * MS);
    CHECK_EQ(hb_status(&h, SVC_GUARD, 1150 * MS), SVC_OK);
    CHECK_EQ(hb_status(&h, SVC_GUARD, 1151 * MS), SVC_LATE);
    CHECK_EQ(hb_status(&h, SVC_GUARD, 1300 * MS), SVC_LATE);
    CHECK_EQ(hb_status(&h, SVC_GUARD, 1301 * MS), SVC_LOST);
    hb_seen(&h, 99, 1);
    hb_seen(&h, -1, 1);
    CHECK_EQ(hb_bitmask(&h, 1000 * MS), SVC_BIT(SVC_GUARD) | SVC_BIT(SVC_HEALTH));
    CHECK_EQ(classify_fault(SVC_GUARD, SVC_LOST), F_GUARD_LOST);
    CHECK_EQ(classify_fault(SVC_LOGGER, SVC_LOST), F_LOGGER_LOST);
    CHECK_EQ(classify_fault(SVC_INGRESS, SVC_LATE), F_NONE);
}

static void store(void)
{
    static event_store_t s;
    static msg_event_batch_t b;
    msg_event_t e = event_make(EVT_STATE_CHANGE, SVC_CORE, SEV_INFO, 1), out;

    store_init(&s);
    for (int i = 0; i < 40; i++) {
        store_add(&s, &e);
    }
    store_fetch(&s, 0, 100, &b);
    CHECK_EQ(b.count, SENTINEL_FETCH_MAX);
    CHECK_EQ(b.events[0].event_id, 1u);
    store_fetch(&s, 38, 32, &b);
    CHECK_EQ(b.count, 2u);
    store_fetch(&s, 40, 32, &b);
    CHECK_EQ(b.count, 0u);
    CHECK(store_next_unwritten(&s, &out));
    CHECK_EQ(out.event_id, 1u);
    for (unsigned i = 0; i < STORE_CAP; i++) {
        store_add(&s, &e);
    }
    CHECK_EQ(store_dropped(&s), 39u); /* ids 2..40 were never written */
    e.sender_dropped = 7;
    store_add(&s, &e);
    CHECK_EQ(store_dropped(&s), 47u);
}

static void json(void)
{
    char line[1024];
    msg_event_t e = event_make(EVT_LEASE_EXPIRED, SVC_GUARD, SEV_WARNING, 5);
    size_t n = enc_event(line, sizeof line, &e);
    CHECK(n > 0 && line[n - 1] == '\n');
    CHECK_EQ(enc_event(line, 16, &e), 0u);
}

int main(void)
{
    RUN(heartbeats);
    RUN(store);
    RUN(json);
    return test_failures ? 1 : 0;
}
