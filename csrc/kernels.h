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

/* sums of one symbol for the subtraction filter: for each block of 16 samples of
 * y = x c*, {Re, Im} of sum y (twice), of sum y cos, and of sum y sin */
typedef struct { float b[NSPS/SUBD][LANES]; } subsum_t;

typedef struct {
    /* |X(k)|^2, k=1..n, of a 3840-point real FFT from z = its 1920-point complex
     * FFT (even samples real, odd imaginary; z[1920] = z[0]), times scale */
    void (*real_power)(const float *z, float *out, int n, float scale);
    /* bins k0..k1-1 of the 192000-point real FFT from the 96000-point one */
    void (*real_band)(const float *z, float *xr, float *xi, int k0, int k1);
    /* energy of a band and of its change, per 16-bin block */
    void (*band_change)(const float *ar, const float *ai, const float *br, const float *bi, int nblk, double *energy, double *change);
    /* sync8 surface for bins i0..i1-1: best value and lag within +-10 and +-62 */
    void (*sync_bins)(const float *s, int ld, int i0, int i1, float *red, int *jpeak, float *red2, int *jpeak2);
    /* Costas correlation power at sample i0, tones shifted by offset f */
    float (*sync_power)(const float *re, const float *im, int i0, int f);
    /* fills *d; stops after the 21 sync symbols if nsync <= 6 */
    void (*demod)(const float *re, const float *im, int i0, demod_t *d);
    /* amplitudes of the tones 0..7 of all symbols, each divided by the noise: the mean of half the power of the other tones and
     * half of noise. 0 outside the recording */
    void (*tone_amplitudes)(const float *re, const float *im, int i0, float noise, float (*xr)[NTONES], float (*xi)[NTONES]);
    /* belief propagation; 1 = valid codeword found. saves the first nsave LLR sums, and the
     * LLRs of round BP_LEARNT unless learnt is NULL */
    int  (*bp)(const float *llr, const signed char *ap, int nsave, float zsave[][NBIT_PAD], signed char *cw, float *learnt, int *fewest);
    /* order-3 ordered-statistics decoding */
    void (*osd)(const float *llr, const signed char *ap, signed char *cw, int *nhard, float *dmin);
    /* unit phasor of symbol s of a transmission */
    void (*tx_symbol)(double ph0, double w0, int tprev, int tcur, int tnext, float *cr, float *ci);
    void (*sub_sums)(const float *x, const float *cr, const float *ci, const sub_filter *F, subsum_t *o);
    /* filtered amplitude at the SUBBLK+1 block edges of the frame */
    void (*sub_amplitude)(const subsum_t *sums, const sub_filter *F, float *ar, float *ai);
    /* y[0..NSPS) = x - 2 Re(amplitude * phasor), amplitude linear between block edges */
    void (*sub_apply)(const float *x, float *y, const float *cr, const float *ci, const float *ar, const float *ai);
    /* A filter whose output is needed at every 15th sample: x has n blocks of 15 and one sample more, out gets n + 2 complex values.
     * taps: 3 times 15 real parts and a 0, then the imaginary ones, for the latest block first */
    void (*zoom)(const float *x, const float *taps, float *out, int n);
    /* channel tracker, see track_impl.h */
    float (*track_quick)(const demod_t *d);
    void  (*track_prepare)(const demod_t *d, const int *tone, const float *uneven, int hit, track_t *T);
    float (*track)(track_t *T, int first, int last, const int *tone, const float *prior, float *llr);
} ft8_kernels;
extern const ft8_kernels *ft8_kern;
void ft8_kernels_init(void);
#endif
