/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* kiwi_sdr_skimmer.c -- decode FT8 live from a KiwiSDR receiver on the internet and print the messages.
 *
 *   kiwi-sdr-skimmer <band or frequency in kHz> [address] [options]
 *
 * The main thread looks after the network. A second thread decodes, and keeps one decode context for all slots,
 * so that callsigns heard earlier are known later. With --extra-deep it also keeps a memory of the last slots, for messages that are
 * expected (csrc/memory.c). Messages go to stdout, everything else to stderr, and all of it with
 * more details to the file of --output. */
#ifdef _WIN32               /* first, because it uses some names of ft8_constants.h itself */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#undef RGB
#else
#include <unistd.h>
#endif
#include <math.h>
#include <pthread.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include "../../csrc/pool.h"
#include "../../decode_ft8.h"
#include "../../ft8_constants.h"
#include "../../json_line.h"
#include "../../program_path.h"
#include "../../wav.h"
#include "kiwi.h"
#include "skimmer_log.h"

typedef struct { kiwi_slot info; int16_t samples[NMAX]; } job;
static struct {
    pthread_mutex_t lock; pthread_cond_t changed;
    job wait[KIWI_QUEUE]; int first, count; bool stop;
    int depth; bool extra_deep, json; double freq_khz; cty *countries; const char *save_dir;
    bool next;                         /* Enter was pressed */
    char late_from[KIWI_LABEL_LEN]; double late_s; bool late_new;      /* what decoder() found out about the delay */
    ft8_memory *memory;                /* with --extra-deep: what this receiver has heard */
    char quiet[KIWI_LABEL_LEN];        /* decoder() found nothing from this receiver for a while, or empty */
} D = {.lock = PTHREAD_MUTEX_INITIALIZER, .changed = PTHREAD_COND_INITIALIZER, .depth = KIWI_DEPTH_DEFAULT};

static volatile sig_atomic_t interrupted;
static void on_signal(int s) { signal(s, SIG_DFL); interrupted = 1; }     /* a second Ctrl+C ends it at once */

static double seconds(void) {
    struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + NS_TO_S*(double)t.tv_nsec;
}

static void save(const job *j, const struct tm *utc) {
    char path[PATH_LEN], name[KIWI_NAME_LEN];
    strftime(name, sizeof name, KIWI_SAVE_NAME, utc);
    snprintf(path, sizeof path, "%s%s", D.save_dir, name);
    FILE *f = fopen(path, "wb");
    bool ok = f && write_wav_header(f, 1, FT8_FS, NMAX) == 0;
    for (int i = 0; ok && i < NMAX; i++) ok = putc(j->samples[i] & 0xff, f) != EOF && putc(j->samples[i] >> 8 & 0xff, f) != EOF;
    if (f && fclose(f) != 0) ok = false;
    if (!ok) log_tell("cannot write %s", path);
}

static void tell_delay(const char from[KIWI_LABEL_LEN], double late_s) {
    pthread_mutex_lock(&D.lock);
    memcpy(D.late_from, from, KIWI_LABEL_LEN); D.late_s = late_s; D.late_new = true;
    pthread_mutex_unlock(&D.lock);
}
/* How late does the audio of this receiver arrive? The stations send at the right time, most of them, so it is the
 * median of their time offsets. */
static void find_delay(const kiwi_slot *slot, const decodeArray *found) {
    static char from[KIWI_LABEL_LEN]; static double late[KIWI_DELAY_KEEP]; static size_t n; static int empty;
    if (strcmp(from, slot->receiver)) { memcpy(from, slot->receiver, sizeof from); n = 0; empty = 0; }
    for (size_t i = 0; i < found->cnt; i++) if (!found->results[i].expected) late[n++ % KIWI_DELAY_KEEP] = slot->delay_s + found->results[i].dr;
    empty = found->cnt ? 0 : empty + 1;
    if (n < KIWI_DELAY_MESSAGES) {
        if (empty < KIWI_DELAY_EMPTY) return;
        empty = 0;
        tell_delay(from, slot->delay_s > 0 ? 0 : KIWI_DELAY_GUESS);
        return;
    }
    const int have = n < KIWI_DELAY_KEEP ? (int)n : KIWI_DELAY_KEEP;
    double sorted[KIWI_DELAY_KEEP];
    for (int i = 0; i < have; i++) {
        int k = i; for (; k > 0 && sorted[k-1] > late[i]; k--) sorted[k] = sorted[k-1];
        sorted[k] = late[i];
    }
    const double median = 0.5*(sorted[have/2] + sorted[(have-1)/2]);
    if (fabs(median - slot->delay_s) < KIWI_DELAY_STEP) return;
    if (fabs(median - slot->delay_s) > KIWI_SLIP_S) log_tell("the audio arrives %.1f s %s, corrected from now on", fabs(median), median > 0 ? "late" : "early");
    tell_delay(from, median);
}

