/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* websocket.h -- a WebSocket client (RFC 6455) without encryption, as much as a KiwiSDR needs. */
#ifndef KIWI_WEBSOCKET_H
#define KIWI_WEBSOCKET_H
#include <stddef.h>
#include <stdint.h>
#include "../../ft8_constants.h"

typedef enum { WS_CLOSED, WS_CONNECTING, WS_ASKING, WS_OPEN } ws_state;
struct addrinfo;
typedef struct {
    ws_state state;
    intptr_t fd;
    struct addrinfo *found, *at;       /* the addresses of the host, and the one tried now */
    char request[WS_SEND_MAX];
    uint8_t in[WS_BUFFER]; size_t nin;             /* received, not yet used */
    uint8_t part[WS_BUFFER]; size_t npart;         /* message that comes in several frames */
    uint64_t skip; int leave_out;                  /* rest of a frame, and of a message, that is too long */
    int redirect;                      /* HTTP status, if the answer was a redirect to: */
    char location[KIWI_URL_LEN];
    int unknown_host;                  /* the name does not exist */
    char reason[KIWI_REASON_LEN];      /* why it closed */
} ws_client;

typedef void (*ws_message_fn)(const uint8_t *data, size_t len, void *arg);

/* Start connecting; looking up the name can take some seconds. -1 with a reason if that failed. */
int  ws_connect(ws_client *w, const char *host, int port, const char *path);
/* Wait up to timeout_ms for the network, and pass on each complete message, except those longer than half of
 * WS_BUFFER. The function called may close w. */
void ws_step(ws_client *w, int timeout_ms, ws_message_fn fn, void *arg);
int  ws_send(ws_client *w, const char *text);
void ws_close(ws_client *w);
#endif
