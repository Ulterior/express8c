/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* ft8_sync_capture.h — hand sync8's candidate-selection curve to the caller.
 *
 * sync8's red[] is the normalised sync power per frequency bin, and a candidate
 * is taken wherever red[n] >= syncmin. Plotting it under the spectrogram shows
 * exactly why each signal was or was not picked up, and how close the
 * near-misses came.
 *
 * This exists as its own two files rather than as part of a larger diagnostics
 * module so that csrc/ gains no dependency it would not otherwise have: sync8.c
 * includes this header and nothing else changes. Capture is OFF unless the
 * driver asks for it, so a normal decode pays one predictable branch per call.
 *
 * Only the FIRST sync8 call of a decode is kept. sync8 runs about five times per
 * decode (once per pass, plus the early-decode passes) and the first is the
 * full-band view before any subtraction -- which is what the waterfall shows.
 */
#ifndef FT8_SYNC_CAPTURE_H
#define FT8_SYNC_CAPTURE_H

/* Enable or disable capture, and discard anything previously captured.
 * Called by the driver before decoding. */
void ft8_sync_capture_enable(int on);

/* Called from sync8 once the curve is complete. No-op unless enabled. */
void ft8_sync_publish(const float *red, int nbin, int ia, int ib,
                      float df, float syncmin, int nzhsym);

/* Retrieve the captured curve. Returns the bin count, or 0 if nothing was
 * captured. The pointer stays valid until the next enable() or publish(). */
/* Which nzhsym stage the captured curve came from (41/47/50), or -1. */
int  ft8_sync_stage(void);

int  ft8_sync_get(const float **red, int *ia, int *ib, float *df, float *syncmin);

#endif
