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
 * between describes it to better than -80 dB. With cos^2(pi j/N) = 1/2 + 1/2 cos(2 pi j/N)
 * the output at those points is a combination of three window sums (of y, y cos and
 * y sin, y = x c*), and the window begins and ends at multiples of 16, so each comes
 * from per-block sums as a difference of two running totals. Within a block of 16
 * samples cos and sin are straight lines, too, so the sum of y and its first moment
 * are all that is needed.
 *
 * The phasor is not stored, which would take 1.2 MB, but made twice: from a phase
 * that is a 32-bit integer, so that it wraps by itself, and a table of sines. */
#include <math.h>
#include <string.h>
#include "../ft8_constants.h"
#include "state.h"
#include "fft.h"
#include "pool.h"
extern void peakup(float *ym, float *y0, float *yp, float *dx);

enum { NTASK = (NSYMBOLS + SYMBOL_TASK - 1)/SYMBOL_TASK, NB = NSPS/SUBD, RAMP = NSPS/RAMP_FRACTION };
typedef struct {
    ft8_state *S; const signed char *itone; uint32_t phase[NSYMBOLS], w0;
    int start;                         /* index in dd of the first sample of the frame */
    float *rest;                       /* where the result goes: NULL for dd itself */
} sub_t;

/* the phasor at the PHB samples from block b of symbol s */
static void wave(const sub_t *J, int s, int b, float *restrict cr, float *restrict ci) {
    const ft8_tables *T = &ft8_tab; const signed char *tone = J->itone;
    const int32_t before = tone[s ? s-1 : 0], now = tone[s], after = tone[s < NSYMBOLS-1 ? s+1 : NSYMBOLS-1];
    uint32_t p = J->phase[s] + J->w0*(uint32_t)(b*PHB) + (uint32_t)before*T->ph_cum[2][b] + (uint32_t)now*T->ph_cum[1][b] + (uint32_t)after*T->ph_cum[0][b];
    uint32_t step = J->w0 + (uint32_t)(before*T->ph_step[2][b] + now*T->ph_step[1][b] + after*T->ph_step[0][b]);
    const uint32_t bend = (uint32_t)(before*T->ph_bend[2][b] + now*T->ph_bend[1][b] + after*T->ph_bend[0][b]);
    const float radians = (float)(TWO_PI/PHASE_TURN);
    for (int t = 0; t < PHB; t++) {
        const uint32_t q = p + (1u << (PHASE_SHIFT-1)), i = q >> PHASE_SHIFT;     /* the nearest entry of the table ... */
        const float d = (float)(int32_t)(p - (i << PHASE_SHIFT))*radians;       /*   ... and the rest of the angle */
        const float sn = T->sine[i], cs = T->sine[i + WAVE_QUARTER];
        cr[t] = cs - sn*d; ci[t] = sn + cs*d;
        p += step; step += bend;
    }
    if (s == 0 && b*PHB < RAMP) for (int t = 0; t < PHB && b*PHB + t < RAMP; t++) { cr[t] *= T->ramp[b*PHB+t]; ci[t] *= T->ramp[b*PHB+t]; }
    if (s == NSYMBOLS-1) for (int t = 0; t < PHB; t++) {
        const int r = b*PHB + t - (NSPS - RAMP);
        if (r >= 0) { cr[t] *= 1.0f - T->ramp[r]; ci[t] *= 1.0f - T->ramp[r]; }
    }
}
/* PHB samples of the audio from sample j on, zeros where that is off the recording */
static const float *audio(const sub_t *J, int j, float *tmp) {
    const float *dd = J->S->dd;
    if (j >= 0 && j + PHB <= NMAX) return dd + j;
    for (int t = 0; t < PHB; t++) tmp[t] = j + t >= 0 && j + t < NMAX ? dd[j+t] : 0.0f;
    return tmp;
}
static void sums_task(void *arg, int t) {
    const sub_t *J = arg;
    for (int s = t*SYMBOL_TASK; s < (t+1)*SYMBOL_TASK && s < NSYMBOLS; s++) for (int b = 0; b < NSPS/PHB; b++) {
        float cr[PHB], ci[PHB], tmp[PHB]; const float *x = audio(J, J->start + s*NSPS + b*PHB, tmp);
        subsum_t *o = J->S->scratch->sub.sums + s*NB + b*(PHB/SUBD);
        wave(J, s, b, cr, ci);
        for (int h = 0; h < PHB/SUBD; h++) {
            float re = 0.0f, im = 0.0f, mr = 0.0f, mi = 0.0f;
            for (int i = h*SUBD; i < (h+1)*SUBD; i++) { re += x[i]*cr[i]; im -= x[i]*ci[i]; mr += re; mi += im; }     /* m: sum of (16-i) y */
            o[h] = (subsum_t){re, im, SUBD_MOMENT*re - mr, SUBD_MOMENT*im - mi};
        }
    }
}
/* the filtered amplitude at the SUBBLK+1 block edges of the frame */
static void amplitude(const subsum_t *sums, float *ar, float *ai) {
    enum { H = SUBROT/2, RING = SUBROT + 1, SUMS = 6 };
    const ft8_tables *T = &ft8_tab; const float turn = (float)(TWO_PI/NFILT);
    float ring[RING][SUMS], r[SUMS] = {0};                     /* running totals of y, y cos, y sin, now and at the last RING edges */
    int slot = 0, rot = 0, orot = SUBROT - H;                  /* e mod RING, e mod SUBROT, (e-H) mod SUBROT */
    for (int e = 0; e <= SUBBLK + H; e++) {                    /* the totals now cover blocks 0..e-1 */
        memcpy(ring[slot], r, sizeof r);
        const int q = e - H;                                   /* the output at edge q takes blocks q-H .. q+H-1 */
        if (q >= 0) {
            float w[SUMS]; const float *o = ring[slot + 1 == RING ? 0 : slot + 1];
            for (int i = 0; i < SUMS; i++) w[i] = q >= H ? r[i] - o[i] : r[i];
            float g = T->filt_scale; const float c = T->edge_c[orot], s = T->edge_s[orot];
            if (q <= H) g *= T->filt_end[0][q];
            if (SUBBLK - q <= H) g *= T->filt_end[1][SUBBLK - q];
            ar[q] = g*(w[0] + c*w[2] + s*w[4]); ai[q] = g*(w[1] + c*w[3] + s*w[5]);
        }
        if (e < SUBBLK) {
            const subsum_t *b = sums + e; const float c = T->mid_c[rot], s = T->mid_s[rot], mr = turn*b->tilt_re, mi = turn*b->tilt_im;
            r[0] += b->re; r[1] += b->im;
            r[2] += c*b->re - s*mr; r[3] += c*b->im - s*mi;
            r[4] += s*b->re + c*mr; r[5] += s*b->im + c*mi;
        }
        if (++slot == RING) slot = 0;
        if (++rot == SUBROT) rot = 0;
        if (++orot == SUBROT) orot = 0;
    }
}
static void apply_task(void *arg, int t) {
    const sub_t *J = arg; float *dd = J->S->dd; const float *ar = J->S->scratch->sub.ar, *ai = J->S->scratch->sub.ai;
    for (int s = t*SYMBOL_TASK; s < (t+1)*SYMBOL_TASK && s < NSYMBOLS; s++) for (int b = 0; b < NSPS/PHB; b++) {
        const int j = J->start + s*NSPS + b*PHB; float cr[PHB], ci[PHB], y[PHB]; const float *x = audio(J, j, y);
        const int inside = x != y; float *o = J->rest ? J->rest + s*NSPS + b*PHB : inside ? dd + j : y;
        wave(J, s, b, cr, ci);
        for (int h = 0; h < PHB/SUBD; h++) {
            const int k = s*NB + b*(PHB/SUBD) + h;
            float re = 2.0f*ar[k], im = 2.0f*ai[k]; const float dr = 2.0f*(ar[k+1] - ar[k])/SUBD, di = 2.0f*(ai[k+1] - ai[k])/SUBD;
            for (int i = h*SUBD; i < (h+1)*SUBD; i++) { o[i] = x[i] - (re*cr[i] - im*ci[i]); re += dr; im += di; }
        }
        if (!inside) for (int i = 0; i < PHB; i++) {
            const int in = j + i >= 0 && j + i < NMAX;
            if (J->rest) { if (!in) o[i] = 0.0f; } else if (in) dd[j+i] = y[i];
        }
    }
}
/* subtract the signal as it starts at J->start */
static void run(sub_t *J) {
    ft8_parallel(sums_task, J, NTASK);
    amplitude(J->S->scratch->sub.sums, J->S->scratch->sub.ar, J->S->scratch->sub.ai);
    ft8_parallel(apply_task, J, NTASK);
}