/* A receiver without messages may have no antenna, or its band is closed */
static void find_quiet(const kiwi_slot *slot, size_t messages) {
    static char from[KIWI_LABEL_LEN]; static int empty;
    if (strcmp(from, slot->receiver)) { memcpy(from, slot->receiver, sizeof from); empty = 0; }
    empty = messages ? 0 : empty + 1;
    if (empty < KIWI_QUIET_SLOTS) return;
    empty = 0;
    pthread_mutex_lock(&D.lock);
    memcpy(D.quiet, from, sizeof from);
    pthread_mutex_unlock(&D.lock);
}

/* after the SNR: how was this message found? */
static const char *mark(const decodeResult *r) { return r->expected ? EXPECTED_MARK : r->extra_deep ? EXTRA_DEEP_MARK : ""; }

static void print_json(const kiwi_slot *slot, const struct tm *utc, const decodeResult *r) {
    char time[KIWI_JSON_TIME_LEN];
    strftime(time, sizeof time, KIWI_JSON_TIME, utc);
    fputs(time, stdout);
    json_string(stdout, slot->receiver);
    printf(KIWI_JSON_ROW, slot->level_dbm, slot->coverage, D.freq_khz, D.freq_khz + r->freq/HZ_PER_KHZ);
    json_message(stdout, r, D.countries);
    puts("}");
}

/* The slot and its messages, for the file of --output */
static void log_slot(const job *j, const decodeArray *out, double took) {
    const time_t start = (time_t)j->info.utc;
    double sum = 0; int peak = 0;
    for (int i = 0; i < NMAX; i++) { const int v = abs(j->samples[i]); sum += (double)v*v; if (v > peak) peak = v; }
    struct timespec now; clock_gettime(CLOCK_REALTIME, &now);
    const double ready = (double)(now.tv_sec - start) + NS_TO_S*(double)now.tv_nsec - SLOT_SECONDS;
    log_line(start, KIWI_LOG_SLOT, KIWI_LOG_SLOT_ROW, j->info.receiver, j->info.level_dbm, j->info.coverage, j->info.delay_s,
             sqrt(sum/(j->info.coverage*NMAX)), peak, out->cnt, took, ready);
    for (size_t i = 0; i < out->cnt; i++) {
        const decodeResult *r = &out->results[i];
        const char *country = D.countries ? sender_country(D.countries, r->decoded) : "";
        log_line(start, KIWI_LOG_MESSAGE, KIWI_LOG_ROW, r->snr, mark(r), r->dr, r->freq, r->sync, r->qual,
                 r->decoded, country[0] ? " | " : "", country);
    }
    log_flush();
}

static void decode(job *j) {
    static decodeResult found[MAXDECODES];
    decodeArray out = {0, MAXDECODES, found};
    decodeParamsFT8 p;
    set_default_decode_ft8_params(&p);
    p.audio_samples = j->samples;
    p.ndepth = D.depth; p.extra_deep = D.extra_deep;
    p.nfa = BAND_LOW; p.nfb = BAND_HIGH;
    static char from[KIWI_LABEL_LEN]; static double delay;     /* the memory is for one receiver, and for times that stay the same */
    if (D.memory && (strcmp(from, j->info.receiver) || fabs(delay - j->info.delay_s) > KIWI_DELAY_STEP/2)) ft8_memory_clear(D.memory);
    memcpy(from, j->info.receiver, sizeof from); delay = j->info.delay_s;
    p.memory = D.memory; p.slot = (long)(j->info.utc/SLOT_SECONDS);

    const time_t start = (time_t)j->info.utc;
    const struct tm utc = utc_time(start);
    if (D.save_dir) save(j, &utc);
    const double t0 = seconds();
    if (decode_ft8(&p, &out) != 0) { log_tell("decoding failed"); return; }
    const double took = seconds() - t0;
    fprintf(stderr, "---- %02d:%02d:%02d UTC  %s  %.0f dBm", utc.tm_hour, utc.tm_min, utc.tm_sec, j->info.receiver, j->info.level_dbm);
    if (j->info.coverage < 0.995) fprintf(stderr, "  (%.0f%% of the slot received)", 100*j->info.coverage);
    fputc('\n', stderr);
    for (size_t i = 0; i < out.cnt; i++) {
        const decodeResult *r = &found[i];
        if (D.json) { print_json(&j->info, &utc, r); continue; }
        const char *country = D.countries ? sender_country(D.countries, r->decoded) : "";
        printf(KIWI_ROW, utc.tm_hour, utc.tm_min, utc.tm_sec, r->snr, mark(r), r->dr, r->freq);
        if (country[0]) printf(KIWI_MESSAGE_COUNTRY, r->decoded, country);
        else printf(KIWI_MESSAGE, r->decoded);
    }
    fflush(stdout);
    fprintf(stderr, "%zu message%s, decoded in %.2f s\n", out.cnt, out.cnt == 1 ? "" : "s", took);
    log_slot(j, &out, took);
    find_delay(&j->info, &out);
    find_quiet(&j->info, out.cnt);
}

