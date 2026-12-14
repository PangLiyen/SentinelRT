/* UT-WIRE: parser, framer, limits, encoders, and every shared fixture if present. */
#include <dirent.h>
#include <stdio.h>
#include <string.h>

#include "ingress.h"
#include "test_util.h"

#define V "\"protocol_version\":1,"
#define PROP_BODY "\"session_id\":5,\"sequence_id\":1,\"requested_speed_mm_s\":600," \
    "\"requested_angular_mrad_s\":-100,\"confidence_milli\":900,\"requested_lease_ms\":150"
#define PROP "{" V "\"message_type\":\"AI_PROPOSAL\"," PROP_BODY "}"

static uint16_t parse(const char *s, role_t role)
{
    wire_msg_t m;
    return wire_parse(s, strlen(s), role, &m);
}

static void valid_messages(void)
{
    wire_msg_t m;
    const char *h = "{" V "\"message_type\":\"CLIENT_HELLO\",\"role\":\"PLANNER\",\"client_name\":\"p-1\"}";
    CHECK_EQ(wire_parse(h, strlen(h), ROLE_NONE, &m), RC_OK);
    CHECK_EQ(m.role, ROLE_PLANNER);
    CHECK(strcmp(m.client_name, "p-1") == 0);
    CHECK_EQ(wire_parse(PROP, strlen(PROP), ROLE_PLANNER, &m), RC_OK);
    CHECK_EQ(m.speed_mm_s, 600);
    CHECK_EQ(m.angular_mrad_s, -100);
    CHECK_EQ(m.confidence_milli, 900);
    CHECK_EQ(m.lease_ms, 150u);
    const char *s = "{" V "\"message_type\":\"SENSOR_UPDATE\",\"session_id\":4294967295,"
        "\"sensor_sequence_id\":2,\"obstacle_distance_mm\":20000,\"current_speed_mm_s\":0,"
        "\"current_angular_mrad_s\":0,\"sensor_valid\":true,\"host_time_ms\":1700000000000}";
    CHECK_EQ(wire_parse(s, strlen(s), ROLE_SIMULATOR, &m), RC_OK);
    CHECK_EQ(m.session_id, 4294967295u);
    CHECK_EQ(m.host_time_ms, 1700000000000ull);
    CHECK(m.sensor_valid);
    CHECK_EQ(parse("{" V "\"message_type\":\"SESSION_START\",\"request_id\":1}", ROLE_SIMULATOR), RC_OK);
    CHECK_EQ(parse("{" V "\"message_type\":\"RESET_REQUEST\",\"session_id\":1,\"request_id\":2}",
                   ROLE_OBSERVER), RC_OK);
    CHECK_EQ(parse(" {" V "\"message_type\":\"PING\",\"ping_id\":1,\"host_time_ms\":2} \r",
                   ROLE_PLANNER), RC_OK);
}

#define PING(body) "{" V "\"message_type\":\"PING\"," body "}"

