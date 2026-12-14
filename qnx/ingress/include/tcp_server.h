/* Non-blocking TCP server with at most three clients (spec 6.4). */
#ifndef SENTINEL_TCP_SERVER_H
#define SENTINEL_TCP_SERVER_H

#include "ingress.h"

#define MAX_CLIENTS 3
#define TX_CAP      (16 * 1024)

typedef struct {
    int fd;                 /* -1 = free */
    role_t role;
    bool closing;           /* close once the tx buffer is flushed */
    framer_t framer;
    char tx[TX_CAP];
    size_t tx_len;
} client_t;

/* Handler for one received chunk. */
typedef void (*rx_fn)(client_t *c, const char *data, size_t n);

int tcp_listen(const char *addr, int port);
/* Waits up to timeout_ms, accepts, reads (calling on_rx) and flushes. */
void tcp_poll(int listen_fd, int max_clients, int timeout_ms, rx_fn on_rx);
/* Queue one line. A client whose buffer overflows is dropped. */
void tcp_send(client_t *c, const char *line, size_t n);
void tcp_broadcast(const char *line, size_t n);
bool tcp_role_taken(role_t role, const client_t *except);

#endif
