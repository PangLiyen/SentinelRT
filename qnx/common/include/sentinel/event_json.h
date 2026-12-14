/* Event record to one JSON line, shared by ingress (wire) and logger (file). Pure. */
#ifndef SENTINEL_EVENT_JSON_H
#define SENTINEL_EVENT_JSON_H

#include <stddef.h>

#include "sentinel/message_types.h"

/* Returns the length including the newline, or 0 if it did not fit. */
size_t enc_event(char *out, size_t cap, const msg_event_t *e);

#endif
