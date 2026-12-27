/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* kiwi.h -- a KiwiSDR receiver on the internet as the source of 15 s slots for the decoder.
 *
 * One receiver at a time. All calls are for one thread, and the slot function is called on it too: it should
 * only copy the samples, because decoding there would hold up the audio. */
#ifndef KIWI_H
#define KIWI_H
#include <stddef.h>
#include <stdint.h>
#include "../../ft8_constants.h"

typedef struct {
    char address[KIWI_URL_LEN];        /* http://host[:port]/ or host[:port]; empty: only the list */
    double freq_khz;                   /* dial frequency, USB */
    int centre_hz, width_hz;           /* passband above the dial frequency */
    char user[KIWI_NAME_LEN];          /* shown in the receiver's list of users */
    char password[KIWI_NAME_LEN];      /* only sent to the receiver at address */
} kiwi_config;

typedef struct {
    int64_t utc;                       /* start of the slot, seconds since 1970 */
    double coverage;                   /* part of the slot that has audio */
    double level_dbm;                  /* mean S-meter reading */
    double delay_s;                    /* of the audio, already corrected in this slot */
    char receiver[KIWI_LABEL_LEN];
} kiwi_slot;

typedef void (*kiwi_slot_fn)(const int16_t samples[NMAX], const kiwi_slot *slot);

/* Receivers to go to when one fails, or when there is no address. Number of receivers, or -1. */
int  kiwi_load_list(const char *path);
/* Check the settings and start; 0, or -1 with the reason on stderr. */
int  kiwi_start(const kiwi_config *cfg, kiwi_slot_fn fn);
/* Do the work of the next KIWI_STEP_MS; to be called all the time. 0, or -1 if there is nothing left to try. */
int  kiwi_step(void);
/* Go on to another receiver of the list now. */
void kiwi_next(void);
/* This receiver brought no message in so many slots: the same, if it is still the one in use and there is a list. */
void kiwi_leave(const char *receiver, int slots);
/* The audio of this receiver arrives so late. Corrects the slot being received, too. */
void kiwi_set_delay(const char *receiver, double delay_s);
void kiwi_stop(void);
#endif
