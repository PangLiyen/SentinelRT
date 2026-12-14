/* Strict NDJSON parser and schema checks (A-08, spec 6.4, 5.4). Pure.
 * jsmn only tokenises; all punctuation, literal and type checks happen here. */
#include <string.h>

#include "ingress.h"

#define JSMN_STATIC
#define JSMN_STRICT
#include "jsmn.h"

#define MAX_TOKENS 40
#define MAX_PAIRS  16

typedef enum { T_VERSION, T_MSGTYPE, T_ROLE, T_NAME, T_UINT, T_INT, T_BOOL } ftype_t;

typedef struct {
    const char *name;
    ftype_t type;
    int64_t min, max;
    size_t offset, size; /* destination in wire_msg_t */
    bool optional;
} field_t;

#define DST(m) offsetof(wire_msg_t, m), sizeof(((wire_msg_t *)0)->m)
#define U32(n, m, lo)        {n, T_UINT, lo, UINT32_MAX, DST(m), false}
#define INT(n, m, lo, hi)    {n, T_INT, lo, hi, DST(m), false}
#define HOST_TIME(opt)       {"host_time_ms", T_UINT, 0, INT64_MAX, DST(host_time_ms), opt}
#define END                  {NULL, T_UINT, 0, 0, 0, 0, false}

static const field_t F_HELLO[] = {
    {"role", T_ROLE, 0, 0, DST(role), false},
    {"client_name", T_NAME, 0, 0, DST(client_name), false}, END};
static const field_t F_SESSION[] = {U32("request_id", request_id, 0), END};
static const field_t F_SENSOR[] = {
    U32("session_id", session_id, 1),
    U32("sensor_sequence_id", sensor_seq, 1),
    INT("obstacle_distance_mm", distance_mm, WIRE_DISTANCE_MIN_MM, WIRE_DISTANCE_MAX_MM),
    INT("current_speed_mm_s", speed_mm_s, WIRE_SPEED_MIN_MM_S, WIRE_SPEED_MAX_MM_S),
    INT("current_angular_mrad_s", angular_mrad_s, WIRE_ANGULAR_MIN_MRAD_S, WIRE_ANGULAR_MAX_MRAD_S),
    {"sensor_valid", T_BOOL, 0, 1, DST(sensor_valid), false},
    HOST_TIME(true), END};
static const field_t F_PROPOSAL[] = {
    U32("session_id", session_id, 1),
    U32("sequence_id", sequence_id, 1),
    INT("requested_speed_mm_s", speed_mm_s, WIRE_SPEED_MIN_MM_S, WIRE_SPEED_MAX_MM_S),
    INT("requested_angular_mrad_s", angular_mrad_s, WIRE_ANGULAR_MIN_MRAD_S, WIRE_ANGULAR_MAX_MRAD_S),
    {"confidence_milli", T_UINT, 0, WIRE_CONFIDENCE_MAX, DST(confidence_milli), false},
    {"requested_lease_ms", T_UINT, WIRE_LEASE_MIN_MS, WIRE_LEASE_MAX_MS, DST(lease_ms), false},
    HOST_TIME(true), END};
static const field_t F_RESET[] = {
    U32("session_id", session_id, 1), U32("request_id", request_id, 0), END};
static const field_t F_PING[] = {U32("ping_id", ping_id, 0), HOST_TIME(false), END};

#define R(r) (1u << (r))
static const struct {
    const char *name;
    unsigned roles;
    const field_t *fields;
} TYPES[W_COUNT] = {
    [W_CLIENT_HELLO]  = {"CLIENT_HELLO", R(ROLE_NONE), F_HELLO},
    [W_SESSION_START] = {"SESSION_START", R(ROLE_SIMULATOR), F_SESSION},
    [W_SENSOR_UPDATE] = {"SENSOR_UPDATE", R(ROLE_SIMULATOR), F_SENSOR},
    [W_AI_PROPOSAL]   = {"AI_PROPOSAL", R(ROLE_PLANNER), F_PROPOSAL},
    [W_RESET_REQUEST] = {"RESET_REQUEST", R(ROLE_SIMULATOR) | R(ROLE_OBSERVER), F_RESET},
    [W_PING]          = {"PING", R(ROLE_SIMULATOR) | R(ROLE_PLANNER) | R(ROLE_OBSERVER), F_PING},
};

