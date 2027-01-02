/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* sync8.c -- everything a decoding pass derives from the audio as a whole:
 *   - the 1/16 Hz spectrum the candidates are cut out of (downsampler input),
 *   - the noise baseline, from 92 windowed spectra,
 *   - 372 spectra at 1/4 symbol steps, and from them the list of candidates:
 *     places in time and frequency that correlate with the Costas arrays.
 * The three groups of FFTs are independent and share one set of parallel tasks. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "../ft8_constants.h"
#include "state.h"
#include "fft.h"
#include "pool.h"
#include "ft8_sync_capture.h"
extern void baseline(float *savg, int *nfa, int *nfb, float *sbase, float *parts);
extern void rank_floats(const float *v, int n, int *order);
extern void limit_bursts(ft8_state *S, int way);
extern void pctile(float *, int *, int *, float *);

enum { N_SPEC = (NHSYM+SPEC_TASK-1)/SPEC_TASK, N_BASE = (NBASE+BASE_TASK-1)/BASE_TASK };   /* tasks */

typedef struct { ft8_state *S; int ld, ia, ib; float savg[N_BASE][NH_SPEC], *red, *red2; int *jpeak, *jpeak2; } job_t;

/* what the decoder listens to */
static const float *audio(const ft8_state *S) { return S->even ? S->calm : S->dd; }
/* spectrum of the whole recording and its change since the last pass */
static void band_spectrum(ft8_state *S) {
    int c = S->npass ? 1 - S->cur : 0, p = 1 - c;
    ft8_fft(FFT_RECORDING, audio(S), S->z);
    ft8_kern->real_band(S->z, S->xr[c], S->xi[c], S->klo, S->khi);
    double *e = S->energy, *d = S->change[S->npass];
    memset(e, 0, sizeof(double)*(DS_NBLK+1)); memset(d, 0, sizeof(double)*(DS_NBLK+1));
    int b0 = S->klo/DS_BLK, nb = (S->khi - S->klo)/DS_BLK;
    ft8_kern->band_change(S->xr[c] + S->klo, S->xi[c] + S->klo, S->xr[p] + S->klo, S->xi[p] + S->klo, nb, e + b0 + 1, d + b0 + 1);
    for (int b = 1; b <= DS_NBLK; b++) { e[b] += e[b-1]; d[b] += d[b-1]; }
    S->cur = c;
}
static void spectra_task(void *arg, int t) {
    job_t *J = arg; ft8_state *S = J->S;
    if (t == 0) { band_spectrum(S); return; }
    ALIGNED_FFT(x, NFFT_SPEC); ALIGNED_FFT(z, NFFT_SPEC + 2);
    t--;
    if (t < N_SPEC) {                                          /* half-overlapped symbols, zero-padded */
        memset(x + NSPS, 0, sizeof(float)*(NFFT_SPEC - NSPS));
        for (int j = t*SPEC_TASK; j < (t+1)*SPEC_TASK && j < NHSYM; j++) {
            memcpy(x, audio(S) + j*NSTEP, sizeof(float)*NSPS);
            ft8_power_spectrum(x, z, S->s + (size_t)j*J->ld, J->ld, SPEC_SCALE);
        }
        return;
    }
    t -= N_SPEC;
    float *sum = J->savg[t], pw[NH_SPEC];
    memset(sum, 0, sizeof(float)*NH_SPEC);
    for (int j = t*BASE_TASK; j < (t+1)*BASE_TASK && j < NBASE; j++) {
        const float *d = audio(S) + j*(NFFT_SPEC/2), *w = ft8_tab.window;
        for (int i = 0; i < NFFT_SPEC; i++) x[i] = d[i]*w[i];
        ft8_power_spectrum(x, z, pw, NH_SPEC, 1.0f);
        for (int i = 0; i < NH_SPEC; i++) sum[i] += pw[i];
    }
}
/* The gain that makes the band spectrum equally strong everywhere: from the power of each block, a little smoothed, with straight
 * lines between, in dB. Then the edges of a receiver's filter and what is left of strong signals disturb less. */
