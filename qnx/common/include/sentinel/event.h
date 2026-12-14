/* Event record and header construction. Pure. */
#ifndef SENTINEL_EVENT_H
#define SENTINEL_EVENT_H

#include <string.h>

#include "sentinel/message_types.h"

static inline void msg_hdr_init(sentinel_hdr_t *h, msg_type_t type, size_t len)
{
    h->type = (uint16_t)type;
    h->version = SENTINEL_PROTO_VERSION;
    h->length = (uint32_t)len;
}

static inline msg_event_t event_make(event_type_t type, service_id_t source,
                                     severity_t severity, uint64_t now_ns)
{
    msg_event_t e;
    memset(&e, 0, sizeof e);
    msg_hdr_init(&e.hdr, MSG_EVENT, sizeof e);
    e.event_type = (uint16_t)type;
    e.source = (uint16_t)source;
    e.severity = (uint16_t)severity;
    e.mono_ns = now_ns;
    return e;
}

#endif
