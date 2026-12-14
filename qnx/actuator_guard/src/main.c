/* sentinel_actuator_guard: owns the virtual actuator (A-06, spec 6.2). */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>

#include "actuator_guard.h"
#include "sentinel/config.h"
#include "sentinel/event.h"
#include "sentinel/ipc_util.h"
#include "sentinel/protocol_validation.h"

#define RING_CAP 256u

static guard_t guard;
static ring_t ring;
static msg_event_t ring_slots[RING_CAP];
static event_sender_t sender;

typedef union {
    struct _pulse pulse;
    sentinel_hdr_t hdr;
    msg_core_hello_t hello;
    msg_actuator_authorize_t auth;
    msg_actuator_revoke_t revoke;
    msg_get_t get;
} rx_t;

static void emit(event_type_t type, severity_t sev, uint64_t now, uint16_t reason,
                 uint64_t auth_id, uint64_t latency)
{
    guard_emit(&ring, &guard, type, sev, now, reason, F_NONE, auth_id, latency);
}

static void reply_ack(int rcvid, uint16_t reason, uint64_t rx_ns)
{
    msg_actuator_ack_t ack = {0};
    ack.accepted = reason == RC_OK;
    ack.reason_num = reason;
    ack.guard_rx_ns = rx_ns;
    ack.guard_applied_ns = now_ns();
    MsgReply(rcvid, EOK, &ack, sizeof ack);
}

static void handle(int rcvid, const rx_t *rx, const struct _msg_info *info, uint64_t now)
{
    size_t len = (size_t)info->msglen;

    switch (rx->hdr.type) {
    case MSG_CORE_HELLO:
        if (!validate_hdr(rx, len, MSG_CORE_HELLO, sizeof rx->hello)) {
            break;
        }
        reply_ack(rcvid, guard_core_hello(&guard, info->pid, info->scoid, rx->hello.session_id), now);
        return;
    case MSG_ACTUATOR_AUTHORIZE: {
        if (!validate_hdr(rx, len, MSG_ACTUATOR_AUTHORIZE, sizeof rx->auth)) {
            break;
        }
        uint16_t reason = guard_authorize(&guard, info->pid, &rx->auth, now);
        if (reason != RC_OK) {
            emit(EVT_AUTH_REJECTED_BY_GUARD, SEV_WARNING, now, reason, rx->auth.authorization_id, 0);
        }
        reply_ack(rcvid, reason, now);
        return;
    }
    case MSG_ACTUATOR_REVOKE: {
        if (!validate_hdr(rx, len, MSG_ACTUATOR_REVOKE, sizeof rx->revoke)) {
            break;
        }
        uint16_t reason = guard_revoke(&guard, info->pid);
        if (reason == RC_OK) {
            emit(EVT_LEASE_REVOKED, SEV_WARNING, now, rx->revoke.reason_num, guard.last_auth_id, 0);
        }
        reply_ack(rcvid, reason, now);
        return;
    }
    case MSG_ACTUATOR_STATUS_GET: {
        if (!validate_hdr(rx, len, MSG_ACTUATOR_STATUS_GET, sizeof rx->get)) {
            break;
        }
        msg_actuator_status_t st;
        guard_status(&guard, now, &st);
        MsgReply(rcvid, EOK, &st, sizeof st);
        return;
    }
    default:
        break;
    }
    MsgError(rcvid, EINVAL);
}

int main(int argc, char **argv)
{
    sentinel_config_t cfg;
    char err[128];
    const char *path = argc > 1 ? argv[1] : SENTINEL_DEFAULT_CONFIG;

    if (!config_load(path, &cfg, err, sizeof err)) {
        fprintf(stderr, "guard: F_CONFIG_INVALID: %s\n", err);
        return EXIT_FAILURE;
    }
    guard_limits_t lim = {cfg.guard.max_speed_mm_s, cfg.guard.max_angular_mrad_s,
                          (uint32_t)cfg.guard.max_lease_ms};
    guard_init(&guard, &lim);
    ring_init(&ring, ring_slots, RING_CAP);

    name_attach_t *att = name_attach(NULL, SENTINEL_NAME_GUARD, 0);
    if (att == NULL) {
        perror("guard: name_attach");
        return EXIT_FAILURE;
    }
    if (sentinel_timer_pulse_start(att->chid, (unsigned)cfg.guard.control_tick_ms,
                                   PULSE_TIMER_TICK) == -1
        || event_sender_start(&sender, &ring, SVC_GUARD,
                              (unsigned)cfg.health.heartbeat_period_ms) == -1) {
        perror("guard: startup");
        return EXIT_FAILURE;
    }
    printf("guard: ready (fast_stop=%d)\n", cfg.guard.fast_stop_on_core_disconnect);
    fflush(stdout);

    bool core_lost_logged = false;
    for (;;) {
        rx_t rx;
        struct _msg_info info;
        int rcvid;
        rx_kind_t kind = sentinel_receive(att, &rx, sizeof rx, &rcvid, &info);
        uint64_t now = now_ns();

        if (lease_check(&guard, now)) { /* always first */
            emit(EVT_LEASE_EXPIRED, SEV_WARNING, now, RC_OK, guard.last_auth_id,
                 guard.last_expiry_detect_latency_ns);
        }
        atomic_store(&sender.alive_ns, now);
        if (kind == RX_PULSE && rx.pulse.code == _PULSE_CODE_DISCONNECT) {
            guard_core_disconnected(&guard, rx.pulse.scoid, cfg.guard.fast_stop_on_core_disconnect);
        } else if (kind == RX_MSG) {
            handle(rcvid, &rx, &info, now);
        }
        if (guard.guard_state != GUARD_CORE_LOST) {
            core_lost_logged = false;
        } else if (!core_lost_logged) {
            guard_emit(&ring, &guard, EVT_FAULT_RAISED, SEV_CRITICAL, now, RC_OK, F_CORE_LOST,
                       guard.last_auth_id, 0);
            core_lost_logged = true;
        }
    }
}
