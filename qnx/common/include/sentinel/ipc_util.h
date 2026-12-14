/* QNX-only IPC helpers (spec 6.1). */
#ifndef SENTINEL_IPC_UTIL_H
#define SENTINEL_IPC_UTIL_H

#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>

#include "sentinel/ipc_types.h"
#include "sentinel/pulse_codes.h"
#include "sentinel/ring.h"

typedef enum {
    RX_PULSE,   /* buf holds a struct _pulse */
    RX_MSG,     /* rcvid must be replied to; info->msglen >= sizeof(sentinel_hdr_t) */
    RX_HANDLED  /* nothing for the caller to do */
} rx_kind_t;

uint64_t now_ns(void);
void sleep_ms(unsigned ms);
/* name_open() every 100 ms, up to tries times. Returns coid or -1. */
int sentinel_name_open_retry(const char *name, unsigned tries);
/* Periodic pulse on chid. Returns 0 or -1. */
int sentinel_timer_pulse_start(int chid, unsigned period_ms, int code);
/* MsgReceive that answers _IO_CONNECT, rejects runts and releases disconnected scoids. */
rx_kind_t sentinel_receive(name_attach_t *att, void *buf, size_t len, int *rcvid,
                           struct _msg_info *info);

/* Low-priority thread: drains a ring to the logger and sends heartbeats to the monitor. */
typedef struct {
    ring_t *ring;              /* may be NULL (heartbeat only) */
    service_id_t svc;
    unsigned hb_period_ms;     /* 0 = no heartbeat */
    _Atomic uint64_t alive_ns; /* main loop stores now_ns(); heartbeat stops when stale */
    atomic_uint logger_lost;   /* times the logger connection was lost */
    atomic_uint send_dropped;  /* events discarded because the logger was gone */
} event_sender_t;

int event_sender_start(event_sender_t *s, ring_t *ring, service_id_t svc, unsigned hb_period_ms);

#endif
