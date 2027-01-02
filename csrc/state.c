/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* state.c -- see state.h
 *
 * Reusing failures. Between passes only the signals just decoded are subtracted.
 * Most candidates are far from them in frequency, so the next pass would
 * demodulate the same data and fail in the same way: on the test recordings 59%
 * of all candidates at depth 2 are such repeats. For every pass the energy of the
 * change in each 1 Hz block of the spectrum is kept. A candidate that failed is
 * skipped if the changes since then, within the band it is demodulated from, add
 * up to less than 1e-8 of that band's energy (-80 dB). Most measured repeats are
 * between 1e-13 and 1e-9. Beyond depth 2 every stage subtracts all signals anew and in another way, which changes
 * every band a little, so there the limit is higher. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "state.h"
#include "fft.h"

static float *fl(size_t n) { return ft8_alloc(sizeof(float)*n); }

void state_alloc(ft8_state *S) {
    S->dd = fl(DS_NFFT1); S->dd1 = fl(NMAX);
    memset(S->dd, 0, sizeof(float)*DS_NFFT1);
    S->z = fl(DS_NFFT1 + 2);
    for (int i = 0; i < 2; i++) {
        S->xr[i] = fl(DS_KMAX); S->xi[i] = fl(DS_KMAX);
    }
    S->even = 0; S->gain = fl(DS_KMAX); S->calm = fl(DS_NFFT1);
    memset(S->calm, 0, sizeof(float)*DS_NFFT1);
    S->energy = ft8_alloc(sizeof(double)*(DS_NBLK+1));
    for (int p = 0; p < MAXPASS; p++) S->change[p] = ft8_alloc(sizeof(double)*(DS_NBLK+1));
    S->s = fl((size_t)NH_SPEC*NHSYM);
    S->cr = fl(NWAVE); S->ci = fl(NWAVE); S->sums = ft8_alloc(sizeof(subsum_t)*NSYMBOLS);
    S->ar = fl(SUBBLK+1); S->ai = fl(SUBBLK+1);
    for (int i = 0; i < TRIALS; i++) S->trial[i] = NULL;
    S->refine_fix = S->trial_fix = 0;
    S->klo = S->khi = 0;
    state_new_audio(S);
}
void state_free(ft8_state *S) {
    ft8_free(S->dd); ft8_free(S->dd1); ft8_free(S->z); ft8_free(S->energy); ft8_free(S->gain); ft8_free(S->calm); ft8_free(S->s);
    for (int i = 0; i < 2; i++) { ft8_free(S->xr[i]); ft8_free(S->xi[i]); }
    for (int p = 0; p < MAXPASS; p++) ft8_free(S->change[p]);
    ft8_free(S->cr); ft8_free(S->ci); ft8_free(S->sums); ft8_free(S->ar); ft8_free(S->ai);
    for (int i = 0; i < TRIALS; i++) if (S->trial[i]) ft8_free(S->trial[i]);
}
void state_new_audio(ft8_state *S) {
    S->nclean = 0; S->diverged = 0; S->nfound = 0; S->nextra = 0;
    state_forget_tries(S);
}
void state_forget_tries(ft8_state *S) {
    S->cur = 0; S->npass = 0; S->ntried = 0;
    memset(S->tried_at, -1, sizeof S->tried_at);
}

static int bin_of(float f1) { int n = (int)(f1/FT8_DF + 0.5f); return n < 0 ? 0 : n > NH_SPEC ? NH_SPEC : n; }

const tried_t *state_find(const ft8_state *S, float f1, float xdt, int method, int known_bits) {
    /* the demodulator reads f1-1.5 .. f1+8.5 tones, after moving f1 by up to 2.5 Hz */
    int b0 = (int)((f1 - FREQ_SEARCH - BAND_BELOW*FT8_BAUD)) - 1, b1 = (int)((f1 + FREQ_SEARCH + BAND_ABOVE*FT8_BAUD)) + 2;
    if (b0 < 0) b0 = 0;
    if (b1 > DS_NBLK) b1 = DS_NBLK;
    for (int i = S->tried_at[bin_of(f1)]; i >= 0; i = S->tried[i].next) {
        const tried_t *t = &S->tried[i];
        if (t->f1 != f1 || t->xdt != xdt || !(t->what == TRY_SYNC_FAIL || (!known_bits && t->method == method))) continue;
        double moved = 0.0;                                    /* amplitudes add up at worst */
        for (int p = t->pass + 1; p < S->npass; p++) moved += sqrt(S->change[p][b1] - S->change[p][b0]);
        if (moved*moved <= S->reuse*(S->energy[b1] - S->energy[b0])) return t;
    }
    return NULL;
}
void state_record(ft8_state *S, float f1, float xdt, int method, int what) {
    if (S->ntried >= MAXPASS*MAXCAND) return;
    int n = bin_of(f1), i = S->ntried++;
    S->tried[i] = (tried_t){f1, xdt, (short)(S->npass - 1), S->tried_at[n], (signed char)what, (signed char)method};
    S->tried_at[n] = (short)i;
}
