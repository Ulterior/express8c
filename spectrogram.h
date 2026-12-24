/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* spectrogram.h — PNG waterfall of the analysed WAV (driver-level diagnostic). */
#ifndef EXPRESS8C_SPECTROGRAM_H
#define EXPRESS8C_SPECTROGRAM_H

#include <stdint.h>
#include "ft8_constants.h"

/* One decoded signal, for the overlay: freq in Hz, dt in seconds from the start
 * of the buffer (i.e. the decoder's dr/xdt plus the 0.5 s nominal lead), and the
 * decoded text, blank/NUL padded. */
typedef struct { float freq; float dt; char text[SPEC_LABEL_CHARS]; } specMark;

/* Writes a palette PNG waterfall (frequency across, time down).
 * marks/nmarks may be NULL/0. Returns 0 on success. */
int write_spectrogram_png(const char *path, const int16_t *samples, int nsamples,
                          const specMark *marks, int nmarks);

/* Compute the palette-indexed raster without writing anything. For a
 * program that draws the picture itself; pass
 * marks=NULL/nmarks=0 for the clean waterfall + sync curve + ruler.
 * *out_px is heap-allocated and owned by the caller. Geometry is reported so a
 * JS renderer can place overlays with the same b0/s0 the raster was built with.
 * Returns 0 on success. */
int spectrogram_render(const int16_t *samples, int nsamples,
                       const specMark *marks, int nmarks,
                       unsigned char **out_px, int *out_w, int *out_h,
                       int *out_ruler_y, float *out_bin_hz, float *out_row_sec,
                       int *out_first_bin, int *out_first_sample);

/* The RGB palette the raster indexes into. */
void spectrogram_palette(unsigned char pal[PALETTE_SIZE][RGB]);

#endif
