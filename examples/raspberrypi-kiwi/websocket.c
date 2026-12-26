/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* websocket.c -- see websocket.h. */
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#include "websocket.h"

static void failed(ws_client *w, const char *fmt, ...) {
    char why[KIWI_REASON_LEN];
    va_list ap; va_start(ap, fmt); vsnprintf(why, sizeof why, fmt, ap); va_end(ap);
    ws_close(w);
    memcpy(w->reason, why, sizeof why);
}
static void random_bytes(uint8_t *b, size_t n) {
    static FILE *source;
    if (!source) source = fopen("/dev/urandom", "rb");
    if (!source || fread(b, 1, n, source) != n) for (size_t i = 0; i < n; i++) b[i] = (uint8_t)rand();
}
static void base64(const uint8_t *in, size_t n, char *out) {
    static const char digit[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    for (size_t i = 0; i < n; i += 3) {
        uint32_t v = (uint32_t)in[i] << 16 | (i + 1 < n ? (uint32_t)in[i+1] << 8 : 0) | (i + 2 < n ? in[i+2] : 0);
        *out++ = digit[v >> 18]; *out++ = digit[v >> 12 & 63];
        *out++ = i + 1 < n ? digit[v >> 6 & 63] : '='; *out++ = i + 2 < n ? digit[v & 63] : '=';
    }
    *out = '\0';
}

/* connect to the next address of the host that lets us try */
static void try_address(ws_client *w, int error) {
    if (w->fd >= 0) { close(w->fd); w->fd = -1; }
    for (; w->at; w->at = w->at->ai_next) {
        w->fd = socket(w->at->ai_family, w->at->ai_socktype | SOCK_CLOEXEC | SOCK_NONBLOCK, w->at->ai_protocol);
        if (w->fd < 0) { error = errno; continue; }
        if (connect(w->fd, w->at->ai_addr, w->at->ai_addrlen) == 0 || errno == EINPROGRESS) { w->state = WS_CONNECTING; return; }
        error = errno; close(w->fd); w->fd = -1;
    }
    failed(w, "cannot connect: %s", strerror(error));
}

int ws_connect(ws_client *w, const char *host, int port, const char *path) {
    ws_close(w);
    w->nin = w->npart = 0; w->redirect = w->unknown_host = 0; w->location[0] = w->reason[0] = '\0';
    uint8_t key[WS_KEY_BYTES]; char key64[WS_KEY_LEN], service[8];
    random_bytes(key, sizeof key); base64(key, sizeof key, key64);
    snprintf(w->request, sizeof w->request, "GET %s HTTP/1.1\r\nHost: %s:%d\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
             "Sec-WebSocket-Version: 13\r\nSec-WebSocket-Key: %s\r\n\r\n", path, host, port, key64);
    snprintf(service, sizeof service, "%d", port);
    w->state = WS_CONNECTING;
    struct addrinfo want = {.ai_family = AF_UNSPEC, .ai_socktype = SOCK_STREAM};
    int rc = getaddrinfo(host, service, &want, &w->found);
    if (rc != 0) { w->found = NULL; w->unknown_host = 1; failed(w, "cannot look up the name: %s", gai_strerror(rc)); return -1; }
    w->at = w->found;
    try_address(w, 0);
    return w->state == WS_CLOSED ? -1 : 0;
}

void ws_close(ws_client *w) {
    if (w->state != WS_CLOSED && w->fd >= 0) close(w->fd);
    if (w->state != WS_CLOSED && w->found) freeaddrinfo(w->found);
    w->found = w->at = NULL; w->fd = -1; w->state = WS_CLOSED;
}

/* The little that is sent, some short commands a second, always fits into the socket's buffer; if not, the
 * connection is broken. */
static int put(ws_client *w, const void *data, size_t n) {
    ssize_t sent = send(w->fd, data, n, MSG_NOSIGNAL);
    if (sent == (ssize_t)n) return 0;
    failed(w, "cannot send: %s", sent < 0 ? strerror(errno) : "the connection is blocked");
    return -1;
}
static int put_frame(ws_client *w, int opcode, const void *data, size_t n) {
    uint8_t f[WS_SEND_MAX], *mask; size_t h = 0;
    if (n + 4 + WS_MASK_LEN > sizeof f) n = sizeof f - 4 - WS_MASK_LEN;
    f[h++] = (uint8_t)(WS_FINAL | opcode);
    if (n < WS_LENGTH_16) f[h++] = (uint8_t)(WS_MASKED | n);
    else { f[h++] = WS_MASKED | WS_LENGTH_16; f[h++] = (uint8_t)(n >> 8); f[h++] = (uint8_t)n; }
    mask = f + h; random_bytes(mask, WS_MASK_LEN); h += WS_MASK_LEN;
    for (size_t i = 0; i < n; i++) f[h+i] = ((const uint8_t *)data)[i] ^ mask[i % WS_MASK_LEN];
    return put(w, f, h + n);
}
int ws_send(ws_client *w, const char *text) { return w->state == WS_OPEN ? put_frame(w, WS_OP_TEXT, text, strlen(text)) : -1; }

/* the answer to the request; 1 once it is complete and the connection open */
static int answer(ws_client *w) {
    static const char end[] = "\r\n\r\n", location[] = "\r\nlocation:";
    char *text = (char *)w->in;
    if (w->nin >= sizeof w->in - 1) { failed(w, "the answer is too long"); return 0; }
    text[w->nin] = '\0';
    char *body = strstr(text, end);
    if (!body) return 0;
    int status = 0;
    if (sscanf(text, "HTTP/%*s %d", &status) != 1) { failed(w, "the answer is not HTTP"); return 0; }
    if (status == HTTP_SWITCHING) {
        size_t used = (size_t)(body - text) + STR_LEN(end);
        memmove(w->in, w->in + used, w->nin -= used);
        w->state = WS_OPEN;
        return 1;
    }
    int line = (int)strcspn(text, "\r\n");
    char shown[HTTP_LINE_LEN];
    snprintf(shown, sizeof shown, "%.*s", line, text);
    if (status >= HTTP_REDIRECT && status < HTTP_ERROR)
        for (char *p = text; p < body; p++) if (!strncasecmp(p, location, STR_LEN(location))) {
            p += STR_LEN(location); p += strspn(p, " ");
            snprintf(w->location, sizeof w->location, "%.*s", (int)strcspn(p, "\r\n"), p);
            w->redirect = status;
            break;
        }
    failed(w, "it answered \"%s\"", shown);
    return 0;
}

/* pass on the complete messages in the buffer */
static void messages(ws_client *w, ws_message_fn fn, void *arg) {
    size_t at = 0;
    while (w->state == WS_OPEN && w->nin - at >= 2) {
        const uint8_t *f = w->in + at; size_t h = 2; uint64_t n = f[1] & WS_LENGTH;
        const int bytes = n == WS_LENGTH_16 ? 2 : n == WS_LENGTH_64 ? 8 : 0, masked = f[1] & WS_MASKED, op = f[0] & WS_OPCODE;
        if (w->nin - at < h + (size_t)bytes + (masked ? WS_MASK_LEN : 0)) break;
        if (bytes) { n = 0; for (int i = 0; i < bytes; i++) n = n << 8 | f[h++]; }
        if (n > WS_BUFFER/2) { failed(w, "a message is too long"); return; }
        if (masked) h += WS_MASK_LEN;                          /* a server must not mask, so this is not undone */
        if (w->nin - at < h + n) break;
        const uint8_t *data = f + h; at += h + (size_t)n;
        switch (op) {
        case WS_OP_PING: put_frame(w, WS_OP_PONG, data, (size_t)n); break;
        case WS_OP_CLOSE: failed(w, "it closed the connection"); return;
        case WS_OP_CONTINUE: case WS_OP_TEXT: case WS_OP_BINARY:
            if (f[0] & WS_FINAL && op != WS_OP_CONTINUE) { fn(data, (size_t)n, arg); break; }
            if (op != WS_OP_CONTINUE) w->npart = 0;
            if (w->npart + n > sizeof w->part) { failed(w, "a message is too long"); return; }
            memcpy(w->part + w->npart, data, (size_t)n); w->npart += (size_t)n;
            if (f[0] & WS_FINAL) { fn(w->part, w->npart, arg); w->npart = 0; }
            break;
        default: break;
        }
    }
    if (w->state == WS_OPEN && at) memmove(w->in, w->in + at, w->nin -= at);
}

void ws_step(ws_client *w, int timeout_ms, ws_message_fn fn, void *arg) {
    if (w->state == WS_CLOSED) {
        struct timespec t = {timeout_ms/MS_PER_S, (long)(timeout_ms % MS_PER_S)*NS_PER_MS};
        nanosleep(&t, NULL);
        return;
    }
    struct pollfd p = {.fd = w->fd, .events = w->state == WS_CONNECTING ? POLLOUT : POLLIN};
    if (poll(&p, 1, timeout_ms) <= 0) return;
    if (w->state == WS_CONNECTING) {
        int error = 0; socklen_t len = sizeof error;
        if (getsockopt(w->fd, SOL_SOCKET, SO_ERROR, &error, &len) != 0) error = errno;
        if (error) { w->at = w->at->ai_next; try_address(w, error); return; }
        w->state = WS_ASKING;
        put(w, w->request, strlen(w->request));
        return;
    }
    ssize_t n = recv(w->fd, w->in + w->nin, sizeof w->in - 1 - w->nin, 0);
    if (n < 0 && (errno == EAGAIN || errno == EINTR)) return;
    if (n <= 0) { failed(w, n ? "connection lost: %s" : "it closed the connection", strerror(errno)); return; }
    w->nin += (size_t)n;
    if (w->state == WS_ASKING && !answer(w)) return;
    messages(w, fn, arg);
}
