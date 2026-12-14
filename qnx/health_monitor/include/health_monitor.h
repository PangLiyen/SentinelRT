/* Heartbeat tracking and fault classification (spec 6.5). Pure. */
#ifndef SENTINEL_HEALTH_MONITOR_H
#define SENTINEL_HEALTH_MONITOR_H

#include <stdbool.h>
#include <stdint.h>

#include "sentinel/ipc_types.h"

typedef struct {
    uint64_t period_ns, timeout_ns;
    uint64_t last_seen_ns[SVC_COUNT]; /* 0 = never */
} heartbeats_t;

void hb_init(heartbeats_t *h, uint32_t period_ms, uint32_t timeout_ms);
void hb_seen(heartbeats_t *h, int service, uint64_t now_ns);
/* OK: age <= 1.5 periods. LATE: age <= timeout. LOST otherwise or never seen. */
service_status_t hb_status(const heartbeats_t *h, int service, uint64_t now_ns);
/* Bit n set when service n is not LOST. The monitor itself is always set. */
uint32_t hb_bitmask(const heartbeats_t *h, uint64_t now_ns);
/* Spec 5.3: the fault a (service, status) pair maps to. */
fault_code_t classify_fault(service_id_t service, service_status_t status);

#endif
