/* Header validation at IPC boundaries. Pure. */
#ifndef SENTINEL_PROTOCOL_VALIDATION_H
#define SENTINEL_PROTOCOL_VALIDATION_H

#include <stdbool.h>
#include <stddef.h>

#include "sentinel/message_types.h"

/* True only if msg is exactly expect_len bytes with a matching header. */
bool validate_hdr(const void *msg, size_t len, msg_type_t expect, size_t expect_len);

#endif
