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
 * between 1e-13 and 1e-9. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "state.h"
#include "fft.h"

void state_alloc(ft8_state *S) {
    S->dd = ft8_alloc(sizeof(float)*NMAX); S->dd1 = S->band = NULL;
    S->scratch = ft8_alloc(sizeof(scratch_t));
    S->refine_fix = 0; S->klo = S->khi = 0;
    state_new_audio(S);
}
void state_free(ft8_state *S) {
    ft8_free(S->dd); ft8_free(S->scratch);
    if (S->dd1) ft8_free(S->dd1);
    if (S->band) ft8_free(S->band);
}
void state_new_audio(ft8_state *S) {
    S->npass = 0; S->ntried = 0; S->nclean = 0; S->diverged = 0; S->nearly = S->nfound = 0;
    memset(S->tried_at, -1, sizeof S->tried_at);
}
void state_set_band(ft8_state *S, int klo, int khi) {
    state_new_audio(S);
    if (S->band && khi - klo == S->khi - S->klo) { S->klo = klo; S->khi = khi; return; }
    if (S->band) ft8_free(S->band);
    S->band = ft8_alloc(sizeof(float)*2*(size_t)(khi - klo)); S->klo = klo; S->khi = khi;
}
void state_need_dd1(ft8_state *S) { if (!S->dd1) S->dd1 = ft8_alloc(sizeof(float)*NMAX); }

static int bin_of(float f1) { int n = (int)(f1/FT8_DF + 0.5f); return n < 0 ? 0 : n > NH_SPEC ? NH_SPEC : n; }

static float total(const float *v, int b0, int b1) { float s = 0.0f; for (int b = b0; b < b1; b++) s += v[b]; return s; }
const tried_t *state_find(const ft8_state *S, float f1, float xdt, int ndeep, int known_bits) {
    /* the demodulator reads f1-1.5 .. f1+8.5 tones, after moving f1 by up to 2.5 Hz */
    int b0 = (int)((f1 - FREQ_SEARCH - BAND_BELOW*FT8_BAUD)) - 1, b1 = (int)((f1 + FREQ_SEARCH + BAND_ABOVE*FT8_BAUD)) + 2;
    if (b0 < 0) b0 = 0;
    if (b1 > DS_NBLK) b1 = DS_NBLK;
    for (int i = S->tried_at[bin_of(f1)]; i >= 0; i = S->tried[i].next) {
        const tried_t *t = &S->tried[i];
        if (t->f1 != f1 || t->xdt != xdt || !(t->what == TRY_SYNC_FAIL || (!known_bits && t->ndeep == ndeep))) continue;
        float moved = 0.0f;                                    /* amplitudes add up at worst */
        for (int p = t->pass + 1; p < S->npass; p++) moved += sqrtf(total(S->change[p], b0, b1));
        if (moved*moved <= REUSE_CHANGE*total(S->energy, b0, b1)) return t;
    }
    return NULL;
}
void state_record(ft8_state *S, float f1, float xdt, int ndeep, int what) {
    if (S->ntried >= MAXPASS*MAXCAND) return;
    int n = bin_of(f1), i = S->ntried++;
    S->tried[i] = (tried_t){f1, xdt, (short)(S->npass - 1), S->tried_at[n], (signed char)what, (signed char)ndeep};
    S->tried_at[n] = (short)i;
}
