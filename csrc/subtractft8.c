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
 * The second stage of --extra-deep uses a longer window (S->filter). It follows a changing amplitude less well, but leaves alone
 * what a second station only a few Hz away adds to it.
 *
 * subtract_together, for the last stage of --extra-deep, does better: it finds the amplitudes of stations that overlap together. */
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

static void set_signal(sub_t *J, ft8_state *S, const int *itone, float f0) {
    const ft8_tables *T = &ft8_tab; double ph = 0.0;
    J->S = S; J->itone = itone; J->w0 = TWO_PI*f0/FT8_FS;
    for (int s = 0; s < NSYMBOLS; s++) {                             /* phase at the start of each symbol */
        J->phase[s] = ph;
        ph += J->w0*NSPS + itone[s ? s-1 : 0]*T->ph_cum[2][NSPS/PHB] + itone[s]*T->ph_cum[1][NSPS/PHB]
              + itone[s < NSYMBOLS-1 ? s+1 : NSYMBOLS-1]*T->ph_cum[0][NSPS/PHB];
        ph = fmod(ph, TWO_PI);
    }
}
/* symbol s of the frame in dd, zeros where it runs off the recording */
static const float *frame_in(const sub_t *J, int s, float *tmp) {
    int j = J->start + s*NSPS;
    if (j >= 0 && j + NSPS <= NMAX) return J->S->dd + j;
    for (int i = 0; i < NSPS; i++) tmp[i] = j + i >= 0 && j + i < NMAX ? J->S->dd[j+i] : 0.0f;
    return tmp;
}
static void phasor_to(const sub_t *J, int s, float *cr, float *ci) {
    ft8_kern->tx_symbol(J->phase[s], J->w0, J->itone[s ? s-1 : 0], J->itone[s], J->itone[s < NSYMBOLS-1 ? s+1 : NSYMBOLS-1], cr, ci);
    if (s == 0)    for (int i = 0; i < NSPS/RAMP_FRACTION; i++) { cr[i] *= ft8_tab.ramp[i]; ci[i] *= ft8_tab.ramp[i]; }
    if (s == NSYMBOLS-1) for (int i = 0; i < NSPS/RAMP_FRACTION; i++) {
        float r = 1.0f - ft8_tab.ramp[i]; cr[NSPS-NSPS/RAMP_FRACTION+i] *= r; ci[NSPS-NSPS/RAMP_FRACTION+i] *= r; }
}
static void phasor(const sub_t *J, int s) { phasor_to(J, s, J->S->cr + s*NSPS, J->S->ci + s*NSPS); }
static void sum_symbol(const sub_t *J, int s) {
    float tmp[NSPS];
    ft8_kern->sub_sums(frame_in(J, s, tmp), J->S->cr + s*NSPS, J->S->ci + s*NSPS, J->filter, &J->sums[s]);
}
static void sums_task(void *arg, int t)  { sub_t *J = arg; for (int s = t*SYMBOL_TASK; s < (t+1)*SYMBOL_TASK && s < NSYMBOLS; s++) { phasor(J, s); sum_symbol(J, s); } }
static void phase_task(void *arg, int t) { sub_t *J = arg; for (int s = t*SYMBOL_TASK; s < (t+1)*SYMBOL_TASK && s < NSYMBOLS; s++) phasor(J, s); }
static void resum_task(void *arg, int t) { sub_t *J = arg; for (int s = t*SYMBOL_TASK; s < (t+1)*SYMBOL_TASK && s < NSYMBOLS; s++) sum_symbol(J, s); }
static void apply_symbols(sub_t *J, int t, int with_phasor) {
    enum { NB = NSPS/SUBD };
    for (int s = t*SYMBOL_TASK; s < (t+1)*SYMBOL_TASK && s < NSYMBOLS; s++) {
        if (with_phasor) phasor(J, s);
        float tmp[NSPS]; int j = J->start + s*NSPS; float *dd = J->S->dd;
        const float *x = frame_in(J, s, tmp);
        ft8_kern->sub_apply(x, x == tmp ? tmp : dd + j, J->S->cr + s*NSPS, J->S->ci + s*NSPS, J->ar + s*NB, J->ai + s*NB);
        if (x == tmp) for (int i = 0; i < NSPS; i++) if (j + i >= 0 && j + i < NMAX) dd[j+i] = tmp[i];
    }
}

