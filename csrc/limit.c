/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* limit.c -- makes the recording equally strong in every small piece of time and frequency.
 *
 * A strong burst on top of a signal, such as a carrier or a station that starts late, only covers a few of its symbols, but is most of the sums that
 * the decoder makes. Here each frame of 85 ms is transformed, each bin divided by the amplitude of its surroundings, and the frames are put
 * together again. Then no symbol counts much more than the others, and the sloping edges of a receiver's filter become flat. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "../ft8_constants.h"
#include "fft.h"
#include "state.h"

enum { STEP = LIMIT_NFFT/2, BINS = LIMIT_NFFT/2 + 1, FRAMES = ((NMAX + STEP - 1)/STEP + 2) & ~1, LENGTH = (FRAMES + 1)*STEP };
typedef struct {
    float re[FRAMES][BINS], im[FRAMES][BINS], power[FRAMES][BINS], around[FRAMES][BINS], x[LENGTH], window[LIMIT_NFFT];
} limit_t;

/* sums of power over 2*reach_f+1 bins and 2*reach_t+1 frames, as mean per frame; returns their mean */
static float surroundings(limit_t *L, int reach_f, int reach_t) {
    double sum = 0.0;
    for (int f = 0; f < FRAMES; f++) for (int k = 0; k < BINS; k++) {
        float s = 0.0f;
        for (int q = k > reach_f ? k - reach_f : 0; q <= k + reach_f && q < BINS; q++) s += L->re[f][q]*L->re[f][q] + L->im[f][q]*L->im[f][q];
        L->power[f][k] = s;
    }
    for (int f = 0; f < FRAMES; f++) {
        const int a = f > reach_t ? f - reach_t : 0, b = f + reach_t < FRAMES ? f + reach_t : FRAMES - 1; float *d = L->around[f];
        memset(d, 0, sizeof L->around[f]);
        for (int q = a; q <= b; q++) for (int k = 0; k < BINS; k++) d[k] += L->power[q][k];
        for (int k = 0; k < BINS; k++) { d[k] /= b - a + 1; sum += d[k]; }
    }
    return (float)(sum/((double)FRAMES*BINS));
}

/* from dd to calm. way: 1 or 2, the size of the pieces */
void limit_bursts(ft8_state *S, int way) {
    static const int reach_f[EVEN_STAGES] = LIMIT_REACH_BINS, reach_t[EVEN_STAGES] = LIMIT_REACH_FRAMES;
    limit_t *L = malloc(sizeof *L);
    if (!L) abort();
    ALIGNED_FFT(a, 2*LIMIT_NFFT); ALIGNED_FFT(b, 2*LIMIT_NFFT);
    memset(L->x, 0, sizeof L->x);
    memcpy(L->x + STEP, S->dd, sizeof(float)*NMAX);
    for (int i = 0; i < LIMIT_NFFT; i++) L->window[i] = sinf((float)PI*(i + 0.5f)/LIMIT_NFFT);
    for (int f = 0; f < FRAMES; f += 2) {                      /* two real frames in one complex transform */
        const float *x = L->x + f*STEP;
        for (int i = 0; i < LIMIT_NFFT; i++) { a[2*i] = x[i]*L->window[i]; a[2*i+1] = x[STEP+i]*L->window[i]; }
        ft8_fft(FFT_LIMIT, a, b);
        for (int k = 0; k < BINS; k++) {
            const float *p = b + 2*k, *q = b + 2*((LIMIT_NFFT - k) % LIMIT_NFFT);
            L->re[f][k]   = 0.5f*(p[0] + q[0]); L->im[f][k]   = 0.5f*(p[1] - q[1]);
            L->re[f+1][k] = 0.5f*(p[1] + q[1]); L->im[f+1][k] = 0.5f*(q[0] - p[0]);
        }
    }
    const float mean = surroundings(L, reach_f[way-1], reach_t[way-1]), least = mean*LIMIT_LEAST + LIMIT_TINY;
    for (int f = 0; f < FRAMES; f++) for (int k = 0; k < BINS; k++) {
        const float gain = sqrtf(mean/(L->around[f][k] + least));
        L->re[f][k] *= gain; L->im[f][k] *= gain;
    }
    memset(L->x, 0, sizeof L->x);
    for (int f = 0; f < FRAMES; f += 2) {
        for (int k = 0; k < LIMIT_NFFT; k++) {
            const int m = k < BINS ? k : LIMIT_NFFT - k; const float s = k < BINS ? 1.0f : -1.0f;
            b[2*k] = L->re[f][m] - s*L->im[f+1][m]; b[2*k+1] = s*L->im[f][m] + L->re[f+1][m];
        }
        ft8_fft(FFT_LIMIT_INV, b, a);
        float *y = L->x + f*STEP;
        for (int i = 0; i < LIMIT_NFFT; i++) { const float w = L->window[i]/LIMIT_NFFT; y[i] += a[2*i]*w; y[STEP+i] += a[2*i+1]*w; }
    }
    memcpy(S->calm, L->x + STEP, sizeof(float)*NMAX);
    free(L);
}
