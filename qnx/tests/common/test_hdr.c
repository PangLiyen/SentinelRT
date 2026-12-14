/* UT-HDR: wrong type, version, length short/long. */
#include "sentinel/protocol_validation.h"
#include "test_util.h"

static msg_actuator_authorize_t valid_msg(void)
{
    msg_actuator_authorize_t m = {0};
    m.hdr.type = MSG_ACTUATOR_AUTHORIZE;
    m.hdr.version = SENTINEL_PROTO_VERSION;
    m.hdr.length = sizeof m;
    return m;
}

static bool check(const msg_actuator_authorize_t *m, size_t len)
{
    return validate_hdr(m, len, MSG_ACTUATOR_AUTHORIZE, sizeof *m);
}

static void accepts_valid(void)
{
    msg_actuator_authorize_t m = valid_msg();
    CHECK(check(&m, sizeof m));
}

static void rejects_wrong_type(void)
{
    msg_actuator_authorize_t m = valid_msg();
    m.hdr.type = MSG_ACTUATOR_REVOKE;
    CHECK(!check(&m, sizeof m));
}

static void rejects_wrong_version(void)
{
    msg_actuator_authorize_t m = valid_msg();
    m.hdr.version++;
    CHECK(!check(&m, sizeof m));
}

static void rejects_wrong_length(void)
{
    msg_actuator_authorize_t m = valid_msg();
    CHECK(!check(&m, sizeof m - 1));
    CHECK(!check(&m, sizeof m + 1));
    CHECK(!check(&m, 0));
    m.hdr.length--;
    CHECK(!check(&m, sizeof m));
}

static void rejects_null(void)
{
    CHECK(!validate_hdr(NULL, sizeof(msg_actuator_authorize_t),
                        MSG_ACTUATOR_AUTHORIZE, sizeof(msg_actuator_authorize_t)));
}

int main(void)
{
    RUN(accepts_valid);
    RUN(rejects_wrong_type);
    RUN(rejects_wrong_version);
    RUN(rejects_wrong_length);
    RUN(rejects_null);
    return test_failures ? 1 : 0;
}
