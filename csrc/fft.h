/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* fft.h -- the decoder's FFTs (PFFFT, single precision, tables made once), and its memory. */
#ifndef FT8_FFT_H
#define FT8_FFT_H
#include <stddef.h>
#include <stdint.h>
#include "../ft8_constants.h"

/* Short transforms, complex and in place: x and work have 2n floats. */
enum { FFT_SPECTRUM, FFT_CANDIDATE, FFT_SHORT_COUNT };
void ft8_fft(int which, float *x, float *work);         /* forward */
void ft8_fft_inv(int which, float *x, float *work);

/* Long forward transforms, made of cols * rows short ones, so that most of the work is done in a small buffer: the chips
 * this is for have little fast memory. x has n floats, zeros follow; z has 2*cols*rows and may be x. The result is not in
 * order: bin k is at ft8_fft_bin(which, z, k). Runs on all threads. */
enum { FFT_RECORDING, FFT_TRIAL, FFT_TRIAL_FIX, FFT_LONG_COUNT };
extern const struct ft8_long_size { int cols, rows; } ft8_long[FFT_LONG_COUNT];
void ft8_fft_long(int which, const float *x, int n, float *z);
static inline const float *ft8_fft_bin(int which, const float *z, int k) {
    const struct ft8_long_size *L = &ft8_long[which];
    return z + 2*((k % L->cols)*L->rows + k / L->cols);
}

void ft8_fft_init(void);
void *ft8_alloc(size_t bytes);         /* aligned; NULL never returned */
void ft8_free(void *p);
/* a local buffer of n floats, aligned by hand (gcc for Windows does not align
 * the stack beyond 16 bytes) */
#define ALIGNED_FFT(name, n) \
    char name##_raw[sizeof(float)*(n) + MEM_ALIGN]; \
    float *name = (float *)(((uintptr_t)name##_raw + MEM_ALIGN-1) & ~(uintptr_t)(MEM_ALIGN-1))
/* |X(k)|^2, k=k0..k0+n-1, k0 at least 1, of 3840 real samples x. x has room for 3842 floats and is
 * overwritten; work: 3840 floats. */
void ft8_power_spectrum(float *x, float *work, float *out, int k0, int n, float scale);
#endif
