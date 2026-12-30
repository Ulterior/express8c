/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* ft8b.h -- see ft8b.c */
#ifndef FT8B_H
#define FT8B_H
#include "state.h"
typedef struct {                       /* what all candidates of a pass share */
    const ft8_state *S; void *ctx;
    int nQSOProgress, nfqso, nftx, ndeep, nzhsym, lapon, lapcqonly, napwid, nagain, ncontest, track;
    const char *mycall12, *hiscall12; const int *apsym, *aph10;
} ft8b_env;
typedef struct { float printed, least; } noise_t;       /* noise level at a candidate: for the SNR, and the lowest it may be */
typedef struct {
    int ok;                            /* a message was decoded */
    int extra;                         /* only the methods that came last have found it; see ft8_decode.c */
    int tried;                         /* if not: TRY_SYNC_FAIL, TRY_FAIL, or 0 = do not remember */
    int nharderrors, iaptype, itone[NSYMBOLS];
    float f1, xdt, xsnr, dmin;         /* refined frequency and time */
    char c77[MSGBITS], msg37[MSGLEN];  /* message bits; msg37 is filled in later, by the caller */
} ft8b_result;
void ft8b_prepare(const ft8b_env *E);
void ft8b(const ft8b_env *E, float f1, float xdt, noise_t noise, int again, ft8b_result *R);   /* again: the tracker of depth 2 has failed with it */
/* the band around f0 at 200 samples/s, NP2 of them, see ft8b.c; the SNR in dB from the power of signal and noise */
void downsample(const ft8_state *S, float f0, float *re, float *im);
float snr_db(float ratio);
float baseline_at(const float *sbase, float f);         /* the noise there, from the baseline of sync8 */
/* is a-priori information tried at this stage? */
static inline int ft8b_known_bits(const ft8b_env *E) { return E->nzhsym >= STAGE_FULL && (E->lapon || E->ncontest == CONTEST_HOUND); }
#endif
