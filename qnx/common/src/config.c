/* JSON config load and bounds/cross-field validation with jsmn (A-05, spec 8). Pure. */
#include "sentinel/config.h"

#include <stdio.h>
#include <string.h>

#define JSMN_STATIC
#define JSMN_STRICT
#include "jsmn.h"

#define MAX_TOKENS 128
#define MAX_CONFIG_BYTES 4096

typedef enum { K_INT, K_BOOL, K_STR } kind_t;

typedef struct {
    const char *section, *name;
    kind_t kind;
    size_t offset;
    int32_t max; /* minimum is always 1 */
} field_t;

#define F(sec, fld, kind, max) {#sec, #fld, kind, offsetof(sentinel_config_t, sec.fld), max}

static const field_t FIELDS[] = {
    F(core, max_speed_mm_s, K_INT, 5000),
    F(core, max_accel_mm_s2, K_INT, 100000),
    F(core, max_decel_mm_s2, K_INT, 100000),
    F(core, max_angular_mrad_s, K_INT, 10000),
    F(core, max_sensor_age_ms, K_INT, 5000),
    F(core, max_proposal_age_ms, K_INT, 5000),
    F(core, max_authorization_lease_ms, K_INT, 5000),
    F(core, planner_timeout_ms, K_INT, 60000),
    F(core, reaction_budget_ms, K_INT, 20000),
    F(core, stopping_margin_mm, K_INT, 20000),
    F(core, hard_min_clearance_mm, K_INT, 20000),
    F(guard, max_speed_mm_s, K_INT, 5000),
    F(guard, max_angular_mrad_s, K_INT, 10000),
    F(guard, max_lease_ms, K_INT, 5000),
    F(guard, control_tick_ms, K_INT, 1000),
    F(guard, fast_stop_on_core_disconnect, K_BOOL, 0),
    F(health, heartbeat_period_ms, K_INT, 10000),
    F(health, heartbeat_timeout_ms, K_INT, 60000),
    F(ingress, listen_addr, K_STR, 0),
    F(ingress, listen_port, K_INT, 65535),
    F(ingress, network_max_frame_bytes, K_INT, 1024),
    F(ingress, max_connections, K_INT, 3),
};
#define NFIELDS (sizeof FIELDS / sizeof FIELDS[0])

static bool fail(char *err, size_t errlen, const char *what, const char *detail)
{
    snprintf(err, errlen, "%s: %s", what, detail);
    return false;
}

static bool tok_eq(const char *js, const jsmntok_t *t, const char *s)
{
    size_t n = (size_t)(t->end - t->start);
    return t->type == JSMN_STRING && strlen(s) == n && memcmp(js + t->start, s, n) == 0;
}

/* Index of the token after the value starting at i. */
static int skip(const jsmntok_t *t, int n, int i)
{
    int left = 1;
    while (left > 0 && i < n) {
        left += t[i].size - 1;
        i++;
    }
    return i;
}

static bool parse_int(const char *js, const jsmntok_t *t, int32_t max, int32_t *out)
{
    int64_t v = 0;
    if (t->type != JSMN_PRIMITIVE || t->start == t->end) {
        return false;
    }
    for (int i = t->start; i < t->end; i++) {
        if (js[i] < '0' || js[i] > '9') {
            return false;
        }
        v = v * 10 + (js[i] - '0');
        if (v > max) {
            return false;
        }
    }
    if (v < 1) {
        return false;
    }
    *out = (int32_t)v;
    return true;
}

static bool set_field(const char *js, const jsmntok_t *t, const field_t *f, sentinel_config_t *cfg)
{
    char *dst = (char *)cfg + f->offset;
    size_t n = (size_t)(t->end - t->start);

    switch (f->kind) {
    case K_INT:
        return parse_int(js, t, f->max, (int32_t *)(void *)dst);
    case K_BOOL:
        if (t->type == JSMN_PRIMITIVE && n == 4 && memcmp(js + t->start, "true", 4) == 0) {
            *(bool *)dst = true;
            return true;
        }
        if (t->type == JSMN_PRIMITIVE && n == 5 && memcmp(js + t->start, "false", 5) == 0) {
            *(bool *)dst = false;
            return true;
        }
        return false;
    case K_STR:
        if (t->type != JSMN_STRING || n == 0 || n >= sizeof cfg->ingress.listen_addr) {
            return false;
        }
        memcpy(dst, js + t->start, n);
        dst[n] = '\0';
        return true;
    }
    return false;
}

