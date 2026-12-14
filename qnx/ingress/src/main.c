/* sentinel_ingress: the trust boundary between host and target (A-08, spec 6.4). */
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "forwarder.h"
#include "sentinel/config.h"
#include "sentinel/event.h"
#include "sentinel/event_json.h"
#include "tcp_server.h"

#define POLL_MS 10

static size_t max_frame;
static uint64_t event_since;
static uint32_t logger_drops;

static void send_error(client_t *c, uint16_t reason, const char *detail, uint64_t now)
{
    char out[WIRE_OUT_MAX];
    tcp_send(c, out, enc_protocol_error(out, sizeof out, reason, detail));
    if (!error_allow(&c->framer, now)) {
        c->closing = true;
    }
}

static void on_proposal(const wire_msg_t *w, uint64_t rx_ns)
{
    msg_command_proposal_t m = {0};
    msg_safety_decision_t d = {0};
    char out[WIRE_OUT_MAX];

    msg_hdr_init(&m.hdr, MSG_COMMAND_PROPOSAL, sizeof m);
    m.session_id = w->session_id;
    m.sequence_id = w->sequence_id;
    m.speed_mm_s = w->speed_mm_s;
    m.angular_mrad_s = w->angular_mrad_s;
    m.confidence_milli = w->confidence_milli;
    m.requested_lease_ms = w->lease_ms;
    m.ingress_rx_ns = rx_ns;
    if (!fwd_send(FWD_CORE, &m, sizeof m, &d, sizeof d)) {
        memset(&d, 0, sizeof d);
        d.sequence_id = m.sequence_id;
        d.reason_num = RC_SERVICE_UNAVAILABLE;
        d.safety_state = SS_COUNT;           /* encodes as UNKNOWN: ingress cannot know it */
    }
    tcp_broadcast(out, enc_decision(out, sizeof out, &m, &d));
}

static void on_sensor(const wire_msg_t *w, uint64_t rx_ns)
{
    msg_sensor_update_t m = {0};
    msg_sensor_ack_t ack;

    msg_hdr_init(&m.hdr, MSG_SENSOR_UPDATE, sizeof m);
    m.session_id = w->session_id;
    m.sensor_seq = w->sensor_seq;
    m.obstacle_distance_mm = w->distance_mm;
    m.current_speed_mm_s = w->speed_mm_s;
    m.current_angular_mrad_s = w->angular_mrad_s;
    m.sensor_valid = w->sensor_valid;
    m.ingress_rx_ns = rx_ns;
    fwd_send(FWD_CORE, &m, sizeof m, &ack, sizeof ack);
}

static void on_session_start(client_t *c, const wire_msg_t *w, uint64_t now)
{
    msg_session_start_t m = {0};
    msg_session_reply_t r = {0};
    char out[WIRE_OUT_MAX];

    msg_hdr_init(&m.hdr, MSG_SESSION_START, sizeof m);
    m.request_id = w->request_id;
    if (!fwd_send(FWD_CORE, &m, sizeof m, &r, sizeof r)) {
        send_error(c, RC_SERVICE_UNAVAILABLE, "core unavailable", now);
    } else if (r.session_id == 0) {
        send_error(c, r.reason_num, "session start refused", now);
    } else {
        tcp_broadcast(out, enc_session_started(out, sizeof out, w->request_id, r.session_id,
                                               r.safety_state));
    }
}

static void on_reset(client_t *c, const wire_msg_t *w, uint64_t now)
{
    msg_reset_request_t m = {0};
    msg_reset_reply_t r = {0};
    char out[WIRE_OUT_MAX];

    msg_hdr_init(&m.hdr, MSG_RESET_REQUEST, sizeof m);
    m.session_id = w->session_id;
    m.request_id = w->request_id;
    if (!fwd_send(FWD_CORE, &m, sizeof m, &r, sizeof r)) {
        send_error(c, RC_SERVICE_UNAVAILABLE, "core unavailable", now);
        return;
    }
    tcp_broadcast(out, enc_reset_result(out, sizeof out, &r));
}

static void on_line(client_t *c, const char *line, size_t len)
{
    wire_msg_t w;
    char out[WIRE_OUT_MAX];
    uint64_t now = now_ns(); /* the frame just completed */

    if (!rate_allow(&c->framer, c->role, now)) {
        send_error(c, RC_PROTO_RATE_LIMITED, "rate limit", now);
        return;
    }
    uint16_t reason = wire_parse(line, len, c->role, &w);
    if (reason != RC_OK) {
        send_error(c, reason, c->role == ROLE_NONE ? "handshake failed" : "invalid frame", now);
        if (c->role == ROLE_NONE) {
            c->closing = true;
        }
        return;
    }
    switch (w.type) {
    case W_CLIENT_HELLO:
        if (tcp_role_taken(w.role, c)) {
            send_error(c, RC_PROTO_ROLE_VIOLATION, "role already connected", now);
            c->closing = true;
            return;
        }
        c->role = w.role;
        tcp_send(c, out, enc_hello_ack(out, sizeof out, c->role));
        break;
    case W_SESSION_START:
        on_session_start(c, &w, now);
        break;
    case W_SENSOR_UPDATE:
        on_sensor(&w, now);
        break;
    case W_AI_PROPOSAL:
        on_proposal(&w, now);
        break;
    case W_RESET_REQUEST:
        on_reset(c, &w, now);
        break;
    case W_PING:
        tcp_send(c, out, enc_pong(out, sizeof out, w.ping_id, w.host_time_ms, now));
        break;
    default:
        break;
    }
}

