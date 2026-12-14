/* Lease clamp and monotonic authorization IDs (A-07, spec 6.3). Pure. */
#include "safety_policy.h"

uint32_t lease_clamp(uint32_t requested_ms, uint32_t core_max_ms, uint32_t guard_max_ms)
{
    uint32_t lease = requested_ms < core_max_ms ? requested_ms : core_max_ms;
    return lease < guard_max_ms ? lease : guard_max_ms;
}

uint64_t auth_next(uint64_t *last)
{
    return ++*last;
}