static void find_gain(ft8_state *S) {
    const int b0 = S->klo/DS_BLK, n = S->khi/DS_BLK - b0; const double *e = S->energy + b0;
    float db[DS_NBLK], level[DS_NBLK], top;
    for (int b = 0; b < n; b++) db[b] = DB_PER_BEL*log10f((float)(e[b+1] - e[b]) + EVEN_TINY);
    for (int b = 0; b < n; b++) level[b] = 0.5f*db[b] + 0.25f*(db[b ? b-1 : 0] + db[b < n-1 ? b+1 : b]);
    pctile(level, &(int){n}, &(int){EVEN_PERCENTILE}, &top);
    for (int b = 0; b < n; b++) level[b] = fmaxf(level[b] - top, -EVEN_RANGE_DB);
    for (int b = 0; b < n; b++) for (int q = 0; q < DS_BLK; q++) {
        const float at = (q + 0.5f)/DS_BLK - 0.5f; const int other = at < 0.0f ? b - 1 : b + 1;      /* the nearest other middle of a block */
        const float there = other < 0 || other == n ? level[b] : level[other];
        S->gain[S->klo + b*DS_BLK + q] = powf(DB_PER_BEL, -(level[b] + fabsf(at)*(there - level[b]))/(2.0f*DB_PER_BEL));
    }
}
/* the same for the other spectra */
static void make_even(ft8_state *S, int ld, float *savg) {
    float g[NH_SPEC];
    find_gain(S);
    for (int i = 0; i < NH_SPEC; i++) {
        int k = (int)((i + 1)*(float)FT8_DF*DS_BLK); k = k < S->klo ? S->klo : k >= S->khi ? S->khi - 1 : k;
        g[i] = S->gain[k]*S->gain[k]; savg[i] *= g[i];
    }
    for (int j = 0; j < NHSYM; j++) { float *s = S->s + (size_t)j*ld; for (int i = 0; i < ld; i++) s[i] *= g[i]; }
}
static void sync_task(void *arg, int t) {
    job_t *J = arg; int i0 = J->ia + t*SYNC_BLOCK, i1 = i0 + SYNC_BLOCK;
    if (i1 > J->ib + 1) i1 = J->ib + 1;
    ft8_kern->sync_bins(J->S->s, J->ld, i0, i1, J->red, J->jpeak, J->red2, J->jpeak2);
}

/* value of the 40th percentile bin; indx: ranks of v[ia..], 1-based */
static float percentile40(const float *v, int ia, int iz, int *indx) {
    float slice[NH_SPEC+1];
    memcpy(slice, v + ia, sizeof(float)*(size_t)iz);
    rank_floats(slice, iz, indx + 1);
    int n = (int)floorf(SYNC_PERCENTILE*iz + 0.5f);
    return slice[indx[n] - 1];
}

