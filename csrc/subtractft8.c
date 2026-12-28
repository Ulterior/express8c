/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* subtractft8.c -- remove a decoded signal from the audio.
 *
 * The message gives the transmitted waveform, so the signal is c(t) a(t), with
 * c the known unit phasor and a the unknown amplitude and phase, which only
 * change slowly. a is estimated by low-pass filtering x(t) c*(t) with a 4001-tap
 * cos^2 window, and 2 Re(a c) is subtracted.
 *
 * The filter passes a few Hz, so computing its output at every sample, with two
 * 180,000-point FFTs, is wasted: every 16th sample (750 Hz) with straight lines
 * between describes it to better than -80 dB. The output at those points is
 * exact. With cos^2(pi j/N) = 1/2 + 1/2 cos(2 pi j/N) it is a combination of three
 * window sums (of y, y cos and y sin, y = x c*), and the window begins and ends
 * at multiples of 16, so each comes from per-block sums as a difference of two
 * running totals.
 *
 * The last stage of --extra-deep uses a longer window (S->filter). It follows a changing amplitude less well, but leaves alone
 * what a second station only a few Hz away adds to it. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include "../ft8_constants.h"
#include "state.h"
#include "fft.h"
#include "pool.h"
extern void peakup(float *ym, float *y0, float *yp, float *dx);

enum { NTASK = (NSYMBOLS + SYMBOL_TASK - 1)/SYMBOL_TASK };
typedef struct {
    ft8_state *S; const int *itone; double phase[NSYMBOLS], w0;
    int start;                         /* index in dd of the first sample of the frame */
    subsum_t *sums; float *ar, *ai; const sub_filter *filter;
} sub_t;

/* symbol s of the frame in dd, zeros where it runs off the recording */
static const float *frame_in(const sub_t *J, int s, float *tmp) {
    int j = J->start + s*NSPS;
    if (j >= 0 && j + NSPS <= NMAX) return J->S->dd + j;
    for (int i = 0; i < NSPS; i++) tmp[i] = j + i >= 0 && j + i < NMAX ? J->S->dd[j+i] : 0.0f;
    return tmp;
}
static void phasor(const sub_t *J, int s) {
    float *cr = J->S->cr + s*NSPS, *ci = J->S->ci + s*NSPS;
    ft8_kern->tx_symbol(J->phase[s], J->w0, J->itone[s ? s-1 : 0], J->itone[s], J->itone[s < NSYMBOLS-1 ? s+1 : NSYMBOLS-1], cr, ci);
    if (s == 0)    for (int i = 0; i < NSPS/RAMP_FRACTION; i++) { cr[i] *= ft8_tab.ramp[i]; ci[i] *= ft8_tab.ramp[i]; }
    if (s == NSYMBOLS-1) for (int i = 0; i < NSPS/RAMP_FRACTION; i++) {
        float r = 1.0f - ft8_tab.ramp[i]; cr[NSPS-NSPS/RAMP_FRACTION+i] *= r; ci[NSPS-NSPS/RAMP_FRACTION+i] *= r; }
}
static void sum_symbol(const sub_t *J, int s) {
    float tmp[NSPS];
    ft8_kern->sub_sums(frame_in(J, s, tmp), J->S->cr + s*NSPS, J->S->ci + s*NSPS, J->filter, &J->sums[s]);
}
static void sums_task(void *arg, int t)  { sub_t *J = arg; for (int s = t*SYMBOL_TASK; s < (t+1)*SYMBOL_TASK && s < NSYMBOLS; s++) { phasor(J, s); sum_symbol(J, s); } }
static void phase_task(void *arg, int t) { sub_t *J = arg; for (int s = t*SYMBOL_TASK; s < (t+1)*SYMBOL_TASK && s < NSYMBOLS; s++) phasor(J, s); }
static void resum_task(void *arg, int t) { sub_t *J = arg; for (int s = t*SYMBOL_TASK; s < (t+1)*SYMBOL_TASK && s < NSYMBOLS; s++) sum_symbol(J, s); }
static void apply_task(void *arg, int t) {
    sub_t *J = arg; enum { NB = NSPS/SUBD };
    for (int s = t*SYMBOL_TASK; s < (t+1)*SYMBOL_TASK && s < NSYMBOLS; s++) {
        float tmp[NSPS]; int j = J->start + s*NSPS; float *dd = J->S->dd;
        const float *x = frame_in(J, s, tmp);
        ft8_kern->sub_apply(x, x == tmp ? tmp : dd + j, J->S->cr + s*NSPS, J->S->ci + s*NSPS, J->ar + s*NB, J->ai + s*NB);
        if (x == tmp) for (int i = 0; i < NSPS; i++) if (j + i >= 0 && j + i < NMAX) dd[j+i] = tmp[i];
    }
}

