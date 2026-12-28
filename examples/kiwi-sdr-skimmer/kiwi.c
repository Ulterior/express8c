/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* kiwi.c -- see kiwi.h.
 *
 * Protocol, as in the KiwiSDR project's own client (github.com/jks-prv/kiwiclient):
 *   ws://HOST:PORT/<time>/SND
 *   -> SET auth t=kiwi p=            (t=prot p=PASSWORD with a password)
 *   <- "MSG" and a byte, then name=value name=value ...
 *        audio_rate=N    -> SET AR OK in=N out=44100
 *        sample_rate=R   -> the settings of the receiver
 *        too_busy, badp, down, redirect: refused
 *   <- "SND", flags (1 byte), sequence number (4), S-meter (2, big-endian), then the samples:
 *        16 bits, big-endian, or IMA ADPCM with 4 bits
 *   -> SET keepalive, once a second
 *
 * Timing: the audio has no time stamps, so a sample's time is an anchor plus the number of samples before it.
 * Audio can arrive late but never early. So the anchor follows the earliest arrivals: audio earlier than
 * expected moves it back at once; it moves forward only if everything in a window of KIWI_WINDOW_MS came late,
 * by more than KIWI_DRIFT_S (the receiver's clock is slower than it says) or KIWI_GAP_S (audio is missing).
 * Samples go into the slot at their own time, so a gap stays silent and what follows is not shifted. Small
 * corrections wait for the next slot, because a jump in the middle of a signal makes it weaker.
 *
 * What delays all the audio, the receiver's buffer and the network, cannot be seen from this. The program finds it from
 * the time offsets of the messages, and kiwi_set_delay corrects it.
 *
 * With a list, any failure moves on to the next receiver, in random order; the address given is tried first.
 * A slot never holds audio of two receivers. */
#include <errno.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "kiwi.h"
#include "skimmer_log.h"
#include "websocket.h"

typedef struct { char host[KIWI_HOST_LEN]; int port, no_port, tls; } receiver;
typedef enum { STOPPED, WAIT_RETRY, CONNECTING, WAIT_AUDIO, STREAMING } kiwi_state;

static struct {
    kiwi_config cfg; kiwi_slot_fn fn;
    receiver now, given; int has_given;    /* the one in use, and the one from the command line */
    int other_port_tried, redirects;
    receiver *list; int nlist, *order, next, tried, picked, any_audio;
    kiwi_state state; int greeted;
    ws_client ws;
    int64_t retry_at, connect_at, audio_at, keepalive_at, backoff;      /* ms */
    double offset_khz, range_khz;          /* a converter in front of the receiver; its highest frequency */
    double sample_rate; int step_index, last_sample;
    int anchored; double anchor; int64_t nsamples;                      /* timing */
    double least_late; int64_t window_at; double delay;
    int16_t slot[NMAX]; int64_t slot_no, closed_no; int pos; long placed; /* slot being filled */
    double level_sum; long level_n;
} K;

/* ---- time and text ---- */

static int64_t now_ms(void) {
    struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec*MS_PER_S + t.tv_nsec/NS_PER_MS;
}
static double utc_now(void) {
    struct timespec t; clock_gettime(CLOCK_REALTIME, &t);
    return (double)t.tv_sec + NS_TO_S*(double)t.tv_nsec;
}
static const char *label(const receiver *r) {
    static char s[KIWI_LABEL_LEN];
    snprintf(s, sizeof s, "%s:%d", r->host, r->port);
    return s;
}
static int same(const receiver *a, const receiver *b) { return a->port == b->port && !strcmp(a->host, b->host); }

/* An address as in the browser. With http:// and no port it means port 80; a bare host the KiwiSDR's own port.
 * What follows the port, as in links copied from a receiver's page, is ignored. */
static int parse_address(const char *s, receiver *r) {
    static const struct { const char *name; int port, tls; } scheme[] =
        {{"http://", HTTP_PORT, 0}, {"ws://", HTTP_PORT, 0}, {"https://", HTTPS_PORT, 1}, {"wss://", HTTPS_PORT, 1}};
    *r = (receiver){.port = KIWI_PORT, .no_port = 1};
    s += strspn(s, " \t");
    for (size_t i = 0; i < sizeof scheme/sizeof *scheme; i++) {
        size_t n = strlen(scheme[i].name);
        if (!strncmp(s, scheme[i].name, n)) { s += n; r->port = scheme[i].port; r->tls = scheme[i].tls; break; }
    }
    size_t n = strcspn(s, ":/?# \t\r\n");
    if (n == 0 || n >= sizeof r->host) return -1;
    memcpy(r->host, s, n); r->host[n] = '\0'; s += n;
    if (*s == ':') {
        char *end; long port = strtol(s + 1, &end, DECIMAL);
        if (end == s + 1 || port <= 0 || port > MAX_PORT) return -1;
        r->port = (int)port; r->no_port = 0; s = end;
    }
    if (*s && !strchr("/?#", *s)) return -1;
    return 0;
}

/* ---- slots ---- */

static void close_slot(void) {
    if (K.slot_no < 0) return;
    K.closed_no = K.slot_no;
    kiwi_slot s = {.utc = K.slot_no*SLOT_SECONDS, .coverage = (double)K.placed/NMAX,
                   .level_dbm = K.level_n ? K.level_sum/(double)K.level_n : 0, .delay_s = K.delay};
    K.slot_no = -1;
    if (s.coverage > 1) s.coverage = 1;
    snprintf(s.receiver, sizeof s.receiver, "%s", label(&K.now));
    if (s.coverage < KIWI_COVER_MIN) {
        log_line((time_t)s.utc, KIWI_LOG_SKIP, "receiver=%s received=%.2f, too little", s.receiver, s.coverage);
        return;
    }
    K.fn(K.slot, &s);
}

static void add_samples(const int16_t *x, int n, double level) {
    const double rate = K.sample_rate > 0 ? K.sample_rate : FT8_FS, now = utc_now();
    if (!K.anchored) { K.anchor = now - n/rate; K.nsamples = 0; K.anchored = 1; K.least_late = HUGE_VAL; K.window_at = now_ms(); }
    double late = now - (K.anchor + (double)(K.nsamples + n)/rate);
    if (late < 0) { K.anchor += late; late = 0; }
    if (late < K.least_late) K.least_late = late;
    if (now_ms() - K.window_at >= KIWI_WINDOW_MS) {
        if (K.least_late > KIWI_GAP_S) log_tell("%s: %.1f s of audio are missing", label(&K.now), K.least_late);
        if (K.least_late > KIWI_DRIFT_S) K.anchor += K.least_late;
        K.least_late = HUGE_VAL; K.window_at = now_ms();
    }
    const double t = K.anchor + (double)K.nsamples/rate - K.delay;
    K.nsamples += n;
    int64_t no = (int64_t)floor(t/SLOT_SECONDS);
    int pos = (int)lround((t - (double)no*SLOT_SECONDS)*FT8_FS);
    const double slip = (double)(no - K.slot_no)*NMAX + pos - K.pos;       /* against the end of the last samples */
    if (K.slot_no >= 0 && K.pos < NMAX && fabs(slip) < KIWI_SLIP_S*FT8_FS) { no = K.slot_no; pos = K.pos; }
    for (int i = 0; i < n; i++, pos++) {
        if (pos >= NMAX) {                                          /* the next slot starts at its exact time */
            pos = (int)lround((t + i/rate - (double)(no + 1)*SLOT_SECONDS)*FT8_FS);
            if (pos < 0) { pos = NMAX; continue; }
            no++;
        }
        if (no != K.slot_no) {
            if (no < K.slot_no || no <= K.closed_no) continue;      /* the anchor went back over the end of a slot */
            close_slot();
            K.slot_no = no; K.placed = 0; K.level_sum = 0; K.level_n = 0;
            memset(K.slot, 0, sizeof K.slot);
        }
        K.slot[pos] = x[i]; K.placed++;
        K.pos = pos + 1;
    }
    K.level_sum += level; K.level_n++;
}

void kiwi_set_delay(const char *from, double delay_s) {
    if (K.state == STOPPED || strcmp(from, label(&K.now)) || fabs(delay_s) > KIWI_DELAY_MAX) return;
    const int later = (int)lround((delay_s - K.delay)*FT8_FS);
    K.delay = delay_s;
    if (K.slot_no < 0 || !later) return;
    /* what is already in the slot belongs that much earlier */
    const int from_pos = later > 0 ? later : 0, to_pos = later > 0 ? 0 : -later, n = NMAX - abs(later);
    memmove(K.slot + to_pos, K.slot + from_pos, sizeof *K.slot*(size_t)n);
    memset(later > 0 ? K.slot + n : K.slot, 0, sizeof *K.slot*(size_t)abs(later));
    K.pos -= later;
    if (K.pos < 0) K.pos = 0;
    if (K.pos > NMAX) K.pos = NMAX;
    if (K.placed > K.pos) K.placed = K.pos;
}

/* ---- which receiver, and when ---- */

static void retry_after(int64_t ms) { ws_close(&K.ws); K.state = WAIT_RETRY; K.retry_at = now_ms() + ms; }
static void use(const receiver *r) {
    if (!same(r, &K.now)) K.delay = 0;
    K.now = *r; K.other_port_tried = 0;
}

static int pick_next(void) {
    while (K.next < K.nlist) {
        const receiver *r = &K.list[K.order[K.next++]];
        if (K.has_given && same(r, &K.given)) continue;
        use(r); K.tried++; K.picked = 1;
        return 0;
    }
    return -1;
}
static void first_of_list(void) {
    for (int i = K.nlist - 1; i > 0; i--) {
        int j = (int)(((int64_t)rand() << 16 ^ rand()) % (i + 1)), t = K.order[i];
        K.order[i] = K.order[j]; K.order[j] = t;
    }
    K.next = K.tried = K.any_audio = 0;
    if (K.has_given) { use(&K.given); K.tried = 1; } else pick_next();
}

/* This receiver does not work: the next one of the list, or without a list the same one again after ms; ms = 0
 * takes a pause that gets longer each time, ms < 0 gives up. */
static void failed(int64_t ms, const char *fmt, ...) {
    char why[KIWI_REASON_LEN], from[KIWI_LABEL_LEN];
    va_list ap; va_start(ap, fmt); vsnprintf(why, sizeof why, fmt, ap); va_end(ap);
    snprintf(from, sizeof from, "%s", label(&K.now));
    ws_close(&K.ws);
    /* an address without a port can mean the KiwiSDR's own port as well */
    if (ms == 0 && !K.ws.unknown_host && K.state == CONNECTING && K.now.no_port && !K.other_port_tried && K.now.port != KIWI_PORT) {
        K.other_port_tried = 1; K.now.port = KIWI_PORT;
        log_tell("error: %s: %s", from, why);
        retry_after(KIWI_MOVE_ON_MS);
        return;
    }
    K.redirects = 0;
    if (K.nlist) {
        close_slot();
        int64_t wait = KIWI_MOVE_ON_MS;
        log_tell("error: %s: %s", from, why);
        if (pick_next() != 0) {
            if (!K.any_audio) { wait = KIWI_PASS_MS; log_tell("none of the %d receivers gave audio, starting again in %d s", K.tried, KIWI_PASS_MS/MS_PER_S); }
            first_of_list();
        }
        retry_after(wait);
    } else if (ms < 0) {
        log_tell("error: %s: %s", from, why);
        K.state = STOPPED;
    } else {
        if (ms == 0) { ms = K.backoff; K.backoff = K.backoff*2 > KIWI_BACKOFF_MAX_MS ? KIWI_BACKOFF_MAX_MS : K.backoff*2; }
        log_tell("error: %s: %s; trying again in %d s", from, why, (int)(ms/MS_PER_S));
        use(&K.given);
        retry_after(ms);
    }
}

/* a receiver that is full can name another one, and a web server can name the receiver's real address */
static void redirected(const char *to) {
    receiver r;
    if (parse_address(to, &r) != 0) failed(KIWI_BUSY_MS, "it sends us to \"%s\", which is not an address", to);
    else if (r.tls) failed(KIWI_BUSY_MS, "it sends us to %s, but https is not supported", to);
    else if (++K.redirects > KIWI_MAX_REDIRECTS) failed(KIWI_BUSY_MS, "%d redirects, and no receiver", KIWI_MAX_REDIRECTS);
    else {
        char from[KIWI_LABEL_LEN]; snprintf(from, sizeof from, "%s", label(&K.now));
        close_slot();
        use(&r);
        log_tell("%s sends us to %s", from, label(&K.now));
        retry_after(KIWI_REDIRECT_MS);
    }
}

static void connect_now(void) {
    char path[KIWI_NAME_LEN];
    K.offset_khz = 0; K.range_khz = KIWI_RANGE_DEFAULT;
    K.sample_rate = 0; K.step_index = K.last_sample = 0; K.anchored = 0; K.greeted = 0;
    K.state = CONNECTING;
    K.connect_at = K.audio_at = K.keepalive_at = now_ms();
    snprintf(path, sizeof path, "/%lld/SND", (long long)time(NULL));        /* only has to be new each time */
    log_tell("connecting to %s%s", label(&K.now), K.picked ? ", chosen at random" : "");
    K.picked = 0;
    ws_connect(&K.ws, K.now.host, K.now.port, path);                       /* kiwi_step sees if it failed */
    K.connect_at = now_ms();
}

/* ---- messages of the receiver ---- */

static void set(const char *fmt, ...) {
    char s[KIWI_COMMAND_LEN];
    va_list ap; va_start(ap, fmt); vsnprintf(s, sizeof s, fmt, ap); va_end(ap);
    ws_send(&K.ws, s);
}
static void keepalive(void) {
    if (now_ms() - K.keepalive_at < KIWI_KEEPALIVE_MS) return;
    set("SET keepalive"); K.keepalive_at = now_ms();
}

static void refused(int code) {
    switch (code) {
    case 0: return;                                                        /* accepted */
    case 1: failed(-1, K.cfg.password[0] ? "the password is wrong" : "it wants a password, or all places without one are taken"); return;
    case 2: failed(KIWI_ADDRESS_MS, "it is still looking up its own address"); return;
    case 5: failed(KIWI_BUSY_MS, "it allows one connection from each address and has one from yours"); return;
    case 6: failed(KIWI_UPDATE_MS, "it is updating its database"); return;
    default: failed(KIWI_BUSY_MS, "it refused the connection (badp=%d)", code); return;
    }
}

static int hex(char c) {
    static const char digits[] = "0123456789abcdef";
    const char *p = c ? strchr(digits, c >= 'A' && c <= 'F' ? c - 'A' + 'a' : c) : NULL;
    return p ? (int)(p - digits) : -1;
}
static void percent_decode(char *s) {
    char *out = s;
    for (; *s; s++) {
        if (*s == '%' && hex(s[1]) >= 0 && hex(s[2]) >= 0) { *out++ = (char)(hex(s[1]) << 4 | hex(s[2])); s += 2; }
        else *out++ = *s;
    }
    *out = '\0';
}

static void tune(void) {
    const double khz = K.cfg.freq_khz - K.offset_khz;
    if (khz < 0 || khz > K.range_khz) { failed(-1, "it does not receive %.3f kHz", K.cfg.freq_khz); return; }
    set("SET mod=usb low_cut=%d high_cut=%d freq=%.3f", K.cfg.centre_hz - K.cfg.width_hz/2, K.cfg.centre_hz + K.cfg.width_hz/2, khz);
}

static void on_setting(const char *name, char *value) {
    if (!strcmp(name, "audio_rate")) set("SET AR OK in=%d out=44100", atoi(value));
    else if (!strcmp(name, "sample_rate")) {
        K.sample_rate = atof(value);
        if (fabs(K.sample_rate - FT8_FS) > KIWI_RATE_SPREAD) { failed(-1, "its audio has %.0f samples/s, only %d are supported", K.sample_rate, FT8_FS); return; }
        set("SET squelch=0 max=0");
        set("SET genattn=0");
        set("SET gen=0 mix=-1");
        set("SET ident_user=%s", K.cfg.user);
        tune();
        set("SET agc=1 hang=0 thresh=-100 slope=6 decay=1000 manGain=50");
        set("SET compression=0");                                          /* compressing would add noise */
        set("SET keepalive");
        K.keepalive_at = now_ms();
        if (K.state == CONNECTING) { K.state = WAIT_AUDIO; K.audio_at = now_ms(); }
    }
    else if (!strcmp(name, "bandwidth")) { if (atof(value) > 0) K.range_khz = atof(value)/HZ_PER_KHZ; }
    else if (!strcmp(name, "freq_offset")) {
        const int changed = K.offset_khz != atof(value);
        K.offset_khz = atof(value);
        if (changed && K.state != CONNECTING) tune();
    }
    else if (!strcmp(name, "too_busy")) failed(KIWI_BUSY_MS, "all %s places are taken", value);
    else if (!strcmp(name, "monitor")) failed(KIWI_BUSY_MS, "all places are taken");
    else if (!strcmp(name, "ip_limit")) failed(-1, "your address has used up its %d minutes for today", atoi(value));
    else if (!strcmp(name, "badp")) refused(atoi(value));
    else if (!strcmp(name, "down")) failed(KIWI_BUSY_MS, "it is switched off");
    else if (!strcmp(name, "redirect")) { percent_decode(value); redirected(value); }
}

static int16_t adpcm(int code) {
    static const int step[ADPCM_STEPS] = {
        7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97,
        107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
        876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428,
        4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350,
        22385, 24623, 27086, 29794, 32767};
    static const int move[ADPCM_CODES] = {-1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8};
    const int s = step[K.step_index];
    int d = (s >> 3) + (code & 1 ? s >> 2 : 0) + (code & 2 ? s >> 1 : 0) + (code & 4 ? s : 0), v = K.last_sample + (code & 8 ? -d : d);
    K.step_index += move[code];
    if (K.step_index < 0) K.step_index = 0;
    if (K.step_index >= ADPCM_STEPS) K.step_index = ADPCM_STEPS - 1;
    if (v > SAMPLE_MAX) v = SAMPLE_MAX;
    if (v < -SAMPLE_MAX - 1) v = -SAMPLE_MAX - 1;
    K.last_sample = v;
    return (int16_t)v;
}

static void on_audio(const uint8_t *b, size_t len) {
    if (len <= KIWI_SND_HEADER || b[0] & KIWI_FLAG_STEREO) return;
    const int flags = b[0];
    const double level = KIWI_METER_SCALE*(b[KIWI_SND_METER] << 8 | b[KIWI_SND_METER+1]) + KIWI_METER_ZERO;
    if (K.state != STREAMING) {
        K.state = STREAMING; K.backoff = KIWI_BACKOFF_MIN_MS; K.redirects = 0; K.any_audio = 1;
        log_tell("receiving %s, %.3f kHz USB, %.0f dBm%s", label(&K.now), K.cfg.freq_khz, level, flags & KIWI_FLAG_ADPCM ? ", compressed" : "");
    }
    K.audio_at = now_ms();
    int16_t x[KIWI_CHUNK]; int n = 0;
    for (size_t i = KIWI_SND_HEADER; i < len; ) {
        if (flags & KIWI_FLAG_ADPCM) { x[n++] = adpcm(b[i] & 0x0f); x[n++] = adpcm(b[i] >> 4); i++; }
        else if (i + 1 < len) { x[n++] = (int16_t)(flags & KIWI_FLAG_LITTLE ? b[i] | b[i+1] << 8 : b[i] << 8 | b[i+1]); i += 2; }
        else break;
        if (n > KIWI_CHUNK - 2) { add_samples(x, n, level); n = 0; }
    }
    if (n) add_samples(x, n, level);
}

static void on_message(const uint8_t *b, size_t len, void *arg) {
    (void)arg;
    if (len <= KIWI_TAG_LEN) return;
    const uint8_t *rest = b + KIWI_TAG_LEN; len -= KIWI_TAG_LEN;
    if (!memcmp(b, "SND", KIWI_TAG_LEN)) { on_audio(rest, len); return; }
    if (memcmp(b, "MSG", KIWI_TAG_LEN)) return;
    char text[KIWI_MSG_LEN], *save = NULL;
    snprintf(text, sizeof text, "%.*s", (int)len - 1, (const char *)rest + 1);
    for (char *p = strtok_r(text, " ", &save); p && K.ws.state == WS_OPEN; p = strtok_r(NULL, " ", &save)) {
        char *value = strchr(p, '=');
        if (value) *value++ = '\0'; else value = p + strlen(p);
        on_setting(p, value);
    }
}

/* ---- public ---- */

int kiwi_load_list(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    char line[KIWI_URL_LEN]; int size = 0, skipped = 0;
    while (fgets(line, sizeof line, f)) {
        const char *s = line + strspn(line, " \t\r\n");
        line[strcspn(line, "\r\n")] = '\0';
        if (!*s || *s == '#') continue;
        if (K.nlist == size) {
            size += KIWI_LIST_GROW;
            receiver *more = realloc(K.list, (size_t)size*sizeof *more);
            if (!more) break;
            K.list = more;
        }
        if (parse_address(s, &K.list[K.nlist]) != 0 || K.list[K.nlist].tls) skipped++; else K.nlist++;
    }
    fclose(f);
    if (skipped) log_tell("%s: %d line%s skipped, not an address or https", path, skipped, skipped == 1 ? "" : "s");
    K.order = malloc((size_t)(K.nlist + 1)*sizeof *K.order);
    if (!K.order) { K.nlist = 0; return -1; }
    for (int i = 0; i < K.nlist; i++) K.order[i] = i;
    return K.nlist;
}

int kiwi_start(const kiwi_config *cfg, kiwi_slot_fn fn) {
    K.cfg = *cfg; K.fn = fn; K.slot_no = K.closed_no = -1; K.backoff = KIWI_BACKOFF_MIN_MS;
    K.has_given = cfg->address[0] != '\0';
    if (K.has_given && parse_address(cfg->address, &K.given) != 0) { log_tell("\"%s\" is not an address", cfg->address); return -1; }
    if (K.has_given && K.given.tls) { log_tell("receivers with https are not supported"); return -1; }
    if (!(K.cfg.freq_khz >= KIWI_FREQ_MIN && K.cfg.freq_khz <= KIWI_FREQ_MAX)) {
        log_tell("the frequency is in kHz, %.0f to %.0f, for example %.0f", KIWI_FREQ_MIN, KIWI_FREQ_MAX, KIWI_FREQ_EXAMPLE);
        return -1;
    }
    const int low = cfg->centre_hz - cfg->width_hz/2, high = cfg->centre_hz + cfg->width_hz/2;
    if (cfg->width_hz < KIWI_WIDTH_MIN || low < 0 || high > KIWI_PASSBAND_MAX) {
        log_tell("the passband must be at least %d Hz wide and within 0 to %d Hz", KIWI_WIDTH_MIN, KIWI_PASSBAND_MAX);
        return -1;
    }
    if (!K.has_given && !K.nlist) { log_tell("no address, and no list of receivers (" KIWI_LIST_FILE ")"); return -1; }
    srand((unsigned)time(NULL) ^ (unsigned)now_ms());
    if (K.nlist) first_of_list(); else use(&K.given);
    connect_now();
    return 0;
}

int kiwi_step(void) {
    if (K.state == STOPPED) return -1;
    ws_step(&K.ws, KIWI_STEP_MS, on_message, NULL);
    const int64_t t = now_ms();
    if (K.slot_no >= 0 && utc_now() > (double)(K.slot_no + 1)*SLOT_SECONDS + K.delay + KIWI_FLUSH_S) close_slot();
    if (K.state == STOPPED) return -1;
    if (K.state == WAIT_RETRY) { if (t >= K.retry_at) connect_now(); return 0; }
    if (K.ws.state == WS_CLOSED) {
        if (K.ws.redirect) { char to[KIWI_URL_LEN]; memcpy(to, K.ws.location, sizeof to); redirected(to); }
        else failed(0, "%s", K.ws.reason);
    } else if (K.state == CONNECTING && t - K.connect_at > (K.nlist ? KIWI_CONNECT_LIST_MS : KIWI_CONNECT_MS)) {
        failed(0, "no answer");
    } else if (K.state != CONNECTING && t - K.audio_at > KIWI_STALL_MS) {
        failed(0, "no audio for %d s", KIWI_STALL_MS/MS_PER_S);
    } else if (K.ws.state == WS_OPEN) {
        if (!K.greeted) {
            const int own = K.cfg.password[0] && K.has_given && same(&K.now, &K.given);
            if (own) set("SET auth t=prot p=%s", K.cfg.password); else set("SET auth t=kiwi p=");
            K.greeted = 1;
        }
        if (K.state != CONNECTING) keepalive();
    }
    return K.state == STOPPED ? -1 : 0;
}

void kiwi_next(void) {
    if (!K.nlist) { log_tell("there is no list of receivers to choose from"); return; }
    ws_close(&K.ws);
    close_slot();
    K.redirects = 0;
    const receiver before = K.now;
    for (int i = 0; i < 2; i++) {
        if (pick_next() != 0) first_of_list();
        if (!same(&K.now, &before)) break;
    }
    retry_after(0);
}

void kiwi_leave(const char *receiver, int slots) {
    if (!K.nlist || strcmp(receiver, label(&K.now))) return;
    log_tell("%s: no message in %d slots, going on to another receiver", receiver, slots);
    kiwi_next();
}

void kiwi_stop(void) {
    ws_close(&K.ws);
    free(K.list); free(K.order);
    K.list = NULL; K.order = NULL; K.nlist = 0; K.state = STOPPED;
}