static void invalid_messages(void)
{
    static const struct { const char *json; uint16_t want; } T[] = {
        {"", RC_PROTO_BAD_JSON},
        {"[]", RC_PROTO_BAD_JSON},
        {"{", RC_PROTO_BAD_JSON},
        {PROP "x", RC_PROTO_BAD_JSON},
        {PROP PROP, RC_PROTO_BAD_JSON},
        {PING("\"ping_id\":1,\"host_time_ms\":2,"), RC_PROTO_BAD_JSON},
        {PING("\"ping_id\":1 \"host_time_ms\":2"), RC_PROTO_BAD_JSON},
        {PING("\"ping_id\" 1,\"host_time_ms\":2"), RC_PROTO_BAD_JSON},
        {PING("\"ping_id\":NaN,\"host_time_ms\":2"), RC_PROTO_BAD_JSON},
        {PING("\"ping_id\":Infinity,\"host_time_ms\":2"), RC_PROTO_BAD_JSON},
        {PING("\"ping_id\":01,\"host_time_ms\":2"), RC_PROTO_BAD_JSON},
        {PING("\"ping_id\":+1,\"host_time_ms\":2"), RC_PROTO_BAD_JSON},
        {"\xff\xfe", RC_PROTO_BAD_FRAME},
        {"{\"message_type\":\"PING\"}", RC_PROTO_MISSING_FIELD},
        {"{\"protocol_version\":2,\"message_type\":\"PING\"}", RC_PROTO_UNSUPPORTED_VERSION},
        {"{\"protocol_version\":\"1\",\"message_type\":\"PING\"}", RC_PROTO_BAD_TYPE},
        {"{" V "\"message_type\":\"NOPE\"}", RC_PROTO_UNKNOWN_TYPE},
        {PING("\"ping_id\":1"), RC_PROTO_MISSING_FIELD},
        {PING("\"ping_id\":1,\"host_time_ms\":2,\"x\":3"), RC_PROTO_UNKNOWN_FIELD},
        {PING("\"ping_id\":1,\"ping_id\":1,\"host_time_ms\":2"), RC_PROTO_DUPLICATE_KEY},
        {PING("\"ping_id\":1.5,\"host_time_ms\":2"), RC_PROTO_BAD_TYPE},
        {PING("\"ping_id\":1e3,\"host_time_ms\":2"), RC_PROTO_BAD_TYPE},
        {PING("\"ping_id\":1e309,\"host_time_ms\":2"), RC_PROTO_BAD_TYPE},
        {PING("\"ping_id\":\"600\",\"host_time_ms\":2"), RC_PROTO_BAD_TYPE},
        {PING("\"ping_id\":true,\"host_time_ms\":2"), RC_PROTO_BAD_TYPE},
        {PING("\"ping_id\":null,\"host_time_ms\":2"), RC_PROTO_BAD_TYPE},
        {PING("\"ping_id\":[1],\"host_time_ms\":2"), RC_PROTO_BAD_TYPE},
        {PING("\"ping_id\":{},\"host_time_ms\":2"), RC_PROTO_BAD_TYPE},
        {PING("\"ping_id\":-1,\"host_time_ms\":2"), RC_PROTO_OUT_OF_RANGE},
        {PING("\"ping_id\":4294967296,\"host_time_ms\":2"), RC_PROTO_OUT_OF_RANGE},
        {PING("\"ping_id\":1,\"host_time_ms\":99999999999999999999"), RC_PROTO_OUT_OF_RANGE},
    };
    for (size_t i = 0; i < sizeof T / sizeof T[0]; i++) {
        uint16_t got = parse(T[i].json, ROLE_PLANNER);
        if (got != T[i].want) {
            fprintf(stderr, "case %zu: got %u want %u: %s\n", i, got, T[i].want, T[i].json);
        }
        CHECK_EQ(got, T[i].want);
    }
}

static void roles_and_ranges(void)
{
    CHECK_EQ(parse(PROP, ROLE_SIMULATOR), RC_PROTO_ROLE_VIOLATION);
    CHECK_EQ(parse(PROP, ROLE_NONE), RC_PROTO_ROLE_VIOLATION);
    CHECK_EQ(parse("{" V "\"message_type\":\"CLIENT_HELLO\",\"role\":\"ADMIN\",\"client_name\":\"a\"}",
                   ROLE_NONE), RC_PROTO_OUT_OF_RANGE);
    CHECK_EQ(parse("{" V "\"message_type\":\"CLIENT_HELLO\",\"role\":\"PLANNER\",\"client_name\":\"a b\"}",
                   ROLE_NONE), RC_PROTO_OUT_OF_RANGE);
    CHECK_EQ(parse("{" V "\"message_type\":\"AI_PROPOSAL\",\"session_id\":0,\"sequence_id\":1,"
                   "\"requested_speed_mm_s\":0,\"requested_angular_mrad_s\":0,\"confidence_milli\":0,"
                   "\"requested_lease_ms\":1}", ROLE_PLANNER), RC_PROTO_OUT_OF_RANGE);
    CHECK_EQ(parse("{" V "\"message_type\":\"AI_PROPOSAL\",\"session_id\":1,\"sequence_id\":1,"
                   "\"requested_speed_mm_s\":5001,\"requested_angular_mrad_s\":0,\"confidence_milli\":0,"
                   "\"requested_lease_ms\":1}", ROLE_PLANNER), RC_PROTO_OUT_OF_RANGE);
    wire_msg_t m;
    CHECK_EQ(wire_parse("{}\0{}", 5, ROLE_PLANNER, &m), RC_PROTO_BAD_JSON);
}

