/* sentinel_safety_core: IPC shell around the pure engine (A-07, spec 6.3). */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "safety_core.h"
#include "sentinel/config.h"
#include "sentinel/ipc_util.h"
#include "sentinel/protocol_validation.h"

#define RING_CAP 1024u
#define TICK_MS  10u

static core_t core;
static ring_t ring;
static msg_event_t ring_slots[RING_CAP];
static event_sender_t sender;
static int guard_coid = -1;

/* Guard operations. A failed send closes the connection; the next hello reopens it. */
static bool guard_send(const void *m, size_t len, void *reply, size_t rlen)
{
    if (guard_coid == -1) {
        return false;
    }
    if (MsgSend(guard_coid, m, len, reply, rlen) == -1) {
        name_close(guard_coid);
        guard_coid = -1;
        return false;
    }
    return true;
}

static bool op_hello(void *ctx, uint32_t session_id, msg_actuator_ack_t *ack)
{
    msg_core_hello_t h = {0};
    (void)ctx;
    if (guard_coid == -1) {
        guard_coid = name_open(SENTINEL_NAME_GUARD, 0);
    }
    msg_hdr_init(&h.hdr, MSG_CORE_HELLO, sizeof h);
    h.session_id = session_id;
    return guard_send(&h, sizeof h, ack, sizeof *ack);
}

static bool op_authorize(void *ctx, const msg_actuator_authorize_t *m, msg_actuator_ack_t *ack)
{
    (void)ctx;
    return guard_send(m, sizeof *m, ack, sizeof *ack);
}

static bool op_revoke(void *ctx, uint32_t session_id, uint16_t reason)
{
    msg_actuator_revoke_t m = {0};
    msg_actuator_ack_t ack = {0};
    (void)ctx;
    msg_hdr_init(&m.hdr, MSG_ACTUATOR_REVOKE, sizeof m);
    m.session_id = session_id;
    m.reason_num = reason;
    return guard_send(&m, sizeof m, &ack, sizeof ack) && ack.accepted;
}

static bool op_status(void *ctx, msg_actuator_status_t *st)
{
    msg_get_t m;
    (void)ctx;
    msg_hdr_init(&m.hdr, MSG_ACTUATOR_STATUS_GET, sizeof m);
    return guard_send(&m, sizeof m, st, sizeof *st);
}

static void op_emit(void *ctx, const msg_event_t *ev)
{
    (void)ctx;
    ring_push_nonblocking(&ring, ev);
}

static uint64_t op_clock(void *ctx)
{
    (void)ctx;
    return now_ns();
}

typedef union {
    struct _pulse pulse;
    sentinel_hdr_t hdr;
    msg_sensor_update_t sensor;
    msg_command_proposal_t proposal;
    msg_session_start_t session;
    msg_reset_request_t reset;
    msg_get_t get;
} rx_t;

#define VALID(member, type) validate_hdr(rx, (size_t)info->msglen, type, sizeof rx->member)

static void handle(int rcvid, const rx_t *rx, const struct _msg_info *info, uint64_t now)
{
    switch (rx->hdr.type) {
    case MSG_SENSOR_UPDATE: {
        msg_sensor_ack_t out;
        if (!VALID(sensor, MSG_SENSOR_UPDATE)) {
            break;
        }
        core_on_sensor(&core, &rx->sensor, now, &out);
        MsgReply(rcvid, EOK, &out, sizeof out);
        return;
    }
    case MSG_COMMAND_PROPOSAL: {
        msg_safety_decision_t out;
        if (!VALID(proposal, MSG_COMMAND_PROPOSAL)) {
            break;
        }
        core_on_proposal(&core, &rx->proposal, now, &out);
        MsgReply(rcvid, EOK, &out, sizeof out);
        return;
    }
    case MSG_SESSION_START: {
        msg_session_reply_t out;
        if (!VALID(session, MSG_SESSION_START)) {
            break;
        }
        core_on_session_start(&core, now, &out);
        MsgReply(rcvid, EOK, &out, sizeof out);
        return;
    }
    case MSG_RESET_REQUEST: {
        msg_reset_reply_t out;
        if (!VALID(reset, MSG_RESET_REQUEST)) {
            break;
        }
        core_on_reset(&core, &rx->reset, now, &out);
        MsgReply(rcvid, EOK, &out, sizeof out);
        return;
    }
    case MSG_CORE_STATUS_GET: {
        msg_core_status_t out = {0};
        if (!VALID(get, MSG_CORE_STATUS_GET)) {
            break;
        }
        out.session_id = core.session_id;
        out.safety_state = (uint16_t)core.sm.state;
        out.active_fault = core.active_fault;
        out.events_dropped = ring_dropped(&ring) + atomic_load(&sender.send_dropped);
        out.logger_lost_count = core.logger_lost_count;
        MsgReply(rcvid, EOK, &out, sizeof out);
        return;
    }
    default:
        break;
    }
    MsgError(rcvid, EINVAL); /* step 1: never reaches policy */
}

int main(int argc, char **argv)
{
    static const core_ops_t ops = {op_hello, op_authorize, op_revoke, op_status, op_emit, op_clock, NULL};
    sentinel_config_t cfg;
    char err[128];
    const char *path = argc > 1 ? argv[1] : SENTINEL_DEFAULT_CONFIG;

    if (!config_load(path, &cfg, err, sizeof err)) {
        fprintf(stderr, "core: F_CONFIG_INVALID: %s\n", err);
        return EXIT_FAILURE;
    }
    ring_init(&ring, ring_slots, RING_CAP);
    name_attach_t *att = name_attach(NULL, SENTINEL_NAME_CORE, 0);
    if (att == NULL) {
        perror("core: name_attach");
        return EXIT_FAILURE;
    }
    guard_coid = sentinel_name_open_retry(SENTINEL_NAME_GUARD, 50);
    if (guard_coid == -1) {
        fputs("core: guard not reachable\n", stderr);
        return EXIT_FAILURE;
    }
    uint64_t boot = now_ns();
    core_init(&core, &cfg, &ops, (uint32_t)(boot / 1000000ull), boot);
    if (sentinel_timer_pulse_start(att->chid, TICK_MS, PULSE_TIMER_TICK) == -1
        || event_sender_start(&sender, &ring, SVC_CORE,
                              (unsigned)cfg.health.heartbeat_period_ms) == -1) {
        perror("core: startup");
        return EXIT_FAILURE;
    }
    puts("core: ready");
    fflush(stdout);

    unsigned logger_lost_seen = 0;
    uint64_t last_tick = 0;
    for (;;) {
        rx_t rx;
        struct _msg_info info;
        int rcvid;
        rx_kind_t kind = sentinel_receive(att, &rx, sizeof rx, &rcvid, &info);
        uint64_t now = now_ns();

        atomic_store(&sender.alive_ns, now);
        /* Timer-driven checks also run when a flood of messages delays the pulse. */
        if (now - last_tick >= (uint64_t)TICK_MS * NS_PER_MS) {
            last_tick = now;
            core_on_tick(&core, now);
            unsigned lost = atomic_load(&sender.logger_lost);
            if (lost != logger_lost_seen) {
                logger_lost_seen = lost;
                core_on_logger_lost(&core, now);
            }
        }
        if (kind == RX_PULSE && rx.pulse.code == PULSE_HEALTH_CHANGED) {
            core_on_health(&core, (uint32_t)rx.pulse.value.sival_int, now);
        } else if (kind == RX_MSG) {
            handle(rcvid, &rx, &info, now);
        }
    }
}
