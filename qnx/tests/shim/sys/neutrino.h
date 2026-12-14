/* HOST TEST SHIM of the QNX API subset SentinelRT uses. Not QNX: no priority
 * inheritance, no real-time behaviour. Results from it are not target evidence. */
#ifndef SHIM_SYS_NEUTRINO_H
#define SHIM_SYS_NEUTRINO_H

#include <errno.h>
#include <signal.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>
#include <time.h>

#define EOK 0
#define _PULSE_CODE_MINAVAIL   0
#define _PULSE_CODE_DISCONNECT (-33)
#define _NTO_SIDE_CHANNEL      0x40000000
#define SIGEV_PULSE_PRIO_INHERIT (-1)

struct _pulse {
    uint16_t type, subtype;
    int8_t code;
    uint8_t zero[3];
    union sigval value;
    int32_t scoid;
};

struct _msg_info {
    pid_t pid;
    int32_t scoid;
    int32_t msglen;
};

int MsgReceive(int chid, void *msg, size_t bytes, struct _msg_info *info);
int MsgReply(int rcvid, long status, const void *msg, size_t bytes);
int MsgError(int rcvid, int error);
long MsgSend(int coid, const void *smsg, size_t sbytes, void *rmsg, size_t rbytes);
int MsgSendPulse(int coid, int priority, int code, int value);
int ConnectAttach(uint32_t nd, pid_t pid, int chid, unsigned index, int flags);
int ConnectDetach(int coid);

#define SIGEV_PULSE_INIT(ev, coid, prio, pcode, val)                           \
    ((ev)->sigev_signo = (coid), (ev)->sigev_notify = (pcode),                 \
     (ev)->sigev_value.sival_int = (val))
int shim_timer_create(clockid_t clock, struct sigevent *ev, timer_t *timer);
int shim_timer_settime(timer_t timer, int flags, const struct itimerspec *v, struct itimerspec *old);
#define timer_create  shim_timer_create
#define timer_settime shim_timer_settime

#endif
