/* Common IPC header, service IDs, state, fault and event enums. Pure (no QNX headers).
 * Draft for protocol freeze (M1, A-03). */
#ifndef SENTINEL_IPC_TYPES_H
#define SENTINEL_IPC_TYPES_H

#include <stdint.h>

#define SENTINEL_PROTO_VERSION 1u

#define SENTINEL_NAME_GUARD  "sentinel/guard"
#define SENTINEL_NAME_CORE   "sentinel/core"
#define SENTINEL_NAME_HEALTH "sentinel/health"
#define SENTINEL_NAME_LOGGER "sentinel/logger"

typedef struct {
    uint16_t type;      /* msg_type_t, >= 0x1000 */
    uint16_t version;   /* SENTINEL_PROTO_VERSION */
    uint32_t length;    /* total bytes including header */
} sentinel_hdr_t;

_Static_assert(sizeof(sentinel_hdr_t) == 8, "sentinel_hdr_t size");

typedef enum {
    SVC_INGRESS = 1,
    SVC_CORE,
    SVC_GUARD,
    SVC_HEALTH,
    SVC_LOGGER,
    SVC_COUNT
} service_id_t;

#define SVC_BIT(s) (1u << (s))

typedef enum { SVC_OK = 0, SVC_LATE, SVC_LOST } service_status_t;

typedef enum {
    SS_BOOT_SELF_TEST = 0,
    SS_READY,
    SS_ACTIVE,
    SS_DEGRADED,
    SS_ESTOP_LATCHED,
    SS_RECOVERY_CHECK,
    SS_COUNT
} safety_state_t;

typedef enum { LEASE_NONE = 0, LEASE_ACTIVE, LEASE_EXPIRED, LEASE_REVOKED } lease_state_t;

typedef enum { GUARD_OK = 0, GUARD_CORE_LOST } guard_state_t;

/* Spec 5.3 */
typedef enum {
    F_NONE = 0,
    F_CONFIG_INVALID,
    F_SENSOR_STALE,
    F_SENSOR_INVALID,
    F_PLANNER_TIMEOUT,
    F_IMMINENT_COLLISION,
    F_GUARD_LOST,
    F_GUARD_UNEXPECTED_REJECT,
    F_INGRESS_LOST,
    F_HEALTH_MONITOR_LOST,
    F_LOGGER_LOST,
    F_CORE_LOST,
    F_COUNT
} fault_code_t;

typedef enum { SEV_INFO = 0, SEV_WARNING, SEV_DEGRADED, SEV_CRITICAL } severity_t;

/* Spec 6.6 */
typedef enum {
    EVT_PROPOSAL_DECISION = 1,
    EVT_STATE_CHANGE,
    EVT_FAULT_RAISED,
    EVT_FAULT_CLEARED,
    EVT_AUTH_ISSUED,
    EVT_AUTH_REJECTED_BY_GUARD,
    EVT_LEASE_EXPIRED,
    EVT_LEASE_REVOKED,
    EVT_RESET_RESULT,
    EVT_SERVICE_HEALTH,
    EVT_SESSION_STARTED,
    EVT_COUNT
} event_type_t;

static inline severity_t fault_severity(fault_code_t f)
{
    switch (f) {
    case F_CONFIG_INVALID:
    case F_IMMINENT_COLLISION:
    case F_GUARD_LOST:
    case F_GUARD_UNEXPECTED_REJECT:
    case F_CORE_LOST:
        return SEV_CRITICAL;
    case F_SENSOR_STALE:
    case F_SENSOR_INVALID:
    case F_PLANNER_TIMEOUT:
    case F_INGRESS_LOST:
    case F_HEALTH_MONITOR_LOST:
        return SEV_DEGRADED;
    case F_LOGGER_LOST:
        return SEV_WARNING;
    default:
        return SEV_INFO;
    }
}

static inline const char *fault_name(unsigned f)
{
    static const char *const n[F_COUNT] = {
        "NONE", "F_CONFIG_INVALID", "F_SENSOR_STALE", "F_SENSOR_INVALID",
        "F_PLANNER_TIMEOUT", "F_IMMINENT_COLLISION", "F_GUARD_LOST",
        "F_GUARD_UNEXPECTED_REJECT", "F_INGRESS_LOST", "F_HEALTH_MONITOR_LOST",
        "F_LOGGER_LOST", "F_CORE_LOST"};
    return f < F_COUNT ? n[f] : "UNKNOWN";
}

static inline const char *safety_state_name(unsigned s)
{
    static const char *const n[SS_COUNT] = {"BOOT_SELF_TEST", "READY", "ACTIVE",
                                            "DEGRADED", "ESTOP_LATCHED", "RECOVERY_CHECK"};
    return s < SS_COUNT ? n[s] : "UNKNOWN";
}

static inline const char *service_name(unsigned s)
{
    static const char *const n[SVC_COUNT] = {"?", "ingress", "core", "guard", "health", "logger"};
    return s < SVC_COUNT ? n[s] : "?";
}

static inline const char *event_type_name(unsigned e)
{
    static const char *const n[EVT_COUNT] = {
        "?", "PROPOSAL_DECISION", "STATE_CHANGE", "FAULT_RAISED", "FAULT_CLEARED",
        "AUTH_ISSUED", "AUTH_REJECTED_BY_GUARD", "LEASE_EXPIRED", "LEASE_REVOKED",
        "RESET_RESULT", "SERVICE_HEALTH", "SESSION_STARTED"};
    return e < EVT_COUNT ? n[e] : "?";
}

#endif
