/* Non-blocking sockets, bounded buffers, connection limit (A-08, spec 6.4). */
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "tcp_server.h"

static client_t clients[MAX_CLIENTS];

static void drop(client_t *c)
{
    if (c->fd != -1) {
        close(c->fd);
        c->fd = -1;
    }
}

int tcp_listen(const char *addr, int port)
{
    struct sockaddr_in a;
    int one = 1;

    for (int i = 0; i < MAX_CLIENTS; i++) {
        clients[i].fd = -1;
    }
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons((uint16_t)port);
    if (inet_pton(AF_INET, addr, &a.sin_addr) != 1) {
        return -1;
    }
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd == -1) {
        return -1;
    }
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    if (bind(fd, (struct sockaddr *)&a, sizeof a) == -1 || listen(fd, 4) == -1
        || fcntl(fd, F_SETFL, O_NONBLOCK) == -1) {
        close(fd);
        return -1;
    }
    return fd;
}

static void flush(client_t *c)
{
    while (c->fd != -1 && c->tx_len > 0) {
        ssize_t n = send(c->fd, c->tx, c->tx_len, MSG_NOSIGNAL);
        if (n <= 0) {
            if (n == -1 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) {
                return;
            }
            drop(c);
            return;
        }
        c->tx_len -= (size_t)n;
        memmove(c->tx, c->tx + n, c->tx_len);
    }
    if (c->closing) {
        drop(c);
    }
}

void tcp_send(client_t *c, const char *line, size_t n)
{
    if (c->fd == -1 || c->closing || n == 0) {
        return;
    }
    if (n > sizeof c->tx - c->tx_len) {
        drop(c); /* too slow to keep up */
        return;
    }
    memcpy(c->tx + c->tx_len, line, n);
    c->tx_len += n;
    flush(c);
}

void tcp_broadcast(const char *line, size_t n)
{
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].role != ROLE_NONE) {
            tcp_send(&clients[i], line, n);
        }
    }
}

bool tcp_role_taken(role_t role, const client_t *except)
{
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (&clients[i] != except && clients[i].fd != -1 && clients[i].role == role) {
            return true;
        }
    }
    return false;
}

static void accept_one(int listen_fd, int max_clients)
{
    int one = 1;
    int fd = accept(listen_fd, NULL, NULL);
    if (fd == -1) {
        return;
    }
    for (int i = 0; i < max_clients && i < MAX_CLIENTS; i++) {
        client_t *c = &clients[i];
        if (c->fd == -1) {
            if (fcntl(fd, F_SETFL, O_NONBLOCK) == -1) {
                break;
            }
            setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
            memset(c, 0, sizeof *c);
            c->fd = fd;
            return;
        }
    }
    close(fd); /* a fourth connection is refused */
}

void tcp_poll(int listen_fd, int max_clients, int timeout_ms, rx_fn on_rx)
{
    struct pollfd p[1 + MAX_CLIENTS];
    int who[MAX_CLIENTS], n = 1;

    p[0] = (struct pollfd){listen_fd, POLLIN, 0};
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].fd != -1) {
            who[n - 1] = i;
            p[n++] = (struct pollfd){clients[i].fd,
                                     (short)(POLLIN | (clients[i].tx_len ? POLLOUT : 0)), 0};
        }
    }
    if (poll(p, (nfds_t)n, timeout_ms) <= 0) {
        return;
    }
    for (int k = 1; k < n; k++) {
        client_t *c = &clients[who[k - 1]];
        if (c->fd != -1 && (p[k].revents & POLLOUT)) {
            flush(c);
        }
        if (c->fd != -1 && (p[k].revents & (POLLIN | POLLHUP | POLLERR))) {
            char buf[2048];
            ssize_t r = recv(c->fd, buf, sizeof buf, 0);
            if (r > 0) {
                on_rx(c, buf, (size_t)r);
            } else if (r == 0 || (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) {
                drop(c);
            }
        }
    }
    if (p[0].revents & POLLIN) {
        accept_one(listen_fd, max_clients);
    }
}