static void on_rx(client_t *c, const char *data, size_t n)
{
    const char *line;
    size_t len;

    while (c->fd != -1 && !c->closing) {
        frame_result_t r = framer_next(&c->framer, &data, &n, max_frame, &line, &len);
        if (r == FRAME_NONE) {
            break;
        }
        if (r == FRAME_TOO_LARGE) {
            send_error(c, RC_PROTO_FRAME_TOO_LARGE, "frame too large", now_ns());
        } else {
            on_line(c, line, len);
        }
    }
}

static void publish_actuator(void)
{
    msg_get_t g;
    msg_actuator_status_t st;
    char out[WIRE_OUT_MAX];

    msg_hdr_init(&g.hdr, MSG_ACTUATOR_STATUS_GET, sizeof g);
    if (fwd_send(FWD_GUARD, &g, sizeof g, &st, sizeof st)) {
        tcp_broadcast(out, enc_actuator_status(out, sizeof out, &st));
    } /* else: silence, the simulator stops when status is older than 200 ms */
}

static void publish_events(void)
{
    msg_event_fetch_t f = {0};
    static msg_event_batch_t batch;
    char out[WIRE_OUT_MAX];

    msg_hdr_init(&f.hdr, MSG_EVENT_FETCH, sizeof f);
    f.since_id = event_since;
    f.max_n = SENTINEL_FETCH_MAX;
    if (!fwd_send(FWD_LOGGER, &f, sizeof f, &batch, sizeof batch)) {
        event_since = 0; /* a restarted logger numbers from 1 again */
        return;
    }
    logger_drops = batch.events_dropped;
    for (uint32_t i = 0; i < batch.count && i < SENTINEL_FETCH_MAX; i++) {
        event_since = batch.events[i].event_id;
        tcp_broadcast(out, enc_event(out, sizeof out, &batch.events[i]));
    }
}

static void publish_system(void)
{
    msg_get_t g;
    msg_health_status_t h = {0};
    msg_core_status_t cs = {0};
    char out[WIRE_OUT_MAX];

    msg_hdr_init(&g.hdr, MSG_HEALTH_GET, sizeof g);
    bool have_health = fwd_send(FWD_HEALTH, &g, sizeof g, &h, sizeof h);
    msg_hdr_init(&g.hdr, MSG_CORE_STATUS_GET, sizeof g);
    bool have_core = fwd_send(FWD_CORE, &g, sizeof g, &cs, sizeof cs);
    if (!have_health) { /* fall back to what ingress can observe itself */
        memset(h.status, SVC_LOST, sizeof h.status);
        h.status[SVC_INGRESS] = SVC_OK;
        h.status[SVC_CORE] = have_core ? SVC_OK : SVC_LOST;
    }
    tcp_broadcast(out, enc_system_status(out, sizeof out, have_core ? &cs : NULL, h.status,
                                         cs.events_dropped + logger_drops));
}

int main(int argc, char **argv)
{
    static event_sender_t sender;
    sentinel_config_t cfg;
    char err[128];
    const char *path = argc > 1 ? argv[1] : SENTINEL_DEFAULT_CONFIG;

    signal(SIGPIPE, SIG_IGN);
    if (!config_load(path, &cfg, err, sizeof err)) {
        fprintf(stderr, "ingress: F_CONFIG_INVALID: %s\n", err);
        return EXIT_FAILURE;
    }
    max_frame = (size_t)cfg.ingress.network_max_frame_bytes;
    if (!fwd_wait(FWD_GUARD) || !fwd_wait(FWD_CORE)) {
        fputs("ingress: core or guard not reachable\n", stderr);
        return EXIT_FAILURE;
    }
    int lfd = tcp_listen(cfg.ingress.listen_addr, cfg.ingress.listen_port);
    if (lfd == -1) {
        perror("ingress: listen");
        return EXIT_FAILURE;
    }
    event_sender_start(&sender, NULL, SVC_INGRESS, (unsigned)cfg.health.heartbeat_period_ms);
    printf("ingress: listening on %s:%d\n", cfg.ingress.listen_addr, (int)cfg.ingress.listen_port);
    fflush(stdout);

    uint64_t next50 = 0, next100 = 0, next200 = 0;
    for (;;) {
        tcp_poll(lfd, cfg.ingress.max_connections, POLL_MS, on_rx);
        uint64_t now = now_ns();
        atomic_store(&sender.alive_ns, now);
        if (now >= next50) {
            next50 = now + 50 * NS_PER_MS;
            publish_actuator();
        }
        if (now >= next100) {
            next100 = now + 100 * NS_PER_MS;
            publish_events();
        }
        if (now >= next200) {
            next200 = now + 200 * NS_PER_MS;
            publish_system();
        }
    }
}