static void apply_task(void *arg, int t) { apply_symbols(arg, t, 0); }
static void phase_apply_task(void *arg, int t) { apply_symbols(arg, t, 1); }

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
    sub_t J; set_signal(&J, S, itone, f0);
    J.sums = S->sums; J.ar = S->ar; J.ai = S->ai; J.filter = S->filter;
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

/* All signals at once. With F the low-pass filter, F(x c_k*) is the amplitude a_k of signal k, but where signal l overlaps
 * it that also has the share a_l F(c_l c_k*) of the other one, which is known but for a_l:
 *
 *     F(x c_k*) = a_k + sum over l of a_l G_kl,     G_kl = F(c_l c_k*)
 *
 * At every point of time these are as many equations as unknown amplitudes. They are solved in rounds: each amplitude
 * from the newest values of the others (Gauss-Seidel). G is smooth and the phases of the signals differ slowly, so for G one
 * sample in SUBD of c is enough, and one point in TOGETHER_STEP samples. */
typedef struct {
    int start, overlaps, first, last;              /* index in dd of the first sample; its entries in group_t.with */
    sub_t signal;
    float *ar, *ai;                                /* amplitude at its own block edges, as in subtractft8 */
    float *cr, *ci;                                /* if it overlaps another one: one sample of c for each SUBD of dd, ... */
    float *share;                                  /*   ... 1/F(|c|^2) at the points, 0 where the signal is not, ... */
    float *mr, *mi, *zr, *zi;                      /*   ... F(x c*), and the amplitude */
} station_t;
typedef struct { int k, l; float *gr, *gi; } pair_t;
typedef struct { int other, pair, turned; } with_t;
typedef struct { ft8_state *S; station_t *station; pair_t *pair; with_t *with; const int *member; int members; } group_t;