static void *decoder(void *arg) {
    static job now;
    void *ctx = NULL; float unused = 0;
    (void)arg;
    new_decode_context(&ctx, &unused);
    decode_context_set_for_thread(ctx);
    if (D.extra_deep) D.memory = ft8_memory_new();
    pthread_mutex_lock(&D.lock);
    for (;;) {
        while (!D.count && !D.stop) pthread_cond_wait(&D.changed, &D.lock);
        if (D.stop) break;
        now = D.wait[D.first];
        D.first = (D.first + 1) % KIWI_QUEUE; D.count--;
        pthread_mutex_unlock(&D.lock);
        decode(&now);
        pthread_mutex_lock(&D.lock);
    }
    pthread_mutex_unlock(&D.lock);
    ft8_memory_free(D.memory);
    destroy_decode_context(&ctx);
    return NULL;
}

static void on_slot(const int16_t samples[NMAX], const kiwi_slot *slot) {
    pthread_mutex_lock(&D.lock);
    if (D.count == KIWI_QUEUE) {
        log_tell("decoding takes too long, a slot is left out; try a lower " KIWI_OPT_DEPTH);
        log_line((time_t)slot->utc, KIWI_LOG_SKIP, "receiver=%s received=%.2f, no time to decode it", slot->receiver, slot->coverage);
    } else {
        job *j = &D.wait[(D.first + D.count++) % KIWI_QUEUE];
        j->info = *slot;
        memcpy(j->samples, samples, sizeof j->samples);
        pthread_cond_signal(&D.changed);
    }
    pthread_mutex_unlock(&D.lock);
}

/* Waits for Enter. Reads without the C library, whose lock on stdin would hold up the end of the program. */
static void *keyboard(void *arg) {
    char c;
    (void)arg;
#ifdef _WIN32
    const HANDLE in = GetStdHandle(STD_INPUT_HANDLE); DWORD n;
    while (ReadFile(in, &c, 1, &n, NULL) && n == 1)
#else
    while (read(STDIN_FILENO, &c, 1) == 1)
#endif
        if (c == '\n') { pthread_mutex_lock(&D.lock); D.next = true; pthread_mutex_unlock(&D.lock); }
    return NULL;
}

/* The list is next to the program, or in its folder in the sources. Number of receivers, or -1. */
static int load_list(const char *argv_list) {
    int n;
    if (argv_list) {
        n = kiwi_load_list(argv_list);
        if (n < 0) fprintf(stderr, "cannot read %s\n", argv_list);
        return n;
    }
    static const char *const place[] = {KIWI_LIST_FILE, KIWI_LIST_SOURCE};
    for (size_t i = 0; i < sizeof place/sizeof *place; i++) {
        char path[PATH_LEN];
        if (path_beside_program(place[i], path) && (n = kiwi_load_list(path)) >= 0) return n;
    }
    return 0;                          /* fine with an address; kiwi_start tells if there is none */
}

static const struct { const char *name; double khz; } bands[] = KIWI_BANDS;
enum { BANDS = sizeof bands/sizeof bands[0] };

/* The frequency of a band such as 20m, or 0 */
static double band_khz(const char *name) {
    for (int i = 0; i < BANDS; i++) if (!strcasecmp(name, bands[i].name)) return bands[i].khz;
    return 0;
}

