/* QNX-only: name_open retry, timer pulse, now_ns, receive wrapper (A-04, spec 6.1). */
#include <errno.h>
#include <signal.h>
#include <string.h>
#include <time.h>
#include <sys/iomsg.h>

#include "sentinel/ipc_util.h"

uint64_t now_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

void sleep_ms(unsigned ms)
{
    struct timespec ts = {(time_t)(ms / 1000), (long)(ms % 1000) * 1000000L};
    while (nanosleep(&ts, &ts) == -1 && errno == EINTR) {
    }
}

int sentinel_name_open_retry(const char *name, unsigned tries)
{
    for (unsigned i = 0; i < tries; i++) {
        int coid = name_open(name, 0);
        if (coid != -1) {
            return coid;
        }
        sleep_ms(100);
    }
    return -1;
}

int sentinel_timer_pulse_start(int chid, unsigned period_ms, int code)
{
    struct sigevent ev;
    struct itimerspec its;
    timer_t timer;
    int coid = ConnectAttach(0, 0, chid, _NTO_SIDE_CHANNEL, 0);

    if (coid == -1) {
        return -1;
    }
    memset(&ev, 0, sizeof ev);
    SIGEV_PULSE_INIT(&ev, coid, SIGEV_PULSE_PRIO_INHERIT, code, 0);
    if (timer_create(CLOCK_MONOTONIC, &ev, &timer) == -1) {
        return -1;
    }
    its.it_value.tv_sec = period_ms / 1000;
    its.it_value.tv_nsec = (long)(period_ms % 1000) * 1000000L;
    its.it_interval = its.it_value;
    return timer_settime(timer, 0, &its, NULL);
}

rx_kind_t sentinel_receive(name_attach_t *att, void *buf, size_t len, int *rcvid,
                           struct _msg_info *info)
{
    int id = MsgReceive(att->chid, buf, len, info);
    *rcvid = id;
    if (id == -1) {
        return RX_HANDLED;
    }
    if (id == 0) {
        const struct _pulse *p = buf;
        if (p->code == _PULSE_CODE_DISCONNECT) {
            ConnectDetach(p->scoid);
        }
        return RX_PULSE;
    }
    uint16_t type = 0;
    if ((size_t)info->msglen >= sizeof type) {
        memcpy(&type, buf, sizeof type);
    }
    if (type == _IO_CONNECT) {
        MsgReply(id, EOK, NULL, 0);
        return RX_HANDLED;
    }
    if ((size_t)info->msglen < sizeof(sentinel_hdr_t)) {
        MsgError(id, EINVAL);
        return RX_HANDLED;
    }
    return RX_MSG;
}
