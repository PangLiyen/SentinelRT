#include "sentinel/protocol_validation.h"

#include <string.h>

bool validate_hdr(const void *msg, size_t len, msg_type_t expect, size_t expect_len)
{
    sentinel_hdr_t hdr;

    if (msg == NULL || len != expect_len || len < sizeof hdr) {
        return false;
    }
    memcpy(&hdr, msg, sizeof hdr); /* msg may be unaligned */

    return hdr.type == (uint16_t)expect
        && hdr.version == SENTINEL_PROTO_VERSION
        && hdr.length == len;
}
