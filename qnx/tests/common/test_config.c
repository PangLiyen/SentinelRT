/* UT-CFG: valid example, each missing and out-of-range field, cross-field rules, unknown keys. */
#include <stdio.h>
#include <string.h>

#include "sentinel/config.h"
#include "test_util.h"

static char example[4096];
static const char *const KEYS[] = {
    "max_speed_mm_s", "max_accel_mm_s2", "max_decel_mm_s2", "max_angular_mrad_s",
    "max_sensor_age_ms", "max_proposal_age_ms", "max_authorization_lease_ms",
    "planner_timeout_ms", "reaction_budget_ms", "stopping_margin_mm", "hard_min_clearance_mm",
    "max_lease_ms", "control_tick_ms", "fast_stop_on_core_disconnect", "heartbeat_period_ms",
    "heartbeat_timeout_ms", "listen_addr", "listen_port", "network_max_frame_bytes",
    "max_connections", "config_version"};

static bool parses(const char *json)
{
    sentinel_config_t c;
    char err[128];
    return config_parse(json, strlen(json), &c, err, sizeof err);
}

/* Copy of the example with the value of the nth "key" replaced, or the key renamed. */
static const char *edit(const char *key, const char *value, const char *rename, int nth)
{
    static char out[4096];
    char pat[64];
    snprintf(pat, sizeof pat, "\"%s\":", key);
    const char *p = example;
    for (int i = 0; i <= nth && p != NULL; i++) {
        p = strstr(i ? p + 1 : p, pat);
    }
    CHECK(p != NULL);
    if (p == NULL) {
        return example;
    }
    const char *v = p + strlen(pat);
    const char *end = v + strcspn(v, ",}\n");
    if (rename != NULL) {
        snprintf(out, sizeof out, "%.*s\"%s\":%s", (int)(p - example), example, rename, v);
    } else {
        snprintf(out, sizeof out, "%.*s %s%s", (int)(v - example), example, value, end);
    }
    return out;
}

static void valid_example(void)
{
    sentinel_config_t c;
    char err[128];
    CHECK(config_parse(example, strlen(example), &c, err, sizeof err));
    CHECK_EQ(c.core.max_speed_mm_s, 1200);
    CHECK_EQ(c.guard.max_lease_ms, 250);
    CHECK_EQ(c.ingress.listen_port, 7700);
    CHECK(!c.guard.fast_stop_on_core_disconnect);
}

static void missing_each_field(void)
{
    for (size_t i = 0; i < sizeof KEYS / sizeof KEYS[0]; i++) {
        CHECK(!parses(edit(KEYS[i], NULL, "_gone", 0)));
    }
}

static void out_of_range_each_field(void)
{
    for (size_t i = 0; i < sizeof KEYS / sizeof KEYS[0]; i++) {
        const char *bad = strcmp(KEYS[i], "listen_addr") == 0 ? "\"\"" : "0";
        CHECK(!parses(edit(KEYS[i], bad, NULL, 0)));
        CHECK(!parses(edit(KEYS[i], "-1", NULL, 0)));
        CHECK(!parses(edit(KEYS[i], "1.5", NULL, 0)));
    }
}

static void cross_field(void)
{
    CHECK(!parses(edit("max_lease_ms", "199", NULL, 0)));
    CHECK(!parses(edit("max_speed_mm_s", "1199", NULL, 1)));
    CHECK(!parses(edit("max_angular_mrad_s", "1499", NULL, 1)));
    CHECK(!parses(edit("reaction_budget_ms", "359", NULL, 0)));
    CHECK(parses(edit("reaction_budget_ms", "360", NULL, 0)));
    CHECK(!parses(edit("heartbeat_timeout_ms", "100", NULL, 0)));
}

static void unknown_and_garbage(void)
{
    CHECK(!parses(edit("control_tick_ms", NULL, "control_tik_ms", 0)));
    CHECK(!parses("{\"config_version\":1,\"extra\":{}}"));
    CHECK(!parses(""));
    CHECK(!parses("[]"));
    CHECK(!parses("{"));
}

int main(int argc, char **argv)
{
    FILE *f = fopen(argc > 1 ? argv[1] : "../configs/safety_policy.example.json", "rb");
    if (f == NULL || fread(example, 1, sizeof example - 1, f) == 0) {
        fputs("cannot read example config\n", stderr);
        return 1;
    }
    fclose(f);
    RUN(valid_example);
    RUN(missing_each_field);
    RUN(out_of_range_each_field);
    RUN(cross_field);
    RUN(unknown_and_garbage);
    return test_failures ? 1 : 0;
}