static int usage(FILE *f, const char *prog, int status) {
    fprintf(f, "usage: %s <band or frequency in kHz> [address] [options]\n\n"
        "Decodes FT8 live from a KiwiSDR receiver on the internet. Enter changes to another\n"
        "receiver of the list, Ctrl+C stops.\n"
        "Without an address it takes receivers from " KIWI_LIST_FILE ", in random order.\n"
        "It also goes on to those when the given receiver fails, or when a receiver brings no\n"
        "message in %d slots.\n\n"
        "example: %s " KIWI_BAND_EXAMPLE "\n\n"
        "  bands:", prog, KIWI_QUIET_SLOTS, prog);
    for (int i = 0; i < BANDS; i++) fprintf(f, "%s%s %.0f", i == 0 ? " " : i == BANDS/2 ? ",\n         " : ", ", bands[i].name, bands[i].khz);
    fprintf(f, "\n\n"
        "  " KIWI_OPT_DEPTH " N        1, 2 or 3 (%d)\n"
        "  " OPT_EXTRA_DEEP "     search longer for weak signals; what only this finds has a " EXTRA_DEEP_MARK " after the SNR.\n"
        "                   Also look for messages that are expected from the last slots; those have a " EXPECTED_MARK "\n"
        "  " OPT_JSON "           print each message as a JSON object\n"
        "  " OPT_CTY "[=FILE] add the country of the caller; with " OPT_JSON " also its zones and position\n"
        "  " KIWI_OPT_LIST " FILE      another list of receivers, one address per line\n"
        "  " KIWI_OPT_USER " NAME      name in the receiver's list of users (" KIWI_USER_DEFAULT ")\n"
        "  " KIWI_OPT_PASSWORD " PW    password for the given address\n"
        "  " KIWI_OPT_CENTRE " HZ, " KIWI_OPT_WIDTH " HZ  centre and width of the passband (%d, %d)\n"
        "  " KIWI_OPT_SAVE " FOLDER    also save every slot as a WAV file\n"
        "  " KIWI_OPT_OUTPUT " FILE    also write everything to this file: messages with details, receivers, errors\n",
        KIWI_DEPTH_DEFAULT, KIWI_CENTRE_DEFAULT, KIWI_WIDTH_DEFAULT);
    return status;
}

int main(int argc, char **argv) {
    kiwi_config cfg = {.centre_hz = KIWI_CENTRE_DEFAULT, .width_hz = KIWI_WIDTH_DEFAULT, .user = KIWI_USER_DEFAULT};
    const char *list = NULL, *ctyfile = NULL, *output = NULL; bool wantcty = false;
    if (argc == 1) return usage(stdout, argv[0], EXIT_USAGE);
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i], *v = i + 1 < argc ? argv[i+1] : NULL;
        char *end = NULL; const double band = band_khz(a), number = band ? band : strtod(a, &end);
        const bool numeric = band || (a[0] >= '0' && a[0] <= '9' && !*end);
        if (!strcmp(a, KIWI_OPT_HELP) || !strcmp(a, "-h")) return usage(stdout, argv[0], EXIT_OK);
        else if (!strcmp(a, OPT_EXTRA_DEEP)) D.extra_deep = true;
        else if (!strcmp(a, OPT_JSON)) D.json = true;
        else if (!strcmp(a, OPT_CTY)) wantcty = true;
        else if (!strncmp(a, OPT_CTY_FILE, STR_LEN(OPT_CTY_FILE))) { wantcty = true; ctyfile = a + STR_LEN(OPT_CTY_FILE); }
        else if (v && !strcmp(a, KIWI_OPT_DEPTH))    { D.depth = atoi(v); i++; }
        else if (v && !strcmp(a, KIWI_OPT_LIST))     { list = v; i++; }
        else if (v && !strcmp(a, KIWI_OPT_USER))     { snprintf(cfg.user, sizeof cfg.user, "%s", v); i++; }
        else if (v && !strcmp(a, KIWI_OPT_PASSWORD)) { snprintf(cfg.password, sizeof cfg.password, "%s", v); i++; }
        else if (v && !strcmp(a, KIWI_OPT_CENTRE))   { cfg.centre_hz = atoi(v); i++; }
        else if (v && !strcmp(a, KIWI_OPT_WIDTH))    { cfg.width_hz = atoi(v); i++; }
        else if (v && !strcmp(a, KIWI_OPT_SAVE))     { D.save_dir = v; i++; }
        else if (v && !strcmp(a, KIWI_OPT_OUTPUT))   { output = v; i++; }
        else if (numeric && cfg.freq_khz == 0 && !cfg.address[0]) cfg.freq_khz = number;
        else if (!numeric && cfg.freq_khz != 0 && a[0] && a[0] != '-' && !cfg.address[0]) snprintf(cfg.address, sizeof cfg.address, "%s", a);
        else if (cfg.freq_khz == 0 && a[0] != '-') { fprintf(stderr, "the band or frequency has to come first, not \"%s\"\n\n", a); return usage(stderr, argv[0], EXIT_USAGE); }
        else { fprintf(stderr, "cannot use \"%s\"\n\n", a); return usage(stderr, argv[0], EXIT_USAGE); }
    }
    if (cfg.freq_khz == 0) { fprintf(stderr, "the band or frequency is missing\n\n"); return usage(stderr, argv[0], EXIT_USAGE); }
    if (D.depth < DEPTH_FAST || D.depth > DEPTH_DEEP) { fprintf(stderr, "the depth is 1, 2 or 3\n"); return EXIT_USAGE; }
    if (D.extra_deep && D.depth == DEPTH_FAST) { fprintf(stderr, OPT_EXTRA_DEEP " needs depth 2 or 3\n"); return EXIT_USAGE; }
    if (output && log_open(output) != 0) { fprintf(stderr, "cannot write %s\n", output); return EXIT_BAD_INPUT; }
    const int receivers = load_list(list);
    if (receivers < 0) return EXIT_BAD_INPUT;
    D.freq_khz = cfg.freq_khz;
    if (wantcty && !(D.countries = cty_load(ctyfile))) { fprintf(stderr, "cannot read %s\n", ctyfile ? ctyfile : CTY_FILE); return EXIT_BAD_INPUT; }

    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);
