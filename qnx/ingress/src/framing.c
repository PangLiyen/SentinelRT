/* Line framing, rate limit and error budget (A-08, spec 5.4). Pure. */
#include "ingress.h"

#define WINDOW_NS        1000000000ull
#define PLANNER_RATE     50u
#define SIMULATOR_RATE   100u
#define OTHER_RATE       50u
#define ERRORS_PER_SEC   10u

frame_result_t framer_next(framer_t *f, const char **data, size_t *n, size_t max_frame,
                           const char **line, size_t *line_len)
{
    while (*n > 0) {
        char c = *(*data)++;
        (*n)--;
        if (c == '\n') {
            if (f->discarding) {
                f->discarding = false;
                continue;
            }
            *line = f->buf;
            *line_len = f->len;
            f->len = 0;
            return FRAME_LINE;
        }
        if (f->discarding) {
            continue;
        }
        if (f->len + 1 >= max_frame) { /* the newline counts towards the limit */
            f->discarding = true;
            f->len = 0;
            return FRAME_TOO_LARGE;
        }
        f->buf[f->len++] = c;
    }
    return FRAME_NONE;
}

static void roll(uint64_t *start, uint32_t *count, uint64_t now)
{
    if (now - *start >= WINDOW_NS) {
        *start = now;
        *count = 0;
    }
}

bool rate_allow(framer_t *f, role_t role, uint64_t now_ns)
{
    uint32_t limit = role == ROLE_PLANNER ? PLANNER_RATE
                     : role == ROLE_SIMULATOR ? SIMULATOR_RATE : OTHER_RATE;
    roll(&f->rate_window_ns, &f->frames, now_ns);
    return ++f->frames <= limit;
}

bool error_allow(framer_t *f, uint64_t now_ns)
{
    roll(&f->err_window_ns, &f->errors, now_ns);
    return ++f->errors <= ERRORS_PER_SEC;
}