static const char *const ROLES[ROLE_COUNT] = {"", "SIMULATOR", "PLANNER", "OBSERVER"};

const char *role_name(role_t r)
{
    return r > ROLE_NONE && r < ROLE_COUNT ? ROLES[r] : "NONE";
}

static bool utf8_ok(const unsigned char *s, size_t n)
{
    for (size_t i = 0; i < n;) {
        unsigned c = s[i];
        size_t len;
        uint32_t cp, min;
        if (c < 0x80) {
            i++;
            continue;
        }
        if ((c & 0xe0) == 0xc0) {
            len = 2, cp = c & 0x1f, min = 0x80;
        } else if ((c & 0xf0) == 0xe0) {
            len = 3, cp = c & 0x0f, min = 0x800;
        } else if ((c & 0xf8) == 0xf0) {
            len = 4, cp = c & 0x07, min = 0x10000;
        } else {
            return false;
        }
        if (i + len > n) {
            return false;
        }
        for (size_t k = 1; k < len; k++) {
            if ((s[i + k] & 0xc0) != 0x80) {
                return false;
            }
            cp = (cp << 6) | (s[i + k] & 0x3f);
        }
        if (cp < min || cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff)) {
            return false;
        }
        i += len;
    }
    return true;
}

/* Skips whitespace from *pos, then requires ch (0 = require end of input). */
static bool punct(const char *s, size_t n, size_t *pos, char ch)
{
    size_t i = *pos;
    while (i < n && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n')) {
        i++;
    }
    if (ch == 0) {
        *pos = i;
        return i == n;
    }
    if (i >= n || s[i] != ch) {
        return false;
    }
    *pos = i + 1;
    return true;
}

/* Exactly the JSON number grammar. Sets *integer if there is no fraction or exponent. */
static bool number_ok(const char *s, size_t n, bool *integer)
{
    size_t i = 0;
    *integer = true;
#define DIGITS()                                                \
    do {                                                        \
        size_t st = i;                                          \
        while (i < n && s[i] >= '0' && s[i] <= '9') i++;        \
        if (i == st) return false;                              \
    } while (0)
    if (i < n && s[i] == '-') i++;
    if (i < n && s[i] == '0') i++;
    else DIGITS();
    if (i < n && s[i] == '.') {
        i++;
        *integer = false;
        DIGITS();
    }
    if (i < n && (s[i] == 'e' || s[i] == 'E')) {
        i++;
        *integer = false;
        if (i < n && (s[i] == '+' || s[i] == '-')) i++;
        DIGITS();
    }
#undef DIGITS
    return i == n;
}

static bool lit(const char *s, size_t n, const char *w)
{
    return strlen(w) == n && memcmp(s, w, n) == 0;
}

typedef struct {
    const char *key, *val;
    size_t klen, vlen;
    jsmntype_t vtype;
} pair_t;

