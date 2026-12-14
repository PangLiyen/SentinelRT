/* HOST TEST SHIM: QNX message passing emulated with AF_UNIX SOCK_SEQPACKET.
 * One receiving thread per channel. See sys/neutrino.h. */
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/timerfd.h>
#include <sys/uio.h>
#include <sys/un.h>
#include <unistd.h>

#include <sys/dispatch.h>
#include <sys/neutrino.h>
#undef timer_create
#undef timer_settime

#define MAX_CHANNELS 4
#define MAX_CONNS    32
#define MAX_TIMERS   4

enum { FRAME_MSG = 1, FRAME_PULSE };

typedef struct {
    int32_t kind, code, value, status;
} frame_t;

typedef struct {
    int fd;
    int32_t scoid;
    pid_t pid;
} conn_t;

typedef struct {
    int listen_fd;
    conn_t conns[MAX_CONNS];
    struct { int fd, code, value; } timers[MAX_TIMERS];
    int ntimers;
    name_attach_t att;
} channel_t;

static channel_t channels[MAX_CHANNELS];
static int nchannels;
static int32_t next_scoid = 1;

static void sock_path(struct sockaddr_un *a, const char *name)
{
    const char *dir = getenv("SENTINEL_SHIM_DIR");
    dir = dir != NULL ? dir : "/tmp/sentinel_shim";
    mkdir(dir, 0700);
    memset(a, 0, sizeof *a);
    a->sun_family = AF_UNIX;
    snprintf(a->sun_path, sizeof a->sun_path, "%s/%s", dir, name);
    for (char *p = a->sun_path + strlen(dir) + 1; *p != '\0'; p++) {
        if (*p == '/') {
            *p = '_';
        }
    }
}

name_attach_t *name_attach(void *dpp, const char *path, unsigned flags)
{
    struct sockaddr_un a;
    (void)dpp;
    (void)flags;
    if (nchannels == MAX_CHANNELS) {
        return NULL;
    }
    channel_t *c = &channels[nchannels];
    memset(c, 0, sizeof *c);
    for (int i = 0; i < MAX_CONNS; i++) {
        c->conns[i].fd = -1;
    }
    sock_path(&a, path);
    unlink(a.sun_path);
    c->listen_fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
    if (c->listen_fd == -1 || bind(c->listen_fd, (struct sockaddr *)&a, sizeof a) == -1
        || listen(c->listen_fd, 16) == -1) {
        return NULL;
    }
    c->att.chid = nchannels++;
    return &c->att;
}

int name_open(const char *name, int flags)
{
    struct sockaddr_un a;
    (void)flags;
    sock_path(&a, name);
    int fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
    if (fd != -1 && connect(fd, (struct sockaddr *)&a, sizeof a) == -1) {
        close(fd);
        return -1;
    }
    return fd;
}

int name_close(int coid)
{
    return close(coid);
}

int ConnectAttach(uint32_t nd, pid_t pid, int chid, unsigned index, int flags)
{
    (void)nd;
    (void)pid;
    (void)index;
    (void)flags;
    return _NTO_SIDE_CHANNEL | chid;
}

int ConnectDetach(int coid)
{
    (void)coid; /* server connections are released when the peer closes */
    return 0;
}

int shim_timer_create(clockid_t clock, struct sigevent *ev, timer_t *timer)
{
    channel_t *c = &channels[ev->sigev_signo & 0xff];
    if (c->ntimers == MAX_TIMERS) {
        return -1;
    }
    int fd = timerfd_create(clock, TFD_CLOEXEC);
    if (fd == -1) {
        return -1;
    }
    c->timers[c->ntimers].fd = fd;
    c->timers[c->ntimers].code = ev->sigev_notify;
    c->timers[c->ntimers].value = ev->sigev_value.sival_int;
    c->ntimers++;
    *timer = (timer_t)(intptr_t)fd;
    return 0;
}

int shim_timer_settime(timer_t timer, int flags, const struct itimerspec *v, struct itimerspec *old)
{
    return timerfd_settime((int)(intptr_t)timer, flags, v, old);
}

static int deliver_pulse(void *msg, size_t bytes, int code, int value, int32_t scoid)
{
    struct _pulse p;
    memset(&p, 0, sizeof p);
    p.code = (int8_t)code;
    p.value.sival_int = value;
    p.scoid = scoid;
    memcpy(msg, &p, bytes < sizeof p ? bytes : sizeof p);
    return 0;
}

