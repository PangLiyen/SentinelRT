/* EVENT encoding (spec 6.6). Pure. */
#include <inttypes.h>
#include <stdio.h>

#include "sentinel/event_json.h"
#include "sentinel/reason_codes.h"

size_t enc_event(char *out, size_t cap, const msg_event_t *e)
{
    static const char *const SEV[] = {"INFO", "WARNING", "DEGRADED", "CRITICAL"};
    int n = snprintf(out, cap,
        "{\"protocol_version\":1,\"message_type\":\"EVENT\",\"event_id\":%" PRIu64
        ",\"mono_ns\":%" PRIu64 ",\"event_type\":\"%s\",\"source\":\"%s\",\"severity\":\"%s\""
        ",\"reason_code\":\"%s\",\"reason_num\":%u,\"fault\":\"%s\",\"state_before\":\"%s\""
        ",\"state_after\":\"%s\",\"session_id\":%" PRIu32 ",\"sequence_id\":%" PRIu32
        ",\"requested_speed_mm_s\":%" PRId32 ",\"requested_angular_mrad_s\":%" PRId32
        ",\"approved_speed_mm_s\":%" PRId32 ",\"approved_angular_mrad_s\":%" PRId32
        ",\"applied_speed_mm_s\":%" PRId32 ",\"applied_angular_mrad_s\":%" PRId32
        ",\"authorization_id\":%" PRIu64 ",\"latency_ns\":%" PRIu64 ",\"service_mask\":%u}\n",
        e->event_id, e->mono_ns, event_type_name(e->event_type), service_name(e->source),
        e->severity <= SEV_CRITICAL ? SEV[e->severity] : "INFO",
        reason_name((reason_code_t)e->reason_num), (unsigned)e->reason_num,
        fault_name(e->fault_code), safety_state_name(e->state_before),
        safety_state_name(e->state_after), e->session_id, e->sequence_id, e->req_speed, e->req_ang,
        e->appr_speed, e->appr_ang, e->appl_speed, e->appl_ang, e->authorization_id,
        e->latency_ns, (unsigned)e->service_mask);
    return n > 0 && (size_t)n < cap ? (size_t)n : 0;
}
