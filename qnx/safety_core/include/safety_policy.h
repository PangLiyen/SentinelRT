/* Core policy helpers: braking model and lease clamp (spec 6.3). Pure. */
#ifndef SENTINEL_SAFETY_POLICY_H
#define SENTINEL_SAFETY_POLICY_H

#include <stdint.h>

#include "sentinel/config.h"
#include "sentinel/units.h"

/* ceil(v^2 / 2a) + ceil(v * t_r / 1000) + margin. v is clamped to [0, wire max]. */
int64_t stopping_distance_mm(int32_t v_mm_s, const core_policy_t *p);
uint32_t lease_clamp(uint32_t requested_ms, uint32_t core_max_ms, uint32_t guard_max_ms);
uint64_t auth_next(uint64_t *last);

#endif