/* Time refinement: subtract at -90, 0 and +90 samples and compare the power left.
 *
 * With refine_fix that is the power of the whole frame in the signal's band, as in
 * WSJT-X. By default it is what the original express8 measured: a 90,000-point FFT
 * with the bin spacing of a 180,000-point one, which covers the first 7.5 s at
 * twice the signal's frequency, and raw samples for bins past the end of the FFT.
 * The reference decodes depend on that (see OPTIMIZATIONS.md). */
static float trial(sub_t *J, float f0) {
    const int which = J->S->refine_fix ? FFT_TRIAL_FIX : FFT_TRIAL, half = ft8_long[which].cols*ft8_long[which].rows;
    float *x = J->S->scratch->sub.rest;
    J->rest = x; run(J); J->rest = NULL;
    memset(x + NWAVE, 0, sizeof(float)*(NMAX - NWAVE));        /* silence after the signal */
    ft8_fft_long(which, x, 2*half, x);                         /* the samples after the first 2*half stay */
    const float df = (float)FT8_FS/NMAX;
    const int ia = (int)((f0 - BAND_BELOW*FT8_BAUD)/df), ib = (int)((f0 + BAND_ABOVE*FT8_BAUD)/df);
    float sum = 0.0f;
    for (int i = ia; i <= ib; i++) {
        float re, im;
        if (i > half) { re = x[2*i]; im = x[2*i+1]; }
        else {
            const float *a = ft8_fft_bin(which, x, i % half), *b = ft8_fft_bin(which, x, (half - i) % half);
            const float th = (float)(PI)*(float)i/(float)half, wr = cosf(th), wi = -sinf(th);
            const float dr = a[1] + b[1], di = b[0] - a[0];
            re = 0.5f*(a[0] + b[0] + wr*dr - wi*di); im = 0.5f*(a[1] - b[1] + wr*di + wi*dr);
        }
        sum += re*re + im*im;
    }
    return sum;
}

