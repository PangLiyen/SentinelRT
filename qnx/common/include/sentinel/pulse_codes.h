/* Pulse codes. QNX-only: kept out of ipc_types.h so pure files stay host-buildable. */
#ifndef SENTINEL_PULSE_CODES_H
#define SENTINEL_PULSE_CODES_H

#include <sys/neutrino.h>

enum {
    PULSE_TIMER_TICK     = _PULSE_CODE_MINAVAIL + 0,
    PULSE_HEARTBEAT      = _PULSE_CODE_MINAVAIL + 1, /* value = service_id */
    PULSE_HEALTH_CHANGED = _PULSE_CODE_MINAVAIL + 2  /* value = health bitmask */
};

#endif