/* The filter that cuts out the band around a bin of the 180,000-point spectrum. It is 0 in the middle of each band that lands on the wanted
 * one when only every 15th sample is kept, and below 1e-4 in all of them. What it does to the wanted band is known and undone. */
static double zoom_shape[ZOOM_ORDER*ZOOM];                     /* its taps, for a band around 0 Hz */
static float zoom_undo[ZOOM_GAINS];                            /* for the power, by the distance from the middle */
static pthread_once_t zoom_once = PTHREAD_ONCE_INIT;
static void zoom_init(void) {
    zoom_shape[0] = 1.0;
    for (int n = 0; n < ZOOM_ORDER; n++)
        for (int i = ZOOM_ORDER*ZOOM - 1; i >= 0; i--)
            for (int k = 1; k < ZOOM && k <= i; k++) zoom_shape[i] += zoom_shape[i-k];
    for (int k = 0; k < ZOOM_GAINS; k++) {
        double a = TWO_PI/2.0*k/NMAX, g = k ? sin(a)/sin(ZOOM*a) : 1.0/ZOOM;
        zoom_undo[k] = (float)pow(g, 2*ZOOM_ORDER);
    }
}
/* the power of x between two bins, both included. y: ZOOM_NFFT complex values, silent after the signal; z: as many, scratch */
static float band_power(const float *x, float *y, float *z, int from, int to) {
    const int middle = (from + to)/2; float taps[2*ZOOM_ORDER*ZOOM_ROW] = {0}; double sum = 0.0;
    pthread_once(&zoom_once, zoom_init);
    for (int k = 0; k < ZOOM_ORDER; k++) for (int i = 0; i < ZOOM; i++) {   /* the latest sample has the first tap */
        const int n = k*ZOOM + ZOOM-1 - i; const double a = TWO_PI*((long)middle*n % NMAX)/NMAX;
        taps[k*ZOOM_ROW + i] = (float)(zoom_shape[n]*cos(a)); taps[(ZOOM_ORDER + k)*ZOOM_ROW + i] = (float)(zoom_shape[n]*sin(a));
    }
    ft8_kern->zoom(x, taps, y, ZOOM_BLK);
    ft8_fft(FFT_ZOOM, y, z);
    for (int i = from; i <= to; i++) {
        const float *a = z + 2*(i % ZOOM_NFFT);
        sum += (double)((a[0]*a[0] + a[1]*a[1])*zoom_undo[abs(i - middle)]);
    }
    return (float)sum;
}

/* Time refinement: subtract at -90, 0 and +90 samples and compare the power left.
 *
 * With refine_fix that is the power of the whole frame in the signal's band, as in
 * WSJT-X, but see band_power. By default it is what the original express8 measured: a 90,000-point FFT
 * with the bin spacing of a 180,000-point one, which covers the first 7.5 s at
 * twice the signal's frequency, and raw samples for bins past the end of the FFT.
 * The reference decodes depend on that (see OPTIMIZATIONS.md). */
