/* MsgSend to core, guard, health and logger. Only ever sends downward (spec 3.1). */
#include "forwarder.h"

static const char *const NAMES[FWD_COUNT] = {
    SENTINEL_NAME_CORE, SENTINEL_NAME_GUARD, SENTINEL_NAME_HEALTH, SENTINEL_NAME_LOGGER};
static int coids[FWD_COUNT] = {-1, -1, -1, -1};

bool fwd_wait(fwd_target_t t)
{
    coids[t] = sentinel_name_open_retry(NAMES[t], 50);
    return coids[t] != -1;
}

bool fwd_send(fwd_target_t t, const void *m, size_t len, void *reply, size_t rlen)
{
    if (coids[t] == -1) {
        coids[t] = name_open(NAMES[t], 0);
        if (coids[t] == -1) {
            return false;
        }
    }
    if (MsgSend(coids[t], m, len, reply, rlen) == -1) {
        name_close(coids[t]);
        coids[t] = -1;
        return false;
    }
    return true;
}