/* Syntax of one flat object. Nested values are reported as PROTO_BAD_TYPE. */
static uint16_t split(const char *s, size_t n, pair_t *pairs, int *count)
{
    jsmn_parser p;
    jsmntok_t t[MAX_TOKENS];
    size_t pos = 0;

    jsmn_init(&p);
    int nt = jsmn_parse(&p, s, n, t, MAX_TOKENS);
    if (nt < 1 || t[0].type != JSMN_OBJECT || !punct(s, n, &pos, '{')) {
        return RC_PROTO_BAD_JSON;
    }
    int i = 1;
    *count = 0;
    while (i < nt) {
        const jsmntok_t *k = &t[i], *v = &t[i + 1];
        if (*count && !punct(s, n, &pos, ',')) {
            return RC_PROTO_BAD_JSON;
        }
        if (i + 1 >= nt || k->type != JSMN_STRING || !punct(s, n, &pos, '"')
            || pos != (size_t)k->start) {
            return RC_PROTO_BAD_JSON;
        }
        pos = (size_t)k->end + 1;
        if (!punct(s, n, &pos, ':')) {
            return RC_PROTO_BAD_JSON;
        }
        if (v->type == JSMN_OBJECT || v->type == JSMN_ARRAY) {
            return RC_PROTO_BAD_TYPE;
        }
        if (v->type == JSMN_STRING) {
            if (!punct(s, n, &pos, '"') || pos != (size_t)v->start) {
                return RC_PROTO_BAD_JSON;
            }
            pos = (size_t)v->end + 1;
        } else {
            while (pos < n && (s[pos] == ' ' || s[pos] == '\t' || s[pos] == '\r')) {
                pos++;
            }
            if (pos != (size_t)v->start || v->end <= v->start) {
                return RC_PROTO_BAD_JSON;
            }
            bool integer;
            const char *w = s + v->start;
            size_t len = (size_t)(v->end - v->start);
            if (!lit(w, len, "true") && !lit(w, len, "false") && !lit(w, len, "null")
                && !number_ok(w, len, &integer)) {
                return RC_PROTO_BAD_JSON; /* NaN, Infinity, 01, +1 ... */
            }
            pos = (size_t)v->end;
        }
        if (*count == MAX_PAIRS) {
            return RC_PROTO_UNKNOWN_FIELD;
        }
        pairs[(*count)++] = (pair_t){s + k->start, s + v->start, (size_t)(k->end - k->start),
                                     (size_t)(v->end - v->start), v->type};
        i += 2;
    }
    if (!punct(s, n, &pos, '}') || !punct(s, n, &pos, 0)) {
        return RC_PROTO_BAD_JSON;
    }
    return RC_OK;
}

static const pair_t *find(const pair_t *p, int n, const char *name)
{
    for (int i = 0; i < n; i++) {
        if (lit(p[i].key, p[i].klen, name)) {
            return &p[i];
        }
    }
    return NULL;
}

static uint16_t to_int(const pair_t *p, int64_t min, int64_t max, int64_t *out)
{
    bool integer;
    if (p->vtype != JSMN_PRIMITIVE || !number_ok(p->val, p->vlen, &integer) || !integer) {
        return RC_PROTO_BAD_TYPE;
    }
    bool neg = p->val[0] == '-';
    int64_t v = 0;
    for (size_t i = neg; i < p->vlen; i++) {
        int d = p->val[i] - '0';
        if (v > (INT64_MAX - d) / 10) {
            return RC_PROTO_OUT_OF_RANGE;
        }
        v = v * 10 + d;
    }
    v = neg ? -v : v;
    if (v < min || v > max) {
        return RC_PROTO_OUT_OF_RANGE;
    }
    *out = v;
    return RC_OK;
}

static bool charset_ok(const char *s, size_t n, size_t max)
{
    if (n == 0 || n > max) {
        return false;
    }
    for (size_t i = 0; i < n; i++) {
        char c = s[i];
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')
              || c == '_' || c == '-')) {
            return false;
        }
    }
    return true;
}

static void store(wire_msg_t *out, const field_t *f, int64_t v)
{
    char *dst = (char *)out + f->offset;
    if (f->type == T_BOOL) {
        *(bool *)dst = v != 0;
    } else if (f->size == sizeof(uint16_t)) {
        uint16_t x = (uint16_t)v;
        memcpy(dst, &x, sizeof x);
    } else if (f->size == sizeof(uint32_t)) {
        uint32_t x = (uint32_t)v; /* also int32_t: same representation */
        memcpy(dst, &x, sizeof x);
    } else {
        uint64_t x = (uint64_t)v;
        memcpy(dst, &x, sizeof x);
    }
}

