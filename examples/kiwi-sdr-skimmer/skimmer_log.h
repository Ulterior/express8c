/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* skimmer_log.h -- what the program tells on stderr, and the log file of --output, which gets that and more.
 *
 * Every line of the file is: date and time (UTC), kind, text. All functions can be called from any thread; without an
 * open file only log_tell() does something. */
#ifndef SKIMMER_LOG_H
#define SKIMMER_LOG_H
#include <time.h>

/* Appends to the file. 0, or -1 if it cannot be opened. */
int  log_open(const char *path);
void log_close(void);
/* A line on stderr, and with the time of now in the file. */
void log_tell(const char *fmt, ...);
/* A line only for the file; at 0 stands for now. */
void log_line(time_t at, const char *kind, const char *fmt, ...);
/* Make sure that what is written survives a power cut. */
void log_flush(void);
/* gmtime that works in several threads */
struct tm utc_time(time_t t);
#endif
