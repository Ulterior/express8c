/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* kernels.h -- the hot loops, compiled for AVX2 and for the baseline target;
 * ft8_kern points at the set this CPU can run. See kernels_impl.h. */
#ifndef FT8_KERNELS_H
#define FT8_KERNELS_H
#include <stdint.h>
#include "tables.h"

/* demodulated candidate */
typedef struct {
    float llr[NLLR][NBIT_PAD];            /* log-likelihood ratios: 1, 2, 3 symbols, normalised 1 */
    float s2[NSYMBOLS][NTONES];              /* tone powers */
    float xr[NSYMBOLS][NTONES], xi[NSYMBOLS][NTONES];      /* tone amplitudes, Gray order */
    int   nsync;                       /* Costas symbols (of 21) whose strongest tone is right */
} demod_t;

/* the channel tracker at work, see track_impl.h: for each symbol the likelihood of a tone with a gain, divided by the largest one,
 * whose logarithm is in top; its sum over the tones; and the probability of the gain from the symbols before */
typedef struct {
    float like[NSYMBOLS][TRK_LEVELS+1][NTONES][TRK_PHASES], top[2][NSYMBOLS], sum[NSYMBOLS][TRK_LEVELS+1][TRK_PHASES];
    char use[TRK_MODELS];              /* models that are not far less likely than the best */
    float fwd[TRK_MODELS][NSYMBOLS][TRK_LEVELS][TRK_PHASES];
} track_t;

typedef struct {
    /* |X(k)|^2, k=k0..k0+n-1, of a 3840-point real FFT from z = its 1920-point complex
     * FFT (even samples real, odd imaginary; z[1920] = z[0]), times scale */
    void (*real_power)(const float *z, float *out, int k0, int n, float scale);
    /* sync8 surface for bins i0..i1-1 of the packed spectra: best value and lag within +-10 and +-62 */
    void (*sync_bins)(const uint16_t *s, int ld, int i0, int i1, float *red, int *jpeak, float *red2, int *jpeak2);
    /* Costas correlation power at sample i0, tones shifted by offset f */
    float (*sync_power)(const float *re, const float *im, int i0, int f);
    /* fills *d; stops after the 21 sync symbols if nsync <= 6 */
    void (*demod)(const float *re, const float *im, int i0, demod_t *d);
    /* belief propagation; 1 = valid codeword found. saves the first nsave LLR sums, and the
     * LLRs of round BP_LEARNT unless learnt is NULL */
    int  (*bp)(const float *llr, const signed char *ap, int nsave, float zsave[][NBIT_PAD], signed char *cw, float *learnt);
    /* order-3 ordered-statistics decoding */
    void (*osd)(const float *llr, const signed char *ap, signed char *cw, int *nhard, float *dmin);
    /* channel tracker, see track_impl.h */
    float (*track_quick)(const demod_t *d);
    void  (*track_prepare)(const demod_t *d, const int *tone, track_t *T);
    float (*track)(track_t *T, int first, int last, const int *tone, const float *prior, float *llr);
} ft8_kernels;
/* a power as a 16-bit floating-point number and back; the error is at most 1/2048 */
static inline uint16_t ft8_pack(float x) {
    union { float f; uint32_t u; } v = {x};
    if (v.u <= PACK_BASE) return 0;
    uint32_t p = (v.u - PACK_BASE + (1u << (PACK_SHIFT-1))) >> PACK_SHIFT;
    return (uint16_t)(p < PACK_MAX ? p : PACK_MAX);
}
static inline float ft8_unpack(uint16_t p) { union { uint32_t u; float f; } v = {((uint32_t)p << PACK_SHIFT) + PACK_BASE}; return v.f; }
extern const ft8_kernels *ft8_kern;
void ft8_kernels_init(void);
#endif