void subtractft8(ft8_state *S, const signed char *itone, float f0, float dt, int refine) {
    const ft8_tables *T = &ft8_tab;
    sub_t J; J.S = S; J.itone = itone; J.rest = NULL; J.w0 = (uint32_t)llround((double)f0*(PHASE_TURN/FT8_FS));
    uint32_t ph = 0;
    for (int s = 0; s < NSYMBOLS; s++) {                       /* phase at the start of each symbol */
        J.phase[s] = ph;
        ph += J.w0*NSPS + (uint32_t)itone[s ? s-1 : 0]*T->ph_cum[2][NSPS/PHB] + (uint32_t)itone[s]*T->ph_cum[1][NSPS/PHB]
              + (uint32_t)itone[s < NSYMBOLS-1 ? s+1 : NSYMBOLS-1]*T->ph_cum[0][NSPS/PHB];
    }
    #define START(idt) ((int)(dt*(float)FT8_FS + 1.0f + (float)(idt)) - 1)
    J.start = START(0);
    if (refine) {
        float power[TRIALS], dx;
        for (int i = 0; i < TRIALS; i++) { J.start = START((i - 1)*TRIAL_STEP); power[i] = trial(&J, f0); }
        peakup(&power[0], &power[1], &power[2], &dx);
        if (!(fabsf(dx) <= 1.0f)) return;
        J.start = START(dx >= 0.0f ? (int)floorf((float)TRIAL_STEP*dx + 0.5f) : (int)ceilf((float)TRIAL_STEP*dx - 0.5f));
    }
    run(&J);
}