int MsgReceive(int chid, void *msg, size_t bytes, struct _msg_info *info)
{
    channel_t *c = &channels[chid];
    for (;;) {
        struct pollfd fds[1 + MAX_TIMERS + MAX_CONNS];
        int slot[MAX_CONNS], n = 0, nc = 0;

        fds[n++] = (struct pollfd){c->listen_fd, POLLIN, 0};
        for (int i = 0; i < c->ntimers; i++) {
            fds[n++] = (struct pollfd){c->timers[i].fd, POLLIN, 0};
        }
        for (int i = 0; i < MAX_CONNS; i++) {
            if (c->conns[i].fd != -1) {
                slot[nc++] = i;
                fds[n++] = (struct pollfd){c->conns[i].fd, POLLIN, 0};
            }
        }
        if (poll(fds, (nfds_t)n, -1) == -1) {
            continue;
        }
        for (int i = 0; i < c->ntimers; i++) {
            if (fds[1 + i].revents & POLLIN) {
                uint64_t ticks;
                if (read(c->timers[i].fd, &ticks, sizeof ticks) > 0) {
                    return deliver_pulse(msg, bytes, c->timers[i].code, c->timers[i].value, 0);
                }
            }
        }
        for (int k = 0; k < nc; k++) {
            if (fds[1 + c->ntimers + k].revents == 0) {
                continue;
            }
            conn_t *cn = &c->conns[slot[k]];
            frame_t f;
            struct iovec iov[2] = {{&f, sizeof f}, {msg, bytes}};
            struct msghdr mh = {0};
            mh.msg_iov = iov;
            mh.msg_iovlen = 2;
            ssize_t r = recvmsg(cn->fd, &mh, 0);
            if (r < (ssize_t)sizeof f) {
                int32_t scoid = cn->scoid;
                close(cn->fd);
                cn->fd = -1;
                return deliver_pulse(msg, bytes, _PULSE_CODE_DISCONNECT, 0, scoid);
            }
            if (f.kind == FRAME_PULSE) {
                return deliver_pulse(msg, bytes, f.code, f.value, cn->scoid);
            }
            if (info != NULL) {
                info->pid = cn->pid;
                info->scoid = cn->scoid;
                info->msglen = (int32_t)(r - (ssize_t)sizeof f);
            }
            return (chid << 16) | (slot[k] + 1);
        }
        if (fds[0].revents & POLLIN) {
            int fd = accept4(c->listen_fd, NULL, NULL, SOCK_CLOEXEC);
            int i = 0;
            while (i < MAX_CONNS && c->conns[i].fd != -1) {
                i++;
            }
            struct ucred cred = {0};
            socklen_t len = sizeof cred;
            if (fd != -1 && i < MAX_CONNS
                && getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &cred, &len) == 0) {
                c->conns[i] = (conn_t){fd, next_scoid++, cred.pid};
            } else if (fd != -1) {
                close(fd);
            }
        }
    }
}

static int reply(int rcvid, int status, const void *msg, size_t bytes)
{
    conn_t *cn = &channels[rcvid >> 16].conns[(rcvid & 0xffff) - 1];
    frame_t f = {FRAME_MSG, 0, 0, status};
    struct iovec iov[2] = {{&f, sizeof f}, {(void *)msg, bytes}};
    struct msghdr mh = {0};
    mh.msg_iov = iov;
    mh.msg_iovlen = bytes != 0 ? 2 : 1;
    return sendmsg(cn->fd, &mh, MSG_NOSIGNAL) == -1 ? -1 : 0;
}

int MsgReply(int rcvid, long status, const void *msg, size_t bytes)
{
    (void)status;
    return reply(rcvid, 0, msg, bytes);
}

int MsgError(int rcvid, int error)
{
    return reply(rcvid, error, NULL, 0);
}

long MsgSend(int coid, const void *smsg, size_t sbytes, void *rmsg, size_t rbytes)
{
    frame_t f = {FRAME_MSG, 0, 0, 0};
    struct iovec out[2] = {{&f, sizeof f}, {(void *)smsg, sbytes}};
    struct msghdr mh = {0};
    mh.msg_iov = out;
    mh.msg_iovlen = 2;
    if (sendmsg(coid, &mh, MSG_NOSIGNAL) == -1) {
        errno = ESRCH;
        return -1;
    }
    struct iovec in[2] = {{&f, sizeof f}, {rmsg, rbytes}};
    memset(&mh, 0, sizeof mh);
    mh.msg_iov = in;
    mh.msg_iovlen = rbytes != 0 ? 2 : 1;
    if (recvmsg(coid, &mh, 0) < (ssize_t)sizeof f) {
        errno = ESRCH;
        return -1;
    }
    if (f.status != 0) {
        errno = f.status;
        return -1;
    }
    return 0;
}

int MsgSendPulse(int coid, int priority, int code, int value)
{
    frame_t f = {FRAME_PULSE, code, value, 0};
    (void)priority;
    return send(coid, &f, sizeof f, MSG_NOSIGNAL | MSG_DONTWAIT) == (ssize_t)sizeof f ? 0 : -1;
}
