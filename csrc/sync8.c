/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* sync8.c -- everything a decoding pass derives from the audio as a whole:
 *   - the 1/16 Hz spectrum the candidates are cut out of (downsampler input),
 *   - the noise baseline, from 92 windowed spectra,
 *   - 372 spectra at 1/4 symbol steps, and from them the list of candidates:
 *     places in time and frequency that correlate with the Costas arrays. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "../ft8_constants.h"
#include "state.h"
#include "fft.h"
#include "pool.h"
#include "ft8_sync_capture.h"
extern void baseline(float *savg, int *nfa, int *nfb, float *sbase);
extern void rank_floats(const float *v, int n, int *order);

enum { N_SPEC = (NHSYM+SPEC_TASK-1)/SPEC_TASK, N_BASE = (NBASE+BASE_TASK-1)/BASE_TASK };   /* tasks */

/* Large, so not on the stack. Arrays with NH_SPEC+1 elements start with an unused one: bins count from 1. */
typedef struct {
    ft8_state *S; int ld, ia, ib;                              /* bins searched; ld: bins kept, from ia */
    float savg[N_BASE][NH_SPEC], red[NH_SPEC+1], red2[NH_SPEC+1];
    int jpeak[NH_SPEC+1], jpeak2[NH_SPEC+1], indx[NH_SPEC+1+MAXPRECAND], indx2[NH_SPEC+1];
    float cf[MAXPRECAND+1], ct[MAXPRECAND+1], cs[MAXPRECAND+1];
} job_t;

/* The spectrum of the whole recording, and its change since the last pass. X(k) is made of bins k and n-k of
 * the half-size transform, n = DS_NFFT1/2, as described in kernels_impl.h. Those with the same k mod FFT_REC_COLS are
 * neighbours in memory, so this goes through DS_BLK such rows together. */