/* F(y) at the points from its samples in the middle of the blocks from .. to-1 of dd; g: how much of the window they fill */
static void window_sums(const float *yr, const float *yi, int from, int to, float *outr, float *outi) {
    const sub_filter *F = &ft8_tab.filter[FILTER_NORMAL]; const int N = F->blocks, H = N/2, all = NMAX/SUBD;
    const double hc = cos(TWO_PI/2.0/N), hs = sin(TWO_PI/2.0/N);      /* from the edge of a block to its middle */
    double w[6] = {0}; int lo = 0, hi = 0;                    /* sums of y, y cos, y sin over blocks lo .. hi-1 */
    #define ADD(b, sign) do { \
        const double c = F->rot_c[(b) % N], s = F->rot_s[(b) % N], r = (sign)*(double)yr[b], q = (sign)*(double)yi[b]; \
        w[0] += r; w[1] += q; w[2] += r*c; w[3] += q*c; w[4] += r*s; w[5] += q*s; } while (0)
    for (int p = 0; p < TOGETHER_POINTS; p++) {
        const int at = p*TOGETHER_RATIO;
        int a = at - H, b = at + H;
        if (b > to) b = to;
        if (b > all) b = all;
        if (a < from) a = from;
        if (hi < from) lo = hi = from;
        for (; hi < b; hi++) ADD(hi, 1.0);
        for (; lo < a && lo < hi; lo++) ADD(lo, -1.0);
        if (lo >= hi) memset(w, 0, sizeof w);
        const double c0 = F->rot_c[at % N], s0 = F->rot_s[at % N], c = c0*hc + s0*hs, s = s0*hc - c0*hs;
        outr[p] = (float)((w[0] + w[2]*c + w[4]*s)/N); outi[p] = (float)((w[1] + w[3]*c + w[5]*s)/N);
    }
    #undef ADD
}
static void blocks_of(const station_t *K, int *from, int *to) {       /* the blocks of dd whose middle is in the frame */
    int a = K->start - SUBD/2, b = K->start + NWAVE - SUBD/2;
    a = a <= 0 ? 0 : (a + SUBD-1)/SUBD; b = b <= 0 ? 0 : (b + SUBD-1)/SUBD;
    *from = a; *to = b > NMAX/SUBD ? NMAX/SUBD : b;
}
static void measure_task(void *arg, int t) {
    group_t *G = arg; station_t *K = &G->station[t]; if (K->start == NO_START) return;
    float cr[NSPS], ci[NSPS], tmp[NSPS]; const int middle = SUBD/2;
    sub_t *J = &K->signal; subsum_t *sums = ft8_alloc(sizeof(subsum_t)*NSYMBOLS);
    J->start = K->start; J->filter = &ft8_tab.filter[FILTER_NORMAL]; J->ar = K->ar; J->ai = K->ai;
    for (int s = 0; s < NSYMBOLS; s++) {
        phasor_to(J, s, cr, ci);
        ft8_kern->sub_sums(frame_in(J, s, tmp), cr, ci, J->filter, &sums[s]);
        if (!K->overlaps) continue;
        const int at = K->start + s*NSPS;                      /* the samples of dd that are the middle of a block */
        for (int i = ((middle - at) % SUBD + SUBD) % SUBD; i < NSPS; i += SUBD)
            if (at + i >= 0 && at + i < NMAX) { K->cr[(at+i)/SUBD] = cr[i]; K->ci[(at+i)/SUBD] = ci[i]; }
    }
    ft8_kern->sub_amplitude(sums, J->filter, K->ar, K->ai);
    ft8_free(sums);
    if (!K->overlaps) return;
    float *y = ft8_alloc(sizeof(float)*2*(NMAX/SUBD)), *none = y + NMAX/SUBD, filled[TOGETHER_POINTS], nothing[TOGETHER_POINTS];
    int from, to; blocks_of(K, &from, &to);
    memset(none, 0, sizeof(float)*(NMAX/SUBD));
    for (int b = from; b < to; b++) y[b] = K->cr[b]*K->cr[b] + K->ci[b]*K->ci[b];
    window_sums(y, none, from, to, filled, nothing);
    ft8_free(y);
    for (int p = 0; p < TOGETHER_POINTS; p++) {
        const float u = (float)(p*TOGETHER_STEP - K->start)/SUBD; const int q = (int)floorf(u); const float v = u - (float)q;
        const int in = q >= 0 && q < SUBBLK && filled[p] > (float)TOGETHER_LEAST;
        K->share[p] = in ? 1.0f/filled[p] : 0.0f;
        K->mr[p] = in ? K->ar[q] + v*(K->ar[q+1] - K->ar[q]) : 0.0f; K->mi[p] = in ? K->ai[q] + v*(K->ai[q+1] - K->ai[q]) : 0.0f;
        K->zr[p] = K->zi[p] = 0.0f;
    }
}
static void pair_task(void *arg, int t) {
    const group_t *G = arg; const pair_t *P = &G->pair[t]; const station_t *K = &G->station[P->k], *L = &G->station[P->l];
    int from, to, from2, to2; blocks_of(K, &from, &to); blocks_of(L, &from2, &to2);
    if (from2 > from) from = from2;
    if (to2 < to) to = to2;
    if (to < from) to = from;
    float *yr = ft8_alloc(sizeof(float)*2*(NMAX/SUBD)), *yi = yr + NMAX/SUBD;
    for (int b = from; b < to; b++) { yr[b] = L->cr[b]*K->cr[b] + L->ci[b]*K->ci[b]; yi[b] = L->ci[b]*K->cr[b] - L->cr[b]*K->ci[b]; }
    window_sums(yr, yi, from, to, P->gr, P->gi);
    ft8_free(yr);
}
static void solve_task(void *arg, int t) {
    const group_t *G = arg; const int from = t*TOGETHER_TASK, n = from + TOGETHER_TASK > TOGETHER_POINTS ? TOGETHER_POINTS - from : TOGETHER_TASK;
    for (int round = 0; round < TOGETHER_ROUNDS; round++) for (int m = 0; m < G->members; m++) {
        const station_t *K = &G->station[G->member[m]]; float r[TOGETHER_TASK] = {0}, i[TOGETHER_TASK] = {0};
        for (int w = K->first; w < K->last; w++) {
            const with_t *W = &G->with[w]; const station_t *L = &G->station[W->other];
            const float *gr = G->pair[W->pair].gr + from, *gi = G->pair[W->pair].gi + from, *zr = L->zr + from, *zi = L->zi + from;
            const float sign = W->turned ? -1.0f : 1.0f;       /* G_lk is the conjugate of G_kl */
            for (int p = 0; p < n; p++) { const float q = sign*gi[p]; r[p] += gr[p]*zr[p] - q*zi[p]; i[p] += gr[p]*zi[p] + q*zr[p]; }
        }
        const float *mr = K->mr + from, *mi = K->mi + from, *share = K->share + from; float *zr = K->zr + from, *zi = K->zi + from;
        for (int p = 0; p < n; p++) { zr[p] = (mr[p] - share[p]*r[p])/(1.0f + TOGETHER_DAMP); zi[p] = (mi[p] - share[p]*i[p])/(1.0f + TOGETHER_DAMP); }
    }
}

