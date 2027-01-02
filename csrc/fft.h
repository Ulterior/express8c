/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* fft.h -- the decoder's FFTs (single-precision FFTW, plans made once). */
#ifndef FT8_FFT_H
#define FT8_FFT_H
#include <stddef.h>
#include <stdint.h>
#include "../ft8_constants.h"
/* All transforms are complex and out of place; buffers come from ft8_alloc. */
enum { FFT_SPECTRUM, FFT_RECORDING, FFT_CANDIDATE_INV, FFT_TRIAL, FFT_ZOOM, FFT_LIMIT, FFT_LIMIT_INV, FFT_COUNT };
void ft8_fft_init(void);
void ft8_fft(int which, const float *in, float *out);
void *ft8_alloc(size_t bytes);         /* aligned for FFTW; NULL never returned */
void ft8_free(void *p);
/* a local buffer of n floats, aligned by hand (gcc for Windows does not align
 * the stack beyond 16 bytes) */
#define ALIGNED_FFT(name, n) \
    char name##_raw[sizeof(float)*(n) + MEM_ALIGN]; \
    float *name = (float *)(((uintptr_t)name##_raw + MEM_ALIGN-1) & ~(uintptr_t)(MEM_ALIGN-1))
/* |X(k)|^2, k=1..n, of 3840 real samples x. z: scratch, 2*1921 floats. */
void ft8_power_spectrum(const float *x, float *z, float *out, int n, float scale);
#endif