static void band_task(void *arg, int t) {
    ft8_state *S = arg; const ft8_tables *T = &ft8_tab; const float *z = S->scratch->recording;
    enum { STEP = FFT_REC_COLS/DS_BLK };
    float *energy = S->energy, *change = S->change[S->npass];
    int first = S->klo/DS_BLK; first += (t - first % STEP + STEP) % STEP;
    for (int blk = first; blk < S->khi/DS_BLK; blk += STEP) {
        float *out = S->band + 2*(blk*DS_BLK - S->klo), e = 0.0f, d = 0.0f;
        const int k2 = blk/STEP;
        for (int i = 0; i < DS_BLK; i++) {
            const int k = blk*DS_BLK + i, c = t*DS_BLK + i;
            const float *a = z + 2*(c*FFT_REC_ROWS + k2), *b = z + 2*(c ? (FFT_REC_COLS - c)*FFT_REC_ROWS + FFT_REC_ROWS-1 - k2 : FFT_REC_ROWS - k2);
            const float ur = T->twAr[k >> TW_FINE_BITS], ui = T->twAi[k >> TW_FINE_BITS], vr = T->twBr[k & (TW_FINE-1)], vi = T->twBi[k & (TW_FINE-1)];
            const float wr = ur*vr - ui*vi, wi = ur*vi + ui*vr;
            const float er = a[0] + b[0], ei = a[1] - b[1], dr = a[1] + b[1], di = b[0] - a[0];
            const float xr = 0.5f*(er + (wr*dr - wi*di)), xi = 0.5f*(ei + (wr*di + wi*dr)), cr = xr - out[2*i], ci = xi - out[2*i+1];
            e += xr*xr + xi*xi; d += cr*cr + ci*ci;
            out[2*i] = xr; out[2*i+1] = xi;
        }
        energy[blk] = e; change[blk] = d;
    }
}
static void spectra_task(void *arg, int t) {
    job_t *J = arg; ft8_state *S = J->S;
    ALIGNED_FFT(x, NFFT_SPEC + 2); ALIGNED_FFT(work, NFFT_SPEC); float pw[NH_SPEC];
    if (t < N_SPEC) {                                          /* half-overlapped symbols, zero-padded */
        for (int j = t*SPEC_TASK; j < (t+1)*SPEC_TASK && j < NHSYM; j++) {
            memcpy(x, S->dd + j*NSTEP, sizeof(float)*NSPS);
            memset(x + NSPS, 0, sizeof(float)*(NFFT_SPEC - NSPS));
            ft8_power_spectrum(x, work, pw, J->ia, J->ld, SPEC_SCALE);
            uint16_t *s = S->scratch->spectra + (size_t)j*J->ld;
            for (int i = 0; i < J->ld; i++) s[i] = ft8_pack(pw[i]);
        }
        return;
    }
    t -= N_SPEC;
    float *sum = J->savg[t];
    memset(sum, 0, sizeof(float)*NH_SPEC);
    for (int j = t*BASE_TASK; j < (t+1)*BASE_TASK && j < NBASE; j++) {
        const float *d = S->dd + j*(NFFT_SPEC/2), *w = ft8_tab.window;
        for (int i = 0; i < NFFT_SPEC; i++) x[i] = d[i]*w[i];
        ft8_power_spectrum(x, work, pw, 1, NH_SPEC, 1.0f);
        for (int i = 0; i < NH_SPEC; i++) sum[i] += pw[i];
    }
}
static void sync_task(void *arg, int t) {
    job_t *J = arg; int i0 = t*SYNC_BLOCK, i1 = i0 + SYNC_BLOCK, n = J->ib + 1 - J->ia;
    ft8_kern->sync_bins(J->S->scratch->spectra, J->ld, i0, i1 < n ? i1 : n, J->red + J->ia, J->jpeak + J->ia, J->red2 + J->ia, J->jpeak2 + J->ia);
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
          float *candidate, float *sbase) {
    const float tstep = NSTEP/(float)FT8_FS, df = FT8_DF;
    int nfa = *nfap, nfb = *nfbp, nwin = nfb - nfa;            /* keep clear of the filter edges */
    if (nfa < BAND_LOW_LIMIT)  { nfa = BAND_LOW_LIMIT;  if (nwin < BAND_MIN_WIDTH) nfb = nfa + nwin; }
    if (nfb > BAND_HIGH_LIMIT) { nfb = BAND_HIGH_LIMIT; if (nwin < BAND_MIN_WIDTH) nfa = nfb - nwin; }
    *nfap = nfa; *nfbp = nfb;
    int ia = (int)floorf(nfa/df + 0.5f), ib = (int)floorf(nfb/df + 0.5f);
    if (ia < 1) ia = 1;
    int iz = ib - ia + 1;
    if ((int)floorf(SYNC_PERCENTILE*iz + 0.5f) < 1) { memset(sbase, 0, sizeof(float)*NH_SPEC); return 0; }

    int klo = (int)((nfa - BAND_MARGIN_LOW)*(float)DS_BLK) & ~(DS_ALIGN-1),
        khi = ((int)((nfb + BAND_MARGIN_HIGH)*(float)DS_BLK) + DS_ALIGN-1) & ~(DS_ALIGN-1);
    if (klo < DS_ALIGN) klo = DS_ALIGN;
    if (khi > DS_KMAX) khi = DS_KMAX;
    if (klo != S->klo || khi != S->khi || S->npass >= MAXPASS) state_set_band(S, klo, khi);

    static const int icos_top = 2*(NCOSTAS-1);                 /* highest tone, in bins */
    job_t *J = malloc(sizeof *J);
    if (!J) abort();
    float *red = J->red, *red2 = J->red2; int *jpeak = J->jpeak, *jpeak2 = J->jpeak2, *indx = J->indx;
    J->S = S; J->ia = ia; J->ib = ib; J->ld = (ib + icos_top <= NH_SPEC ? ib + icos_top : NH_SPEC) + 1 - ia;
    ft8_fft_long(FFT_RECORDING, S->dd, NMAX, S->scratch->recording);
    ft8_parallel(band_task, S, FFT_REC_COLS/DS_BLK);
    S->npass++;
    ft8_parallel(spectra_task, J, N_SPEC + N_BASE);
    ft8_parallel(sync_task, J, (iz + SYNC_BLOCK - 1)/SYNC_BLOCK);
    for (int c = 1; c < N_BASE; c++) for (int i = 0; i < NH_SPEC; i++) J->savg[0][i] += J->savg[c][i];
    baseline(J->savg[0], &nfa, &nfb, sbase);

    float base = percentile40(red, ia, iz, indx), base2 = percentile40(red2, ia, iz, J->indx2);
    for (int i = 0; i < ia; i++) red[i] = red2[i] = 0.0f;
    for (int i = ib+1; i <= NH_SPEC; i++) red[i] = red2[i] = 0.0f;
    for (int i = ia; i <= ib; i++) { red[i] /= base; red2[i] /= base2; }
    ft8_sync_publish(red, NH_SPEC+1, ia, ib, df, syncmin, nzhsym);   /* for the spectrogram; off by default */

    /* strongest bins first: the best lag near the nominal time, and the best
     * anywhere if that is another one */
    float *cf = J->cf, *ct = J->ct, *cs = J->cs;
    int k = 0, lim = MAXPRECAND < iz ? MAXPRECAND : iz;
    for (int i = 1; i <= lim; i++) {
        int n = ia + indx[iz+1-i] - 1;
        if (k >= MAXPRECAND) break;
        if (red[n] >= syncmin && !isnan(red[n])) { k++; cf[k] = n*df; ct[k] = (jpeak[n]-0.5f)*tstep; cs[k] = red[n]; }
        if (jpeak2[n] == jpeak[n]) continue;
        if (k >= MAXPRECAND) break;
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
    free(J);
    return k - 1;
}
