/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* skimmer_log.c -- see skimmer_log.h */
#ifdef _WIN32
#include <io.h>
#define SYNC(f) _commit(_fileno(f))
#else
#include <unistd.h>
#define SYNC(f) fsync(fileno(f))
#endif
#include <pthread.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include "../../ft8_constants.h"
#include "skimmer_log.h"

static FILE *file; static bool failed;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

struct tm utc_time(time_t t) {
    struct tm utc = {0};
#ifdef _WIN32
    gmtime_s(&utc, &t);
#else
    gmtime_r(&t, &utc);
#endif
    return utc;
}

int log_open(const char *path) {
    file = fopen(path, "a");
    if (!file) return -1;
    fputc('\n', file);                 /* a power cut can have left half a line */
    return 0;
}

void log_close(void) {
    log_flush();
    pthread_mutex_lock(&lock);
    if (file) fclose(file);
    file = NULL;
    pthread_mutex_unlock(&lock);
}

static void add(time_t at, const char *kind, const char *fmt, va_list ap) {
    pthread_mutex_lock(&lock);
    if (file) {
        char when[KIWI_LOG_TIME_LEN]; const struct tm utc = utc_time(at ? at : time(NULL));
        strftime(when, sizeof when, KIWI_LOG_TIME, &utc);
        fprintf(file, KIWI_LOG_START, when, kind);
        vfprintf(file, fmt, ap);
        fputc('\n', file);
    }
    pthread_mutex_unlock(&lock);
}

void log_line(time_t at, const char *kind, const char *fmt, ...) {
    va_list ap; va_start(ap, fmt); add(at, kind, fmt, ap); va_end(ap);
}

void log_tell(const char *fmt, ...) {
    char text[KIWI_TELL_LEN];
    va_list ap; va_start(ap, fmt); vsnprintf(text, sizeof text, fmt, ap); va_end(ap);
    fprintf(stderr, "%s\n", text);
    log_line(0, KIWI_LOG_NOTE, "%s", text);
    log_flush();
}

void log_flush(void) {
    pthread_mutex_lock(&lock);
    const bool bad = file && (fflush(file) != 0 || ferror(file)), first = bad && !failed;
    if (file && !bad) (void)SYNC(file);        /* fails on what is not a disk, such as /dev/stdout */
    if (bad) { failed = true; clearerr(file); }
    pthread_mutex_unlock(&lock);
    if (first) fprintf(stderr, "cannot write the log file, is the disk full?\n");
}