static uint16_t read_field(const pair_t *p, const field_t *f, wire_msg_t *out)
{
    int64_t v;

    switch (f->type) {
    case T_ROLE:
        if (p->vtype != JSMN_STRING) {
            return RC_PROTO_BAD_TYPE;
        }
        for (int r = ROLE_SIMULATOR; r < ROLE_COUNT; r++) {
            if (lit(p->val, p->vlen, ROLES[r])) {
                out->role = (role_t)r;
                return RC_OK;
            }
        }
        return RC_PROTO_OUT_OF_RANGE;
    case T_NAME:
        if (p->vtype != JSMN_STRING) {
            return RC_PROTO_BAD_TYPE;
        }
        if (!charset_ok(p->val, p->vlen, WIRE_NAME_MAX)) {
            return RC_PROTO_OUT_OF_RANGE;
        }
        memcpy(out->client_name, p->val, p->vlen);
        out->client_name[p->vlen] = '\0';
        return RC_OK;
    case T_BOOL:
        if (p->vtype != JSMN_PRIMITIVE
            || (!lit(p->val, p->vlen, "true") && !lit(p->val, p->vlen, "false"))) {
            return RC_PROTO_BAD_TYPE;
        }
        store(out, f, p->val[0] == 't');
        return RC_OK;
    default: {
        uint16_t r = to_int(p, f->min, f->max, &v);
        if (r == RC_OK) {
            store(out, f, v);
        }
        return r;
    }
    }
}

uint16_t wire_parse(const char *line, size_t len, role_t conn_role, wire_msg_t *out)
{
    pair_t pairs[MAX_PAIRS];
    int n = 0;

    memset(out, 0, sizeof *out);
    if (len >= WIRE_MAX_FRAME) {
        return RC_PROTO_FRAME_TOO_LARGE;
    }
    if (!utf8_ok((const unsigned char *)line, len)) {
        return RC_PROTO_BAD_FRAME;
    }
    if (memchr(line, '\0', len) != NULL) {
        return RC_PROTO_BAD_JSON;
    }
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)line[i];
        if (c < 0x20 && c != '\t' && c != '\r') {
            return RC_PROTO_BAD_JSON;
        }
    }
    uint16_t r = split(line, len, pairs, &n);
    if (r != RC_OK) {
        return r;
    }
    for (int i = 0; i < n; i++) {
        for (int j = i + 1; j < n; j++) {
            if (pairs[i].klen == pairs[j].klen
                && memcmp(pairs[i].key, pairs[j].key, pairs[i].klen) == 0) {
                return RC_PROTO_DUPLICATE_KEY;
            }
        }
    }
    const pair_t *ver = find(pairs, n, "protocol_version");
    const pair_t *mt = find(pairs, n, "message_type");
    if (ver == NULL || mt == NULL) {
        return RC_PROTO_MISSING_FIELD;
    }
    int64_t v;
    r = to_int(ver, INT64_MIN + 1, INT64_MAX, &v);
    if (r == RC_PROTO_BAD_TYPE) {
        return r;
    }
    if (r != RC_OK || v != SENTINEL_PROTO_VERSION) {
        return RC_PROTO_UNSUPPORTED_VERSION;
    }
    if (mt->vtype != JSMN_STRING) {
        return RC_PROTO_BAD_TYPE;
    }
    int type;
    for (type = 0; type < W_COUNT && !lit(mt->val, mt->vlen, TYPES[type].name); type++) {
    }
    if (type == W_COUNT) {
        return RC_PROTO_UNKNOWN_TYPE;
    }
    if (!(TYPES[type].roles & R(conn_role))) {
        return RC_PROTO_ROLE_VIOLATION; /* includes: first frame must be CLIENT_HELLO */
    }
    const field_t *fields = TYPES[type].fields;
    for (int i = 0; i < n; i++) {
        if (&pairs[i] == ver || &pairs[i] == mt) {
            continue;
        }
        const field_t *f = fields;
        while (f->name != NULL && !lit(pairs[i].key, pairs[i].klen, f->name)) {
            f++;
        }
        if (f->name == NULL) {
            return RC_PROTO_UNKNOWN_FIELD;
        }
    }
    for (const field_t *f = fields; f->name != NULL; f++) {
        if (!f->optional && find(pairs, n, f->name) == NULL) {
            return RC_PROTO_MISSING_FIELD;
        }
    }
    for (const field_t *f = fields; f->name != NULL; f++) {
        const pair_t *p = find(pairs, n, f->name);
        if (p != NULL && (r = read_field(p, f, out)) != RC_OK) {
            return r;
        }
    }
    out->type = (wire_type_t)type;
    return RC_OK;
}
