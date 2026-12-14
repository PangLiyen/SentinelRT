/* Ingress connections to the other services (QNX only). */
#ifndef SENTINEL_FORWARDER_H
#define SENTINEL_FORWARDER_H

#include <stdbool.h>

#include "sentinel/ipc_util.h"

typedef enum { FWD_CORE, FWD_GUARD, FWD_HEALTH, FWD_LOGGER, FWD_COUNT } fwd_target_t;

/* Startup: retries for 5 s. */
bool fwd_wait(fwd_target_t t);
/* One attempt, reconnecting if needed. */
bool fwd_send(fwd_target_t t, const void *m, size_t len, void *reply, size_t rlen);

#endif