#ifdef SIGTTIN
    signal(SIGTTIN, SIG_IGN);          /* go on without a keyboard in the background */
#endif
    log_line(0, KIWI_LOG_BEGIN, "kiwi-sdr-skimmer " EXPRESS8C_VERSION " for " PLATFORM ", %.3f kHz, passband %d to %d Hz, depth %d%s, %d threads, %s%s, %s (%d receivers)%s%s",
             D.freq_khz, cfg.centre_hz - cfg.width_hz/2, cfg.centre_hz + cfg.width_hz/2, D.depth, D.extra_deep ? " " OPT_EXTRA_DEEP : "", ft8_threads(),
             cfg.address[0] ? "address " : "no address", cfg.address, list ? list : KIWI_LIST_FILE, receivers, D.save_dir ? ", slots saved in " : "", D.save_dir ? D.save_dir : "");
    log_line(0, KIWI_LOG_BEGIN, "%s", KIWI_LOG_COLUMNS);
    fprintf(stderr, "Enter: another receiver, Ctrl+C: stop\n");
    if (kiwi_start(&cfg, on_slot) != 0) { kiwi_stop(); return EXIT_USAGE; }

    pthread_t thread, keys;
    if (pthread_create(&thread, NULL, decoder, NULL) != 0) { fprintf(stderr, "cannot start a thread\n"); return EXIT_BAD_INPUT; }
    if (pthread_create(&keys, NULL, keyboard, NULL) == 0) pthread_detach(keys);
    int status = EXIT_OK;
    while (!interrupted) {
        if (kiwi_step() != 0) { status = EXIT_BAD_INPUT; break; }
        pthread_mutex_lock(&D.lock);
        const bool late = D.late_new, next = D.next; const double late_s = D.late_s; char from[KIWI_LABEL_LEN], quiet[KIWI_LABEL_LEN];
        memcpy(from, D.late_from, sizeof from); D.late_new = D.next = false;
        memcpy(quiet, D.quiet, sizeof quiet); D.quiet[0] = 0;
        pthread_mutex_unlock(&D.lock);
        if (late) kiwi_set_delay(from, late_s);
        if (next) { log_line(0, KIWI_LOG_NOTE, "Enter was pressed"); kiwi_next(); }
        else if (quiet[0]) kiwi_leave(quiet, KIWI_QUIET_SLOTS);
    }

    kiwi_stop();
    pthread_mutex_lock(&D.lock); D.stop = true; pthread_cond_signal(&D.changed); pthread_mutex_unlock(&D.lock);
    pthread_join(thread, NULL);
    log_line(0, KIWI_LOG_NOTE, interrupted ? "stopped" : "no receiver left, stopped");
    log_close();
    cty_free(D.countries);
    ft8_pool_stop();
    return status;
}