/* Remove n signals from dd, which has all of them. start: as subtractft8 has found it; one without is left out. */
void subtract_together(ft8_state *S, int n, const int *itone, const float *f0, const int *start) {
    if (n < 1) return;
    station_t *K = calloc((size_t)n, sizeof *K); int *member = malloc(sizeof(int)*(size_t)n), pairs = 0, members = 0;
    if (!K || !member) abort();
    #define NEAR(k, l) ((k) != (l) && start[k] != NO_START && start[l] != NO_START && fabsf(f0[k] - f0[l]) < TOGETHER_NEAR)
    for (int k = 0; k < n; k++) {
        K[k].start = start[k];
        if (start[k] != NO_START) set_signal(&K[k].signal, S, itone + k*NSYMBOLS, f0[k]);
        for (int l = 0; l < n; l++) if (NEAR(k, l)) { K[k].overlaps++; pairs += l > k; }
        if (K[k].overlaps) member[members++] = k;
    }
    enum { OWN = SUBBLK + 1 + LANES, POINTS = (TOGETHER_POINTS + LANES-1)/LANES*LANES, BLOCKS = NMAX/SUBD };
    float *mem = ft8_alloc(sizeof(float)*((size_t)n*2*OWN + (size_t)members*(2*BLOCKS + 5*POINTS) + (size_t)pairs*2*POINTS)), *at = mem;
    pair_t *P = malloc(sizeof *P*(size_t)(pairs + 1)); with_t *W = malloc(sizeof *W*(size_t)(2*pairs + 1));
    if (!P || !W) abort();
    #define TAKE(name, count) name = at; at += count
    int np = 0, nw = 0;
    for (int k = 0; k < n; k++) {
        TAKE(K[k].ar, OWN); TAKE(K[k].ai, OWN);
        if (!K[k].overlaps) continue;
        memset(at, 0, sizeof(float)*2*BLOCKS);
        TAKE(K[k].cr, BLOCKS); TAKE(K[k].ci, BLOCKS); TAKE(K[k].share, POINTS);
        TAKE(K[k].mr, POINTS); TAKE(K[k].mi, POINTS); TAKE(K[k].zr, POINTS); TAKE(K[k].zi, POINTS);
        for (int l = k+1; l < n; l++) if (NEAR(k, l)) { P[np].k = k; P[np].l = l; TAKE(P[np].gr, POINTS); TAKE(P[np].gi, POINTS); np++; }
    }
    for (int k = 0; k < n; k++) {
        K[k].first = nw;
        for (int q = 0; K[k].overlaps && q < np; q++) {
            if (P[q].k == k) W[nw++] = (with_t){P[q].l, q, 0};
            if (P[q].l == k) W[nw++] = (with_t){P[q].k, q, 1};
        }
        K[k].last = nw;
    }
    group_t G = {S, K, P, W, member, members};
    ft8_parallel(measure_task, &G, n);
    ft8_parallel(pair_task, &G, np);
    if (members) ft8_parallel(solve_task, &G, (TOGETHER_POINTS + TOGETHER_TASK-1)/TOGETHER_TASK);
    for (int k = 0; k < n; k++) {
        if (start[k] == NO_START) continue;
        for (int q = 0; K[k].overlaps && q <= SUBBLK; q++) {   /* what the others have changed, at its own block edges */
            const int t = start[k] + q*SUBD, p = t/TOGETHER_STEP;
            if (t < 0 || t >= NMAX) continue;
            const float v = (float)(t % TOGETHER_STEP)/TOGETHER_STEP, r = K[k].zr[p] - K[k].mr[p], i = K[k].zi[p] - K[k].mi[p];
            K[k].ar[q] += r + v*(K[k].zr[p+1] - K[k].mr[p+1] - r); K[k].ai[q] += i + v*(K[k].zi[p+1] - K[k].mi[p+1] - i);
        }
        ft8_parallel(phase_apply_task, &K[k].signal, NTASK);
    }
    ft8_free(mem); free(P); free(W); free(member); free(K);
    #undef NEAR
    #undef TAKE
}