/* candidate(3,*): frequency, time, sync strength; returns their number */
int sync8(ft8_state *S, int *nfap, int *nfbp, float syncmin, int nfqso, int maxcand, int nzhsym,
          float *candidate, float *sbase, float *parts) {
    const float tstep = NSTEP/(float)FT8_FS, df = FT8_DF;
    int nfa = *nfap, nfb = *nfbp, nwin = nfb - nfa;            /* keep clear of the filter edges */
    if (nfa < BAND_LOW_LIMIT)  { nfa = BAND_LOW_LIMIT;  if (nwin < BAND_MIN_WIDTH) nfb = nfa + nwin; }
    if (nfb > BAND_HIGH_LIMIT) { nfb = BAND_HIGH_LIMIT; if (nwin < BAND_MIN_WIDTH) nfa = nfb - nwin; }
    *nfap = nfa; *nfbp = nfb;
    int ia = (int)floorf(nfa/df + 0.5f), ib = (int)floorf(nfb/df + 0.5f);
    if (ia < 1) ia = 1;
    int iz = ib - ia + 1;
    if ((int)floorf(SYNC_PERCENTILE*iz + 0.5f) < 1) { memset(sbase, 0, sizeof(float)*NH_SPEC); memset(parts, 0, sizeof(float)*NH_SPEC); return 0; }

    int klo = (int)((nfa - BAND_MARGIN_LOW)*(float)DS_BLK) & ~(DS_ALIGN-1),
        khi = ((int)((nfb + BAND_MARGIN_HIGH)*(float)DS_BLK) + DS_ALIGN-1) & ~(DS_ALIGN-1);
    if (klo < DS_ALIGN) klo = DS_ALIGN;
    if (khi > DS_KMAX) khi = DS_KMAX;
    if (klo != S->klo || khi != S->khi || S->npass >= MAXPASS) { state_new_audio(S); S->klo = klo; S->khi = khi; }

    static const int icos_top = 2*(NCOSTAS-1);                 /* highest tone, in bins */
    float red[NH_SPEC+1], red2[NH_SPEC+1]; int jpeak[NH_SPEC+1], jpeak2[NH_SPEC+1], indx[NH_SPEC+1+MAXPRECAND], indx2[NH_SPEC+1];
    if (S->even) limit_bursts(S, S->even);
    job_t *J = malloc(sizeof *J);
    if (!J) abort();
    J->S = S; J->ia = ia; J->ib = ib; J->ld = ib + icos_top <= NH_SPEC ? ib + icos_top : NH_SPEC;
    J->red = red; J->red2 = red2; J->jpeak = jpeak; J->jpeak2 = jpeak2;
    ft8_parallel(spectra_task, J, 1 + N_SPEC + N_BASE);
    S->npass++;
    for (int c = 1; c < N_BASE; c++) for (int i = 0; i < NH_SPEC; i++) J->savg[0][i] += J->savg[c][i];
    if (S->even) make_even(S, J->ld, J->savg[0]);
    ft8_parallel(sync_task, J, (iz + SYNC_BLOCK - 1)/SYNC_BLOCK);
    baseline(J->savg[0], &nfa, &nfb, sbase, parts);
    free(J);

    float base = percentile40(red, ia, iz, indx), base2 = percentile40(red2, ia, iz, indx2);
    for (int i = 0; i < ia; i++) red[i] = red2[i] = 0.0f;
    for (int i = ib+1; i <= NH_SPEC; i++) red[i] = red2[i] = 0.0f;
    for (int i = ia; i <= ib; i++) { red[i] /= base; red2[i] /= base2; }
    ft8_sync_publish(red, NH_SPEC+1, ia, ib, df, syncmin, nzhsym);   /* for the spectrogram; off by default */

    /* strongest bins first: the best lag near the nominal time, and the best
     * anywhere if that is another one. All bins count: a strong signal that starts
     * at another time can have one of the lowest values near the nominal one. */
    float cf[MAXPRECAND+1], ct[MAXPRECAND+1], cs[MAXPRECAND+1];
    int k = 0;
    for (int i = 1; i <= iz; i++) {
        int n = ia + indx[iz+1-i] - 1;
        if (red[n] >= syncmin && !isnan(red[n])) { k++; cf[k] = n*df; ct[k] = (jpeak[n]-0.5f)*tstep; cs[k] = red[n]; }
        if (jpeak2[n] == jpeak[n]) continue;
        if (red2[n] >= syncmin && !isnan(red2[n])) { k++; cf[k] = n*df; ct[k] = (jpeak2[n]-0.5f)*tstep; cs[k] = red2[n]; }
    }
    int ncand = k;
    /* of two closer than 4 Hz and 40 ms keep the stronger */
    for (int i = 2; i <= ncand; i++) for (int j = 1; j < i; j++)
        if (fabsf(cf[i] - cf[j]) < DUP_FREQ && fabsf(ct[i] - ct[j]) < DUP_TIME) {
            if (cs[i] >= cs[j]) cs[j] = 0.0f;
            if (cs[i] <  cs[j]) cs[i] = 0.0f;
        }
    if (ncand > 0) rank_floats(cs + 1, ncand, indx + 1);
    #define CAND(r,c) candidate[((r)-1)+((c)-1)*CAND_FIELDS]
    k = 1;
    for (int i = 1; i <= ncand; i++) if (fabsf(cf[i] - nfqso) <= QSO_NEAR && cs[i] >= syncmin) {   /* near the QSO frequency */
        CAND(1,k) = cf[i]; CAND(2,k) = ct[i]; CAND(3,k) = cs[i]; cs[i] = 0.0f; k++;
    }
    for (int i = ncand; i >= 1 && k <= maxcand; i--) {
        int j = indx[i];
        if (cs[j] >= syncmin) { CAND(1,k) = cf[j]; CAND(2,k) = ct[j]; CAND(3,k) = cs[j]; k++; }
    }
    return k - 1;
}
