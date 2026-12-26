/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* state.h -- the working memory of one decoder: the audio, its band spectrum,
 * what was tried in earlier passes, and scratch. Lives in the decode context. */
#ifndef FT8_STATE_H
#define FT8_STATE_H
#include "tables.h"
#include "kernels.h"

enum { TRY_SYNC_FAIL = 1, TRY_FAIL = 2 };
typedef struct { float f1, xdt; short pass, next; signed char what, ndeep; } tried_t;

/* the audio times the conjugate of the transmitted phasor, over 16 samples: its sum, and its sum weighted with the distance
 * from their middle; real and imaginary parts */
typedef struct { float re, im, tilt_re, tilt_im; } subsum_t;

/* The large buffers are never needed at the same time, so they share one place. */
typedef union {
    float    recording[DS_NFFT1];                               /* spectrum of the recording: 96000 complex */
    uint16_t spectra[NHSYM*SPEC_BINS];                          /* sync search */
    struct {                                                    /* subtraction */
        float rest[NMAX];                                       /* what a trial leaves, then its spectrum */
        subsum_t sums[SUBBLK];
        float ar[SUBBLK+1], ai[SUBBLK+1];                       /* the filtered amplitude at block edges */
    } sub;
} scratch_t;

typedef struct {
    float *dd, *dd1;                   /* audio; dd1: see below, allocated when first needed */
    float *band;                       /* spectrum of this pass: complex bins klo..khi-1 */
    int npass, klo, khi;
    /* dd = the audio as received minus the first nclean decodes, exactly as stage
     * 47 would subtract them. Once that stops being so, dd1 keeps the last such dd. */
    int nclean, diverged;
    float energy[DS_NBLK];             /* of this pass, in each block              */
    float change[MAXPASS][DS_NBLK];    /* pass p against p-1: the same             */
    tried_t tried[MAXPASS*MAXCAND];    /* candidates that failed, chained by frequency bin */
    int ntried;
    short tried_at[NH_SPEC+1];
    scratch_t *scratch;
    int refine_fix;                    /* corrected time refinement is on */
    int nearly, nfound;                /* decodes after stage 41 and after stage 50, for the second round */
} ft8_state;

void state_alloc(ft8_state *S);
void state_free(ft8_state *S);
void state_new_audio(ft8_state *S);    /* forget the earlier passes */
void state_set_band(ft8_state *S, int klo, int khi);    /* the same, and keep other bins */
void state_need_dd1(ft8_state *S);
/* the candidate failed before and its band has not changed since. known_bits: a-priori information will be tried, which may
 * succeed where nothing else did */
const tried_t *state_find(const ft8_state *S, float f1, float xdt, int ndeep, int known_bits);
void state_record(ft8_state *S, float f1, float xdt, int ndeep, int what);
ft8_state *ctx_state(void *ctx);
#endif