static void framing_and_limits(void)
{
    static framer_t f;
    static char big[3000];
    const char *p = "ab\ncd", *line;
    size_t n = 5, len;

    CHECK_EQ(framer_next(&f, &p, &n, 1024, &line, &len), FRAME_LINE);
    CHECK_EQ(len, 2u);
    CHECK_EQ(framer_next(&f, &p, &n, 1024, &line, &len), FRAME_NONE);
    p = "\n";
    n = 1;
    CHECK_EQ(framer_next(&f, &p, &n, 1024, &line, &len), FRAME_LINE);
    CHECK(len == 2 && memcmp(line, "cd", 2) == 0);

    memset(big, 'a', sizeof big);
    big[sizeof big - 3] = '\n';
    big[sizeof big - 2] = 'z';
    big[sizeof big - 1] = '\n';
    p = big;
    n = sizeof big;
    CHECK_EQ(framer_next(&f, &p, &n, 1024, &line, &len), FRAME_TOO_LARGE);
    CHECK_EQ(framer_next(&f, &p, &n, 1024, &line, &len), FRAME_LINE);
    CHECK(len == 1 && line[0] == 'z');

    static framer_t r;
    for (int i = 0; i < 50; i++) {
        CHECK(rate_allow(&r, ROLE_PLANNER, 1000));
    }
    CHECK(!rate_allow(&r, ROLE_PLANNER, 1001));
    CHECK(rate_allow(&r, ROLE_PLANNER, 1000 + 1000000000ull));
    for (int i = 0; i < 10; i++) {
        CHECK(error_allow(&r, 2000000000ull));
    }
    CHECK(!error_allow(&r, 2000000000ull));
}

static void encoders(void)
{
    char out[WIRE_OUT_MAX];
    msg_command_proposal_t p = {0};
    msg_safety_decision_t d = {0};
    d.reason_num = RC_SPEED_LIMIT;
    size_t n = enc_decision(out, sizeof out, &p, &d);
    CHECK(n > 0 && out[n - 1] == '\n');
    CHECK(strstr(out, "\"reason_code\":\"SPEED_LIMIT\",\"reason_num\":700") != NULL);
    CHECK(strstr(out, "\"decision\":\"REJECT\"") != NULL);
    CHECK_EQ(enc_decision(out, 20, &p, &d), 0u);
    uint8_t services[8] = {0};
    CHECK(enc_system_status(out, sizeof out, NULL, services, 0) > 0);
    CHECK(enc_hello_ack(out, sizeof out, ROLE_PLANNER) > 0);
    CHECK(strstr(out, "\"server\":\"qnx\"") != NULL);
}

/* Role B's fixtures. A file name contains the expected reason name for invalid frames. */
static void fixtures(const char *dir, bool valid)
{
    DIR *d = opendir(dir);
    struct dirent *e;
    int count = 0;

    if (d == NULL) {
        return;
    }
    while ((e = readdir(d)) != NULL) {
        char path[512], buf[4096];
        if (e->d_name[0] == '.') {
            continue;
        }
        snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
        FILE *f = fopen(path, "rb");
        if (f == NULL) {
            continue;
        }
        size_t n = fread(buf, 1, sizeof buf, f);
        fclose(f);
        while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r')) {
            n--;
        }
        bool any_ok = false, matched = false;
        for (int role = ROLE_NONE; role < ROLE_COUNT; role++) {
            wire_msg_t m;
            uint16_t r = wire_parse(buf, n, (role_t)role, &m);
            any_ok |= r == RC_OK;
            matched |= r != RC_OK && strstr(e->d_name, reason_name((reason_code_t)r)) != NULL;
        }
        if (valid ? !any_ok : !matched) {
            fprintf(stderr, "fixture failed: %s\n", path);
            test_failures++;
        }
        count++;
    }
    closedir(d);
    printf("     %d fixtures in %s\n", count, dir);
}

int main(void)
{
    RUN(valid_messages);
    RUN(invalid_messages);
    RUN(roles_and_ranges);
    RUN(framing_and_limits);
    RUN(encoders);
    fixtures("../shared/fixtures/valid_messages", true);
    fixtures("../shared/fixtures/invalid_messages", false);
    return test_failures ? 1 : 0;
}
