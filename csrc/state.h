/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* state.h -- the working memory of one decoder: the audio, its band spectrum,
 * what was tried in earlier passes, and scratch. Lives in the decode context. */
#ifndef FT8_STATE_H
#define FT8_STATE_H
#include "tables.h"
#include "kernels.h"

enum { TRY_SYNC_FAIL = 1, TRY_FAIL = 2 };
#define NO_START INT32_MIN
typedef struct { float f1, xdt; short pass, next; signed char what, method; } tried_t;

typedef struct { int itone[NSYMBOLS], snr, nap; float f1, xdt, sync, qual; char msg[MSGLEN]; } found_t;       /* a message */

typedef struct {
    float *dd, *dd1;                   /* audio; dd is followed by zeros up to 16 s */
    float *z;                          /* 96000-point complex FFT                  */
    float *xr[2], *xi[2];              /* band spectrum of this pass and the previous one */
    int cur, npass, klo, khi;
    float *calm;                       /* dd as the even stages hear it, see limit.c */
    int even; float *gain;             /* number of the even stage, or 0; gain of each bin of the band spectrum in these stages, see sync8.c */
    /* dd = the audio as received minus the first nclean decodes, exactly as stage
     * 47 would subtract them. Once that stops being so, dd1 keeps the last such dd. */
    int nclean, diverged;
    double *energy;                    /* of this pass: prefix sums over blocks    */
    double *change[MAXPASS];           /* pass p against p-1: the same             */
    tried_t tried[MAXPASS*MAXCAND];    /* candidates that failed, chained by frequency bin */
    int ntried;
    short tried_at[NH_SPEC+1];
    /* sync8 */
    float *s;                          /* 372 spectra */
    /* subtraction */
    float *cr, *ci;                    /* phasor of the transmission */
    subsum_t *sums;                    /* one per symbol */
    float *ar, *ai;                    /* its filtered amplitude at block edges */
    float *trial[TRIALS];                   /* refinement scratch, allocated when first needed */
    int refine_fix, trial_fix;         /* corrected time refinement is on; trial[] is sized for it */
    int nfound;                        /* decodes after stage 50, for the one that runs again */
    int start[MAXDECODES], nstart;     /* refined start of the first nstart decodes, as index in dd, or NO_START */
    found_t extra[MAXDECODES]; int nextra;    /* finds that wait for the last stage, see ft8_decode.c */
    const sub_filter *filter;          /* for the subtraction */
    double reuse;                      /* REUSE_CHANGE of this stage */
} ft8_state;

void state_alloc(ft8_state *S);
void state_free(ft8_state *S);
void state_new_audio(ft8_state *S);    /* forget the earlier passes */
void state_forget_tries(ft8_state *S); /* forget what was tried in them, but not what was found */
/* the candidate failed before and its band has not changed since. known_bits: a-priori information will be tried, which may
 * succeed where nothing else did. method: how it was tried, any number */
const tried_t *state_find(const ft8_state *S, float f1, float xdt, int method, int known_bits);
void state_record(ft8_state *S, float f1, float xdt, int method, int what);
ft8_state *ctx_state(void *ctx);
#endif
