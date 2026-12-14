/* Heartbeat ages (A-14, spec 6.5). Pure. */
#include <string.h>

#include "health_monitor.h"

void hb_init(heartbeats_t *h, uint32_t period_ms, uint32_t timeout_ms)
{
    memset(h, 0, sizeof *h);
    h->period_ns = (uint64_t)period_ms * 1000000ull;
    h->timeout_ns = (uint64_t)timeout_ms * 1000000ull;
}

void hb_seen(heartbeats_t *h, int service, uint64_t now_ns)
{
    if (service > 0 && service < SVC_COUNT) {
        h->last_seen_ns[service] = now_ns;
    }
}

service_status_t hb_status(const heartbeats_t *h, int service, uint64_t now_ns)
{
    if (service == SVC_HEALTH) {
        return SVC_OK;
    }
    if (service <= 0 || service >= SVC_COUNT || h->last_seen_ns[service] == 0) {
        return SVC_LOST;
    }
    uint64_t age = now_ns > h->last_seen_ns[service] ? now_ns - h->last_seen_ns[service] : 0;
    if (age <= h->period_ns + h->period_ns / 2) {
        return SVC_OK;
    }
    return age <= h->timeout_ns ? SVC_LATE : SVC_LOST;
}

uint32_t hb_bitmask(const heartbeats_t *h, uint64_t now_ns)
{
    uint32_t mask = 0;
    for (int s = SVC_INGRESS; s < SVC_COUNT; s++) {
        if (hb_status(h, s, now_ns) != SVC_LOST) {
            mask |= SVC_BIT(s);
        }
    }
    return mask;
}
