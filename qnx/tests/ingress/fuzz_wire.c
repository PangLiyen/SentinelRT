/* A-17: fuzz wire_parse() and the framer.
 *   libFuzzer: clang -fsanitize=fuzzer,address,undefined
 *   without clang: -DFUZZ_STANDALONE builds a seeded mutation driver (make -C qnx fuzz). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ingress.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    static framer_t f;
    const char *p = (const char *)data, *line;
    size_t n = size, len;
    wire_msg_t m;

    for (;;) {
        frame_result_t r = framer_next(&f, &p, &n, WIRE_MAX_FRAME, &line, &len);
        if (r == FRAME_NONE) {
            break;
        }
        for (int role = ROLE_NONE; r == FRAME_LINE && role < ROLE_COUNT; role++) {
            wire_parse(line, len, (role_t)role, &m);
        }
    }
    wire_parse((const char *)data, size, ROLE_PLANNER, &m);
    return 0;
}

#ifdef FUZZ_STANDALONE
static const char *const SEEDS[] = {
    "{\"protocol_version\":1,\"message_type\":\"CLIENT_HELLO\",\"role\":\"PLANNER\",\"client_name\":\"p\"}\n",
    "{\"protocol_version\":1,\"message_type\":\"AI_PROPOSAL\",\"session_id\":5,\"sequence_id\":1,"
    "\"requested_speed_mm_s\":600,\"requested_angular_mrad_s\":0,\"confidence_milli\":900,"
    "\"requested_lease_ms\":150}\n",
    "{\"protocol_version\":1,\"message_type\":\"SENSOR_UPDATE\",\"session_id\":5,\"sensor_sequence_id\":1,"
    "\"obstacle_distance_mm\":100,\"current_speed_mm_s\":0,\"current_angular_mrad_s\":0,"
    "\"sensor_valid\":true}\n",
    "{\"protocol_version\":1,\"message_type\":\"PING\",\"ping_id\":1,\"host_time_ms\":2}\n",
};
static const char *const TOKENS[] = {"{", "}", "[", "]", "\"", ",", ":", "\\", "\\u", "1e309",
                                     "NaN", "-", "null", "true", "\n", "\xff", "\xc0", "0", "."};

static uint64_t rng = 0x9e3779b97f4a7c15ull;
static size_t rnd(size_t n)
{
    rng ^= rng << 13;
    rng ^= rng >> 7;
    rng ^= rng << 17;
    return (size_t)(rng % n);
}

int main(int argc, char **argv)
{
    unsigned long iters = argc > 1 ? strtoul(argv[1], NULL, 10) : 1000000ul;
    static uint8_t buf[3000];

    for (unsigned long i = 0; i < iters; i++) {
        const char *seed = SEEDS[rnd(4)];
        size_t n = strlen(seed);
        memcpy(buf, seed, n);
        for (size_t m = 1 + rnd(8); m > 0; m--) {
            size_t at = rnd(n + 1);
            switch (rnd(5)) {
            case 0: if (at < n) buf[at] = (uint8_t)rnd(256); break;
            case 1: n = at; break;
            case 2: {
                const char *t = TOKENS[rnd(sizeof TOKENS / sizeof TOKENS[0])];
                size_t l = strlen(t);
                if (n + l < sizeof buf) {
                    memmove(buf + at + l, buf + at, n - at);
                    memcpy(buf + at, t, l);
                    n += l;
                }
                break;
            }
            case 3: if (at < n) { memmove(buf + at, buf + at + 1, n - at - 1); n--; } break;
            default:
                if (n * 2 < sizeof buf) {
                    memcpy(buf + n, buf, n);
                    n *= 2;
                }
            }
        }
        /* Exact-size heap copy so ASan sees any over-read. */
        uint8_t *exact = malloc(n ? n : 1);
        if (exact == NULL) {
            return 1;
        }
        memcpy(exact, buf, n);
        LLVMFuzzerTestOneInput(exact, n);
        free(exact);
    }
    printf("fuzz_wire: %lu inputs, no sanitizer findings\n", iters);
    return 0;
}
#endif
