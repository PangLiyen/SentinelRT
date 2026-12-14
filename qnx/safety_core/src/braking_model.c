/* Integer stopping distance, rounding up (A-09, spec 6.3.2). Pure. */
#include "safety_policy.h"

int64_t stopping_distance_mm(int32_t v_mm_s, const core_policy_t *p)
{
    int64_t v = v_mm_s < 0 ? 0 : v_mm_s > WIRE_SPEED_MAX_MM_S ? WIRE_SPEED_MAX_MM_S : v_mm_s;
    int64_t a = p->max_decel_mm_s2; /* > 0, validated at config load */
    int64_t d_brake = (v * v + 2 * a - 1) / (2 * a);
    int64_t d_reaction = (v * p->reaction_budget_ms + 999) / 1000;
    return d_brake + d_reaction + p->stopping_margin_mm;
}