typedef struct { const sub_t *J; float f0; int start[TRIALS]; float power[TRIALS]; } trial_t;
static void trial_task(void *arg, int t) {
    trial_t *R = arg; sub_t J = *R->J;
    enum { NB = NSPS/SUBD };
    const int M2 = J.S->refine_fix ? ZOOM_NFFT : TRIAL_NFFT;
    char *mem = (char *)J.S->trial[t];
    float *x = (float *)mem, *z = x + TRIAL_LEN + TRIAL_PAD_IN;
    J.ar = z + 2*M2 + TRIAL_PAD_FFT; J.ai = J.ar + SUBBLK + LANES; J.sums = (subsum_t *)(J.ai + SUBBLK + LANES);
    J.start = R->start[t]; J.filter = &ft8_tab.filter[FILTER_NORMAL];
    for (int s = 0; s < NSYMBOLS; s++) sum_symbol(&J, s);
    ft8_kern->sub_amplitude(J.sums, J.filter, J.ar, J.ai);
    for (int s = 0; s < NSYMBOLS; s++) {
        float tmp[NSPS]; int j = J.start + s*NSPS; const float *in = frame_in(&J, s, tmp);
        ft8_kern->sub_apply(in, x + s*NSPS, J.S->cr + s*NSPS, J.S->ci + s*NSPS, J.ar + s*NB, J.ai + s*NB);
        if (in == tmp) for (int i = 0; i < NSPS; i++) if (j + i < 0 || j + i >= NMAX) x[s*NSPS+i] = 0.0f;
    }
    const float df = (float)FT8_FS/NMAX;
    int ia = (int)((R->f0 - BAND_BELOW*FT8_BAUD)/df), ib = (int)((R->f0 + BAND_ABOVE*FT8_BAUD)/df);
    double sum = 0.0;
    if (J.S->refine_fix) { R->power[t] = band_power(x, x + NWAVE, z, ia, ib); return; }
    ft8_fft(FFT_TRIAL, x, z);
    for (int i = ia; i <= ib; i++) {
        double re, im;
        if (i > M2) { re = x[2*i]; im = x[2*i+1]; }
        else {
            const float *a = z + 2*(i % M2), *b = z + 2*((M2 - i) % M2);
            double th = TWO_PI*i/(2.0*M2), wr = cos(th), wi = -sin(th);
            double dr = a[1] + b[1], di = b[0] - a[0];
            re = 0.5*(a[0] + b[0] + wr*dr - wi*di); im = 0.5*(a[1] - b[1] + wr*di + wi*dr);
        }
        sum += re*re + im*im;
    }
    R->power[t] = (float)sum;
}

/* refine: find the exact start first. start: where to keep it, as index in dd, or NULL; if it is known already, use it */
void subtractft8(ft8_state *S, const int *itone, float f0, float dt, int refine, int *start) {
    const ft8_tables *T = &ft8_tab;
    sub_t J; J.S = S; J.itone = itone; J.w0 = TWO_PI*f0/FT8_FS;
    J.sums = S->sums; J.ar = S->ar; J.ai = S->ai; J.filter = S->filter;
    double ph = 0.0;
    for (int s = 0; s < NSYMBOLS; s++) {                             /* phase at the start of each symbol */
        J.phase[s] = ph;
        ph += J.w0*NSPS + itone[s ? s-1 : 0]*T->ph_cum[2][NSPS/PHB] + itone[s]*T->ph_cum[1][NSPS/PHB]
              + itone[s < NSYMBOLS-1 ? s+1 : NSYMBOLS-1]*T->ph_cum[0][NSPS/PHB];
        ph = fmod(ph, TWO_PI);
    }
    #define START(idt) ((int)(dt*(float)FT8_FS + 1.0f + (float)(idt)) - 1)
    const int known = start && *start != NO_START;
    if (!refine || known) { J.start = known ? *start : START(0); ft8_parallel(sums_task, &J, NTASK); }
    else {
        trial_t R = {&J, f0, {START(-TRIAL_STEP), START(0), START(TRIAL_STEP)}, {0,0,0}};
        for (int i = 0; i < TRIALS; i++) {
            if (S->trial[i] && S->trial_fix != S->refine_fix) { ft8_free(S->trial[i]); S->trial[i] = NULL; }
            if (S->trial[i]) continue;
            S->trial[i] = ft8_alloc(sizeof(float)*(TRIAL_LEN + TRIAL_PAD_IN + 2*(S->refine_fix ? ZOOM_NFFT : TRIAL_NFFT) + TRIAL_PAD_FFT + 2*(SUBBLK + LANES)) + sizeof(subsum_t)*NSYMBOLS);
            memset((float *)S->trial[i] + NWAVE, 0, sizeof(float)*(TRIAL_LEN - NWAVE));   /* silence after the signal */
        }
        S->trial_fix = S->refine_fix;
        ft8_parallel(phase_task, &J, NTASK);
        ft8_parallel(trial_task, &R, TRIALS);
        float dx; peakup(&R.power[0], &R.power[1], &R.power[2], &dx);
        if (!(fabsf(dx) <= 1.0f)) return;
        J.start = START(dx >= 0.0f ? (int)floorf((float)TRIAL_STEP*dx + 0.5f) : (int)ceilf((float)TRIAL_STEP*dx - 0.5f));
        if (start) *start = J.start;
        ft8_parallel(resum_task, &J, NTASK);
    }
    ft8_kern->sub_amplitude(J.sums, J.filter, J.ar, J.ai);
    ft8_parallel(apply_task, &J, NTASK);
}
