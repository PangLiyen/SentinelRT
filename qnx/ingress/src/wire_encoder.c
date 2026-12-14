/* Internal replies and status to JSON lines (A-08, spec 6.4). Pure. */
#include <inttypes.h>
#include <stdarg.h>
#include <stdio.h>

#include "ingress.h"

__attribute__((format(printf, 3, 4)))
static size_t put(char *o, size_t cap, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(o, cap, fmt, ap);
    va_end(ap);
    return n > 0 && (size_t)n < cap ? (size_t)n : 0;
}

#define HEAD "{\"protocol_version\":1,\"message_type\":"
#define REASON "\"reason_code\":\"%s\",\"reason_num\":%u"
#define RN(r) reason_name((reason_code_t)(r)), (unsigned)(r)

size_t enc_hello_ack(char *o, size_t cap, role_t role)
{
    return put(o, cap, HEAD "\"HELLO_ACK\",\"server\":\"qnx\",\"server_build\":\"" SERVER_BUILD
               "\",\"accepted_role\":\"%s\"}\n", role_name(role));
}

size_t enc_session_started(char *o, size_t cap, uint32_t request_id, uint32_t session_id,
                           uint16_t safety_state)
{
    return put(o, cap, HEAD "\"SESSION_STARTED\",\"request_id\":%" PRIu32 ",\"session_id\":%" PRIu32
               ",\"safety_state\":\"%s\"}\n", request_id, session_id, safety_state_name(safety_state));
}

size_t enc_decision(char *o, size_t cap, const msg_command_proposal_t *p,
                    const msg_safety_decision_t *d)
{
    return put(o, cap, HEAD "\"SAFETY_DECISION\",\"session_id\":%" PRIu32 ",\"sequence_id\":%" PRIu32
               ",\"decision\":\"%s\"," REASON ",\"safety_state\":\"%s\",\"requested_speed_mm_s\":%" PRId32
               ",\"requested_angular_mrad_s\":%" PRId32 ",\"approved_speed_mm_s\":%" PRId32
               ",\"approved_angular_mrad_s\":%" PRId32 ",\"authorization_id\":%" PRIu64
               ",\"lease_ms\":%" PRIu32 ",\"core_latency_ns\":%" PRIu64 "}\n",
               p->session_id, p->sequence_id, d->decision ? "APPROVE" : "REJECT", RN(d->reason_num),
               safety_state_name(d->safety_state), p->speed_mm_s, p->angular_mrad_s,
               d->approved_speed_mm_s, d->approved_angular_mrad_s, d->authorization_id, d->lease_ms,
               d->core_decided_ns - d->core_rx_ns);
}

size_t enc_actuator_status(char *o, size_t cap, const msg_actuator_status_t *s)
{
    static const char *const LEASE[] = {"NONE", "ACTIVE", "EXPIRED", "REVOKED"};
    return put(o, cap, HEAD "\"ACTUATOR_STATUS\",\"status_seq\":%" PRIu32 ",\"guard_state\":\"%s\""
               ",\"lease_state\":\"%s\",\"authorization_id\":%" PRIu64 ",\"applied_speed_mm_s\":%" PRId32
               ",\"applied_angular_mrad_s\":%" PRId32 ",\"lease_remaining_ms\":%" PRIu32
               ",\"expiries_total\":%" PRIu32 ",\"auth_rejects_total\":%" PRIu32 "}\n",
               s->status_seq, s->guard_state == GUARD_CORE_LOST ? "CORE_LOST" : "OK",
               s->lease_state <= LEASE_REVOKED ? LEASE[s->lease_state] : "NONE", s->authorization_id,
               s->applied_speed_mm_s, s->applied_angular_mrad_s, s->lease_remaining_ms,
               s->expiries_total, s->auth_rejects_total);
}

size_t enc_system_status(char *o, size_t cap, const msg_core_status_t *core,
                         const uint8_t *services, uint32_t events_dropped)
{
    static const char *const ST[] = {"OK", "LATE", "LOST"};
#define S(id) ST[services[id] <= SVC_LOST ? services[id] : SVC_LOST]
    return put(o, cap, HEAD "\"SYSTEM_STATUS\",\"safety_state\":\"%s\",\"active_fault\":\"%s\""
               ",\"session_id\":%" PRIu32 ",\"services\":{\"ingress\":\"%s\",\"core\":\"%s\""
               ",\"guard\":\"%s\",\"health\":\"%s\",\"logger\":\"%s\"},\"events_dropped\":%" PRIu32 "}\n",
               core ? safety_state_name(core->safety_state) : "UNKNOWN",
               core ? fault_name(core->active_fault) : "NONE", core ? core->session_id : 0,
               S(SVC_INGRESS), S(SVC_CORE), S(SVC_GUARD), S(SVC_HEALTH), S(SVC_LOGGER),
               events_dropped);
#undef S
}

size_t enc_reset_result(char *o, size_t cap, const msg_reset_reply_t *r)
{
    return put(o, cap, HEAD "\"RESET_RESULT\",\"request_id\":%" PRIu32 ",\"accepted\":%s," REASON
               ",\"safety_state\":\"%s\"}\n", r->request_id, r->accepted ? "true" : "false",
               RN(r->reason_num), safety_state_name(r->safety_state));
}

size_t enc_pong(char *o, size_t cap, uint32_t ping_id, uint64_t host_time_ms, uint64_t rx_ns)
{
    return put(o, cap, HEAD "\"PONG\",\"ping_id\":%" PRIu32 ",\"host_time_ms\":%" PRIu64
               ",\"qnx_rx_mono_ns\":%" PRIu64 "}\n", ping_id, host_time_ms, rx_ns);
}

size_t enc_protocol_error(char *o, size_t cap, uint16_t reason, const char *detail)
{
    /* detail is a fixed string from this program, never client input. */
    return put(o, cap, HEAD "\"PROTOCOL_ERROR\"," REASON ",\"detail\":\"%.64s\"}\n",
               RN(reason), detail);
}