static bool cross_check(const sentinel_config_t *c, char *err, size_t errlen)
{
    if (c->guard.max_lease_ms < c->core.max_authorization_lease_ms) {
        return fail(err, errlen, "cross-field", "guard.max_lease_ms < core.max_authorization_lease_ms");
    }
    if (c->guard.max_speed_mm_s < c->core.max_speed_mm_s) {
        return fail(err, errlen, "cross-field", "guard.max_speed_mm_s < core.max_speed_mm_s");
    }
    if (c->guard.max_angular_mrad_s < c->core.max_angular_mrad_s) {
        return fail(err, errlen, "cross-field", "guard.max_angular_mrad_s < core.max_angular_mrad_s");
    }
    if (c->core.reaction_budget_ms < c->core.max_authorization_lease_ms
        + c->core.max_sensor_age_ms + c->guard.control_tick_ms) {
        return fail(err, errlen, "cross-field", "reaction_budget_ms too small");
    }
    if (c->health.heartbeat_timeout_ms <= c->health.heartbeat_period_ms) {
        return fail(err, errlen, "cross-field", "heartbeat_timeout_ms <= heartbeat_period_ms");
    }
    return true;
}

bool config_parse(const char *json, size_t len, sentinel_config_t *cfg, char *err, size_t errlen)
{
    jsmn_parser p;
    jsmntok_t t[MAX_TOKENS];
    bool seen[NFIELDS] = {false};
    bool seen_version = false;

    memset(cfg, 0, sizeof *cfg);
    jsmn_init(&p);
    int n = jsmn_parse(&p, json, len, t, MAX_TOKENS);
    if (n < 1 || t[0].type != JSMN_OBJECT) {
        return fail(err, errlen, "config", "not a JSON object");
    }
    int i = 1;
    for (int k = 0; k < t[0].size; k++) {
        const jsmntok_t *key = &t[i];
        if (i + 1 >= n || key->type != JSMN_STRING) {
            return fail(err, errlen, "config", "malformed");
        }
        const jsmntok_t *val = &t[i + 1];
        if (tok_eq(json, key, "_comment")) {
            i = skip(t, n, i + 1);
            continue;
        }
        if (tok_eq(json, key, "config_version")) {
            int32_t v;
            if (seen_version || !parse_int(json, val, 1, &v)) {
                return fail(err, errlen, "config_version", "must appear once and equal 1");
            }
            seen_version = true;
            i += 2;
            continue;
        }
        const char *section = NULL;
        for (size_t f = 0; f < NFIELDS; f++) {
            if (tok_eq(json, key, FIELDS[f].section)) {
                section = FIELDS[f].section;
                break;
            }
        }
        if (section == NULL || val->type != JSMN_OBJECT) {
            return fail(err, errlen, "config", "unknown key or section is not an object");
        }
        int j = i + 2;
        for (int m = 0; m < val->size; m++, j += 2) {
            if (j + 1 >= n || t[j].type != JSMN_STRING) {
                return fail(err, errlen, section, "malformed");
            }
            size_t f;
            for (f = 0; f < NFIELDS; f++) {
                if (strcmp(FIELDS[f].section, section) == 0 && tok_eq(json, &t[j], FIELDS[f].name)) {
                    break;
                }
            }
            if (f == NFIELDS) {
                return fail(err, errlen, section, "unknown key");
            }
            if (seen[f]) {
                return fail(err, errlen, FIELDS[f].name, "duplicate key");
            }
            if (!set_field(json, &t[j + 1], &FIELDS[f], cfg)) {
                return fail(err, errlen, FIELDS[f].name, "wrong type or out of range");
            }
            seen[f] = true;
        }
        i = skip(t, n, i + 1);
    }
    if (!seen_version) {
        return fail(err, errlen, "config_version", "missing");
    }
    for (size_t f = 0; f < NFIELDS; f++) {
        if (!seen[f]) {
            return fail(err, errlen, FIELDS[f].name, "missing");
        }
    }
    return cross_check(cfg, err, errlen);
}

bool config_load(const char *path, sentinel_config_t *cfg, char *err, size_t errlen)
{
    char buf[MAX_CONFIG_BYTES];
    FILE *f = fopen(path, "rb");
    if (f == NULL) {
        return fail(err, errlen, path, "cannot open");
    }
    size_t n = fread(buf, 1, sizeof buf, f);
    int bad = ferror(f) || n == sizeof buf;
    fclose(f);
    if (bad) {
        return fail(err, errlen, path, "read error or file too large");
    }
    return config_parse(buf, n, cfg, err, errlen);
}
