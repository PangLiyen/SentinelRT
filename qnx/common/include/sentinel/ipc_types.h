/* Common IPC header, service IDs and state enums. Pure (no QNX headers).
 * DRAFT until protocol freeze (M1). */
#ifndef SENTINEL_IPC_TYPES_H
#define SENTINEL_IPC_TYPES_H

#include <stdint.h>

#define SENTINEL_PROTO_VERSION 1u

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
    SVC_LOGGER
} service_id_t;

typedef enum {
    SS_BOOT_SELF_TEST = 0,
    SS_READY,
    SS_ACTIVE,
    SS_DEGRADED,
    SS_ESTOP_LATCHED,
    SS_RECOVERY_CHECK
} safety_state_t;

typedef enum {
    LEASE_NONE = 0,
    LEASE_ACTIVE,
    LEASE_EXPIRED,
    LEASE_REVOKED
} lease_state_t;

typedef enum {
    GUARD_OK = 0,
    GUARD_CORE_LOST
} guard_state_t;

#endif
