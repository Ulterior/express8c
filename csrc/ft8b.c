/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* ft8b.c -- demodulate and decode one candidate.
 *
 * Runs on several threads at once: it only reads the shared state, and writes
 * its result. */
#include <math.h>
#include <stdint.h>
#include <string.h>
#include "../ft8_constants.h"
#include "state.h"
#include "fft.h"
#include "ft8b.h"
#include "simd.h"
extern int  decode174_91(const float *llr, const signed char *apmask, int from, int maxosd, float least, signed char *cw, float *dmin, float *learnt, float *promise);
extern void rank_floats(const float *v, int n, int *order);
extern void get_ft8_tones_from_77bits(signed char *msgbits, int *itone, void *ctx);
extern int  unpack77_check(char *c77, void *ctx);
extern void *ctx_ft8b_mcq(void*),*ctx_ft8b_mcqru(void*),*ctx_ft8b_mcqfd(void*),*ctx_ft8b_mcqtest(void*),
            *ctx_ft8b_mcqww(void*),*ctx_ft8b_mrrr(void*),*ctx_ft8b_m73(void*),*ctx_ft8b_mrr73(void*),*ctx_ft8b_mrr73r(void*),
            *ctx_pjt_mycall13(void*),*ctx_pjt_dxcall13(void*);

static const signed char nappasses[QSO_STATES] = AP_PASSES;         /* AP passes for each QSO state... */
static const signed char naptypes[QSO_STATES][AP_MAX_PASSES] = {
    {AP_CQ,AP_MYCALL,0,0}, {AP_MYCALL,AP_BOTH_CALLS,0,0}, {AP_MYCALL,AP_BOTH_CALLS,0,0},
    {AP_BOTH_CALLS,AP_RRR,AP_73,AP_RR73,AP_RR73_REPORT}, {AP_BOTH_CALLS,AP_RRR,AP_73,AP_RR73,AP_RR73_REPORT}, {AP_BOTH_CALLS,AP_CQ,AP_MYCALL,0}};   /* ...and their types */

/* Hand the callsigns to the message unpacker. Called once before the threads start. */
void ft8b_prepare(const ft8b_env *E) {
    char *dx = ctx_pjt_dxcall13(E->ctx), *my = ctx_pjt_mycall13(E->ctx);
    memcpy(dx, E->hiscall12, CALLLEN); dx[CALLLEN] = ' ';
    memcpy(my, E->mycall12, CALLLEN);  my[CALLLEN] = ' ';
}

/* Cut the band f0-1.5 .. f0+8.5 tones out of the spectrum of the recording, move
 * f0 to zero and transform back: 2812 complex samples at 200 S/s, split into re
 * and im. */
void downsample(const ft8_state *S, float f0, float *re, float *im) {
    ALIGNED_FFT(c, 2*NFFT_DS); ALIGNED_FFT(out, 2*NFFT_DS);
    const float df = (float)FT8_FS/DS_NFFT1, baud = FT8_BAUD, *xr = S->xr[S->cur], *xi = S->xi[S->cur], *taper = ft8_tab.taper;
    int i0 = (int)floorf(f0/df + 0.5f), it = (int)floorf((f0 + BAND_ABOVE*baud)/df + 0.5f), ib = (int)floorf((f0 - BAND_BELOW*baud)/df + 0.5f);
    int k = it - ib + 1, neg = i0 - ib;                        /* the first neg bins are negative frequencies */
    memset(c + 2*(k - neg), 0, sizeof(float)*2*(NFFT_DS - k));
    for (int part = 0; part < 2; part++) {
        int q0 = part ? neg : 0, q1 = part ? k : neg; float *d = c + 2*(part ? -neg : NFFT_DS - neg);
        if (S->even) for (int q = q0; q < q1; q++) { const float g = S->gain[ib+q]; d[2*q] = xr[ib+q]*g; d[2*q+1] = xi[ib+q]*g; }
        else for (int q = q0; q < q1; q++) { d[2*q] = xr[ib+q]; d[2*q+1] = xi[ib+q]; }
    }
    for (int q = 0; q <= TAPER_BINS; q++) {                           /* both edges are tapered over 6.25 Hz */
        float tp = taper[TAPER_BINS-q]; int lo = (NFFT_DS - neg + q) % NFFT_DS, hi = k - 1 - q - neg;
        c[2*lo] *= tp; c[2*lo+1] *= tp; c[2*hi] *= tp; c[2*hi+1] *= tp;
    }
    ft8_fft(FFT_CANDIDATE_INV, c, out);
    const float fac = 1.0f/sqrtf((float)DS_NFFT1*NFFT_DS);
    for (int m = 0; m < NP2; m++) { re[m] = out[2*m]*fac; im[m] = out[2*m+1]*fac; }
}

/* A-priori decoding: fix the message bits that are implied by the state of the
 * QSO. Fills llrz and apmask for AP pass number n (0, 1, ...); returns 0 if this
 * pass does not apply. */
static int apply_ap(const ft8b_env *E, int n, float f1, const float *llra, float *llrz, signed char *apmask, int *iaptype) {
    const int ncontest = E->ncontest, *apsym = E->apsym, *aph10 = E->aph10;
    const int *mcq=ctx_ft8b_mcq(E->ctx),*mcqru=ctx_ft8b_mcqru(E->ctx),*mcqfd=ctx_ft8b_mcqfd(E->ctx),*mcqtest=ctx_ft8b_mcqtest(E->ctx),
        *mcqww=ctx_ft8b_mcqww(E->ctx),*mrrr=ctx_ft8b_mrrr(E->ctx),*m73=ctx_ft8b_m73(E->ctx),*mrr73=ctx_ft8b_mrr73(E->ctx);
    int iap = E->lapcqonly ? AP_CQ : naptypes[E->nQSOProgress][n];
    if (iap == AP_RR73_REPORT) { iap = AP_RR73; mrr73 = ctx_ft8b_mrr73r(E->ctx); }
    *iaptype = iap;
    if (ncontest<=CONTEST_WW_DIGI && iap>=AP_BOTH_CALLS && fabsf(f1-E->nfqso)>E->napwid && fabsf(f1-E->nftx)>E->napwid) return 0;
    if (ncontest==CONTEST_FOX) return 0;
    if (ncontest==CONTEST_HOUND && f1>HOUND_MAX_FREQ) return 0;
    if (iap>=AP_MYCALL && apsym[0]>1) return 0;
    if (ncontest==CONTEST_HOUND && iap>=AP_MYCALL && aph10[0]>1) return 0;
    if (iap>=AP_BOTH_CALLS && apsym[AP_CALL_BITS]>1) return 0;
    float apmag = 0.0f;
    for (int i=0;i<LDPC_N;i++) { float v=fabsf(llra[i]); if (v>apmag) apmag=v; }
    apmag = apmag*AP_LLR_GAIN;
    memcpy(llrz, llra, sizeof(float)*NBIT_PAD);
    memset(apmask, 0, LDPC_N);
    if(iap==AP_CQ){
        for(int i=0;i<AP_CALL_BITS;i++) apmask[i]=1;
        const int *src = (ncontest==CONTEST_NONE)?mcq:(ncontest==CONTEST_NA_VHF)?mcqtest:(ncontest==CONTEST_EU_VHF)?mcqtest:
            (ncontest==CONTEST_FIELD_DAY)?mcqfd:(ncontest==CONTEST_RTTY)?mcqru:(ncontest==CONTEST_WW_DIGI)?mcqww:(ncontest==CONTEST_HOUND)?mcq:
            (ncontest==CONTEST_ARRL_DIGI)?mcqtest:mcq;
        for(int i=0;i<AP_CALL_BITS;i++) llrz[i]=apmag*src[i];
        apmask[I3_BIT]=1;apmask[I3_BIT+1]=1;apmask[I3_BIT+2]=1; llrz[I3_BIT]=apmag*(-1); llrz[I3_BIT+1]=apmag*(-1); llrz[I3_BIT+2]=apmag*(+1);
    }
    if(iap==AP_MYCALL){
        if(ncontest==CONTEST_NONE||ncontest==CONTEST_NA_VHF||ncontest==CONTEST_WW_DIGI||ncontest==CONTEST_ARRL_DIGI){
            for(int i=0;i<AP_CALL_BITS;i++){apmask[i]=1; llrz[i]=apmag*apsym[i];}
            apmask[I3_BIT]=apmask[I3_BIT+1]=apmask[I3_BIT+2]=1; llrz[I3_BIT]=apmag*(-1);llrz[I3_BIT+1]=apmag*(-1);llrz[I3_BIT+2]=apmag*(+1);
        } else if(ncontest==CONTEST_EU_VHF){
            for(int i=0;i<CALL_BITS;i++){apmask[i]=1; llrz[i]=apmag*apsym[i];}
            apmask[N3_BIT]=apmask[N3_BIT+1]=apmask[N3_BIT+2]=1; llrz[N3_BIT]=apmag*(-1);llrz[N3_BIT+1]=apmag*(+1);llrz[N3_BIT+2]=apmag*(-1);
            apmask[I3_BIT]=apmask[I3_BIT+1]=apmask[I3_BIT+2]=1; llrz[I3_BIT]=apmag*(-1);llrz[I3_BIT+1]=apmag*(-1);llrz[I3_BIT+2]=apmag*(-1);
        } else if(ncontest==CONTEST_FIELD_DAY){
            for(int i=0;i<CALL_BITS;i++){apmask[i]=1; llrz[i]=apmag*apsym[i];}
            apmask[I3_BIT]=apmask[I3_BIT+1]=apmask[I3_BIT+2]=1; llrz[I3_BIT]=apmag*(-1);llrz[I3_BIT+1]=apmag*(-1);llrz[I3_BIT+2]=apmag*(-1);
        } else if(ncontest==CONTEST_RTTY){
            for(int i=1;i<=CALL_BITS;i++){apmask[i]=1; llrz[i]=apmag*apsym[i-1];}
            apmask[I3_BIT]=apmask[I3_BIT+1]=apmask[I3_BIT+2]=1; llrz[I3_BIT]=apmag*(-1);llrz[I3_BIT+1]=apmag*(+1);llrz[I3_BIT+2]=apmag*(+1);
        } else if(ncontest==CONTEST_HOUND){
            for(int i=CALL_BITS;i<2*CALL_BITS;i++){apmask[i]=1; llrz[i]=apmag*apsym[i-CALL_BITS];}
            for(int i=2*CALL_BITS;i<2*CALL_BITS+HASH10_BITS;i++){apmask[i]=1; llrz[i]=apmag*aph10[i-2*CALL_BITS];}
            apmask[N3_BIT]=apmask[N3_BIT+1]=apmask[N3_BIT+2]=apmask[I3_BIT]=apmask[I3_BIT+1]=apmask[I3_BIT+2]=1;
            llrz[N3_BIT]=apmag*(-1);llrz[N3_BIT+1]=apmag*(-1);llrz[N3_BIT+2]=apmag*(+1);llrz[I3_BIT]=apmag*(-1);llrz[I3_BIT+1]=apmag*(-1);llrz[I3_BIT+2]=apmag*(-1);
        }
    }
    if(iap==AP_BOTH_CALLS){
        if(ncontest==CONTEST_NONE||ncontest==CONTEST_NA_VHF||ncontest==CONTEST_EU_VHF||ncontest==CONTEST_WW_DIGI||ncontest==CONTEST_HOUND||ncontest==CONTEST_ARRL_DIGI){
            for(int i=0;i<NDATA;i++){apmask[i]=1; llrz[i]=apmag*apsym[i];}
            apmask[I3_BIT]=apmask[I3_BIT+1]=apmask[I3_BIT+2]=1; llrz[I3_BIT]=apmag*(-1);llrz[I3_BIT+1]=apmag*(-1);llrz[I3_BIT+2]=apmag*(+1);
        } else if(ncontest==CONTEST_FIELD_DAY){
            for(int i=0;i<2*CALL_BITS;i++) apmask[i]=1;
            for(int i=0;i<CALL_BITS;i++) llrz[i]=apmag*apsym[i];
            for(int i=CALL_BITS;i<2*CALL_BITS;i++) llrz[i]=apmag*apsym[i+1];   /* llrz(29:56)=apsym(30:57) */
            apmask[N3_BIT]=apmask[N3_BIT+1]=apmask[N3_BIT+2]=1; apmask[I3_BIT]=apmask[I3_BIT+1]=apmask[I3_BIT+2]=1;
            llrz[I3_BIT]=apmag*(-1);llrz[I3_BIT+1]=apmag*(-1);llrz[I3_BIT+2]=apmag*(-1);
        } else if(ncontest==CONTEST_RTTY){
            for(int i=1;i<=2*CALL_BITS;i++) apmask[i]=1;
            for(int i=1;i<=CALL_BITS;i++) llrz[i]=apmag*apsym[i-1];
            for(int i=AP_CALL_BITS;i<=2*CALL_BITS;i++) llrz[i]=apmag*apsym[i];    /* llrz(30:57)=apsym(30:57) */
            apmask[I3_BIT]=apmask[I3_BIT+1]=apmask[I3_BIT+2]=1; llrz[I3_BIT]=apmag*(-1);llrz[I3_BIT+1]=apmag*(+1);llrz[I3_BIT+2]=apmag*(+1);
        }
    }
    if(iap==AP_73 && ncontest==CONTEST_HOUND) return 0;
    if(iap==AP_RRR||iap==AP_73||iap==AP_RR73){
        for(int i=0;i<LDPC_N;i++) apmask[i]=0;
        if(ncontest<=CONTEST_WW_DIGI || (ncontest==CONTEST_HOUND&&iap==AP_RR73) || ncontest==CONTEST_ARRL_DIGI){
            for(int i=0;i<MSGBITS;i++) apmask[i]=1;
            for(int i=0;i<NDATA;i++) llrz[i]=apmag*apsym[i];
            if(iap==AP_RRR) for(int i=NDATA;i<MSGBITS;i++) llrz[i]=apmag*mrrr[i-NDATA];
            if(iap==AP_73) for(int i=NDATA;i<MSGBITS;i++) llrz[i]=apmag*m73[i-NDATA];
            if(iap==AP_RR73) for(int i=NDATA;i<MSGBITS;i++) llrz[i]=apmag*mrr73[i-NDATA];
        } else if(ncontest==CONTEST_HOUND && iap==AP_RRR){
            for(int i=0;i<CALL_BITS;i++){apmask[i]=1; llrz[i]=apmag*apsym[i];}
            for(int i=2*CALL_BITS;i<2*CALL_BITS+HASH10_BITS;i++){apmask[i]=1; llrz[i]=apmag*aph10[i-2*CALL_BITS];}
            apmask[N3_BIT]=apmask[N3_BIT+1]=apmask[N3_BIT+2]=apmask[I3_BIT]=apmask[I3_BIT+1]=apmask[I3_BIT+2]=1;
            llrz[N3_BIT]=apmag*(-1);llrz[N3_BIT+1]=apmag*(-1);llrz[N3_BIT+2]=apmag*(1);llrz[I3_BIT]=apmag*(-1);llrz[I3_BIT+1]=apmag*(-1);llrz[I3_BIT+2]=apmag*(-1);
        }
    }
    return 1;
}

/* Soft bits of the channel tracker, then the error correction. If that fails, what it has learnt about the bits
 * helps the tracker to tell the tones apart, and it tries again, unless the soft bits are hopeless. from: see decode174_91. */
static int track_and_decode(track_t *T, float *llr, const signed char *apmask, int from, int maxosd, signed char *cw, float *dmin, float *promise) {
    float known[NBIT_PAD] = {0}, learnt[NBIT_PAD];
    *promise = TRK_LEAST_ROUNDS;
    int nhard = decode174_91(llr, apmask, from, maxosd, TRK_LEAST_FIRST, cw, dmin, known, promise);
    if (nhard < 0 && *promise < TRK_LEAST_ROUNDS) return nhard;
    for (int r = 1; r <= TRK_ROUNDS && (nhard < 0 || nhard > MAX_HARD_ERRORS); r++) {       /* with that many errors it is no message */
        for (int i = 0; i < LDPC_N; i++) {
            float v = TRK_FEEDBACK*(known[i] - llr[i]);
            learnt[i] = v > TRK_FEEDBACK_MAX ? TRK_FEEDBACK_MAX : v < -TRK_FEEDBACK_MAX ? -TRK_FEEDBACK_MAX : v;
        }
        ft8_kern->track(T, 0, TRK_MODELS, NULL, learnt, llr);
        nhard = decode174_91(llr, apmask, from, r == TRK_ROUNDS ? maxosd : -1, TRK_LEAST_LAST, cw, dmin, known, NULL);
    }
    return nhard;
}

/* Known bits mean known tones, which help the tracker like the sync symbols do. */
static void use_known_bits(const demod_t *D, track_t *T, const signed char *apmask, float *llr) {
    float known[NBIT_PAD], out[NBIT_PAD], most = 0.0f;
    for (int i = 0; i < NBIT_PAD; i++) known[i] = i >= LDPC_N || !apmask[i] ? 0.0f : llr[i] > 0.0f ? TRK_KNOWN : -TRK_KNOWN;
    ft8_kern->track_prepare(D, NULL, NULL, 0, T);
    ft8_kern->track(T, 0, TRK_MODELS, NULL, known, out);
    for (int i = 0; i < LDPC_N; i++) if (fabsf(out[i]) > most) most = fabsf(out[i]);
    for (int i = 0; i < LDPC_N; i++) llr[i] = !apmask[i] ? out[i] : llr[i] > 0.0f ? most*AP_LLR_GAIN : -most*AP_LLR_GAIN;
}

/* Is this message a much better explanation of the recording than a random one? The error correction finds some codeword
 * near any soft bits if it searches long enough. Among 2^77 messages one is by chance better than the average by a
 * factor of 2^77, so a real one has to be better than that; by less if some bits were known (apmask). slack: a real
 * one between strong neighbours can miss that by a little. */
static int believable(const demod_t *D, const int *itone, const signed char *apmask, float slack, float share, track_t *T) {
    int unknown = 0;
    for (int i = 0; i < MSGBITS; i++) unknown += !apmask[i];
    ft8_kern->track_prepare(D, itone, NULL, 0, T);
    float message = ft8_kern->track(T, 0, TRK_MODELS, itone, NULL, NULL), any = ft8_kern->track(T, 0, TRK_MODELS, NULL, NULL, NULL);
    return message - any - (float)LN2*(float)unknown >= -slack - share*any;
}

/* The same for a decoder that has no tracker running */
static __attribute__((noinline)) int believable_alone(const demod_t *D, const int *itone, const signed char *apmask, float slack, float share) {
    ALIGNED_LOCAL(track_t, T, 1);
    return believable(D, itone, apmask, slack, share, T);
}

static int64_t number(const signed char *cw, int from, int bits) {
    int64_t v = 0; for (int i = 0; i < bits; i++) v = 2*v + cw[from+i];
    return v;
}

/* Kinds of message that stations hardly send, but random bits often are: in a standard message /R at a callsign, /P at
 * both, or R with a locator; the contest messages; and a callsign of the greatest length */
static int rare_kind(const signed char *cw, int i3, int n3) {
    if (i3 == I3_N3) return n3 == N3_FIELD_DAY || n3 == N3_FIELD_DAY_2 || n3 == N3_WSPR;
    if (i3 == I3_RTTY || i3 == I3_EU_VHF) return 1;
    if (i3 == I3_NONSTANDARD) {                         /* the callsign follows a hash; blanks can be on either side of it */
        const int64_t call = number(cw, HASH12_BITS, CALL58_BITS);
        return call >= CALL58_LONG && call % HASH_BASE;
    }
    if (i3 == I3_STANDARD ? cw[SUFFIX1_BIT] || cw[SUFFIX2_BIT] : cw[SUFFIX1_BIT] && cw[SUFFIX2_BIT]) return 1;
    return cw[ROGER_BIT] && number(cw, GRID4_BIT, GRID4_BITS) <= MAXGRID4;
}

/* from the power of signal and noise as a multiple of the noise's */
float snr_db(float ratio) {
    return DB_PER_BEL*log10f(ratio - 1.0f > SNR_RATIO_MIN ? ratio - 1.0f : SNR_RATIO_FLOOR) - SNR_BANDWIDTH_DB;
}

/* The error correction has found the codeword cw: is it a message? 1 yes, 0 no, -1 no, and other soft bits will not help.
 * What only depth 3 or a second try finds is checked more strictly. So is a free text, because any random bits are one. */
static int accept(const ft8b_env *E, const demod_t *D, track_t *T, const signed char *apmask, signed char *cw, noise_t noise, int second, ft8b_result *R) {
    if (R->nharderrors < 0 || R->nharderrors > MAX_HARD_ERRORS) return 0;
    int ones = 0; for (int i = 0; i < LDPC_N; i++) ones += cw[i];
    if (!ones) return 0;
    for (int i = 0; i < MSGBITS; i++) R->c77[i] = cw[i] ? '1' : '0';
    int n3 = 4*cw[N3_BIT] + 2*cw[N3_BIT+1] + cw[N3_BIT+2], i3 = 4*cw[I3_BIT] + 2*cw[I3_BIT+1] + cw[I3_BIT+2];
    if (i3 > I3_LAST || (i3 == I3_N3 && (n3 > N3_LAST || n3 == N3_UNUSED))) return 0;
    if (!unpack77_check(R->c77, E->ctx)) return 0;
    get_ft8_tones_from_77bits(cw, R->itone, E->ctx);
    const int rare = rare_kind(cw, i3, n3), free_text = i3 == I3_N3 && (n3 == N3_FREE_TEXT || n3 == N3_TELEMETRY);   /* any bits are one */
    if (R->nharderrors > (rare || free_text ? TRK_CHECK_ERRORS_RARE : TRK_CHECK_ERRORS)) {
        const float slack = rare ? -TRK_CHECK_LEAST_RARE : free_text ? -TRK_CHECK_LEAST_TEXT : TRK_CHECK_SLACK;
        const float share = rare || free_text ? 0.0f : TRK_CHECK_SHARE;
        if (E->track && !believable(D, R->itone, apmask, slack, share, T)) {
            ft8_kern->track_prepare(D, NULL, NULL, 0, T);               /* as it was */
            return 0;
        }
        if (!E->track && (rare || free_text || second || E->ndeep >= DEPTH_DEEP) && !believable_alone(D, R->itone, apmask, slack, share)) return 0;
    }
    float xsig = 0.0f, xnoi = 0.0f;
    for (int k = 0; k < NSYMBOLS; k++) { xsig += D->s2[k][R->itone[k]]; xnoi += D->s2[k][(R->itone[k]+NOISE_TONE_SHIFT)%NOISE_TONES]; }
    R->xsnr = snr_db(E->nagain ? xsig/xnoi : xsig/noise.printed/SNR_NOISE_SCALE);
    if (D->nsync <= NSYNC_WEAK && R->xsnr < SNR_MIN) {         /* too weak to be believed */
        if (E->nagain || snr_db(xsig/noise.least/SNR_NOISE_SCALE) < SNR_MIN) return -1;
        R->extra = 1;
    }
    if (R->xsnr < SNR_MIN) R->xsnr = SNR_MIN;
    return 1;
}

/* A message was found. One that only the lower noise level lets through is kept, but what else there is to try may find a better one. */
static int take(ft8b_result *R, ft8b_result *kept) {
    if (!R->extra) return 1;
    if (!kept->extra) *kept = *R;
    R->extra = 0;
    return 0;
}

/* A signal is there, but it did not decode. The best time and frequency for the sync symbols is not always the best for
 * the others: another signal, noise or fading may have moved it. So try again a little beside it. from: see decode174_91; only for the
 * tries that depth 2 makes, too. */
static int second_try(const ft8b_env *E, int start, float f1, noise_t noise, int from, int maxosd, demod_t *D, track_t *T, ft8b_result *R, ft8b_result *kept) {
    static const struct { signed char dt, df; } steps[SECOND_TRIES_DEEP] = SECOND_TRY_STEPS, tracker_steps[TRK_TRIES_DEEP] = TRK_TRY_STEPS;
    const int deep = E->ndeep >= DEPTH_DEEP, tries = E->track ? (deep ? TRK_TRIES_DEEP : TRK_TRIES) : deep ? SECOND_TRIES_DEEP : SECOND_TRIES;
    ALIGNED_FFT(re, NP2 + LANES); ALIGNED_FFT(im, NP2 + LANES);
    signed char apmask[LDPC_N], cw[LDPC_N]; float llr[NBIT_PAD];
    float promise;
    memset(apmask, 0, sizeof apmask); R->iaptype = 0;
    for (int i = 0, last = 0; i < tries; i++) {
        const int dt = E->track ? tracker_steps[i].dt : steps[i].dt, df = E->track ? tracker_steps[i].df : steps[i].df, at = start + dt;
        const float f = f1 + df*SECOND_TRY_HZ;
        if (i == 0 || df != last) downsample(E->S, f, re, im);
        last = df;
        ft8_kern->demod(re, im, at, D);
        if (D->nsync <= NSYNC_REJECT) continue;
        if (E->track) {
            ft8_kern->track_prepare(D, NULL, NULL, 0, T);
            if (ft8_kern->track(T, 0, TRK_MODELS, NULL, NULL, llr) < TRK_ALL) continue;
        }
        /* a small change of frequency only matters over 2 or 3 symbols */
        const int from = !E->track && df ? 1 : 0, to = E->track ? 1 : df ? SECOND_TRY_SETS : NLLR;
        for (int set = from; set < to; set++) {
            R->nharderrors = E->track ? track_and_decode(T, llr, apmask, i < TRK_TRIES ? from : 0, maxosd, cw, &R->dmin, &promise) : decode174_91(D->llr[set], apmask, 0, SECOND_TRY_OSD, OSD_ALWAYS, cw, &R->dmin, NULL, NULL);
            if (accept(E, D, T, apmask, cw, noise, 1, R) > 0) { R->f1 = f; R->xdt = (at - 1)*((float)NDOWN/FT8_FS); if (take(R, kept)) return 1; }
        }
    }
    return 0;
}

/* Noise of each tone relative to the mean, from the weakest of its powers: the signal is in it only now and then. */
static void uneven_noise(const demod_t *D, float *uneven) {
    static const int icos7[NCOSTAS] = COSTAS_ARRAY; double calm[NTONES], mean = 0.0;
    for (int t = 0; t < NTONES; t++) {
        float v[NSYMBOLS]; int order[NSYMBOLS], n = 0;
        for (int k = 0; k < NSYMBOLS; k++) {
            int c = k % ICOS2, sync = c < NCOSTAS && icos7[c] == t;
            if (!sync && D->s2[k][0] + D->s2[k][1] != 0.0f) v[n++] = D->s2[k][t];       /* 0: outside the recording */
        }
        rank_floats(v, n, order);
        int few = (int)(TRK_CALM*(float)n); calm[t] = 0.0;
        for (int i = 0; i < few; i++) calm[t] += v[order[i]-1];
        if (few) calm[t] /= few;
        mean += calm[t]/NTONES;
    }
    for (int t = 0; t < NTONES; t++) {
        uneven[t] = mean > 0.0 ? (float)(calm[t]/mean) : 1.0f;
        if (uneven[t] < TRK_UNEVEN_MIN) uneven[t] = TRK_UNEVEN_MIN;
    }
}

/* A signal is there, but it did not decode. Try again as if other stations were in the way: first with single tones that are
 * hit by them, then with different noise in each tone, then with both. */
static int try_with_interference(const ft8b_env *E, noise_t noise, int from, int maxosd, int first, int last, const demod_t *D, track_t *T, ft8b_result *R, ft8b_result *kept) {
    signed char apmask[LDPC_N], cw[LDPC_N]; float llr[NBIT_PAD], uneven[NTONES], promise;
    memset(apmask, 0, sizeof apmask); R->iaptype = 0;
    uneven_noise(D, uneven);
    static const struct { signed char hit, uneven; } modes[] = {{1,0}, {0,1}, {1,1}};
    for (int m = first; m <= last; m++) {
        ft8_kern->track_prepare(D, NULL, modes[m].uneven ? uneven : NULL, modes[m].hit, T);
        if (ft8_kern->track(T, 0, TRK_MODELS, NULL, NULL, llr) < TRK_ALL) continue;
        R->nharderrors = track_and_decode(T, llr, apmask, from, maxosd, cw, &R->dmin, &promise);
        if (accept(E, D, T, apmask, cw, noise, 1, R) > 0 && take(R, kept)) return 1;
    }
    return 0;
}

void ft8b(const ft8b_env *E, float f1, float xdt, noise_t noise, int again, ft8b_result *R) {
    const ft8_state *S = E->S;
    const float fs2 = (float)FT8_FS/NDOWN, dt2 = 1.0f/fs2;
    ALIGNED_FFT(re, NP2 + LANES); ALIGNED_FFT(im, NP2 + LANES);
    memset(R, 0, sizeof *R);
    memset(R->msg37, ' ', MSGLEN);
    R->xsnr = SNR_NONE; R->tried = TRY_FAIL;

    /* time within +-50 ms, then frequency within +-2.5 Hz */
    downsample(S, f1, re, im);
    int i0 = (int)floorf((xdt + NOMINAL_START)*fs2 + 0.5f), ibest = 0, fbest = NDELF/2;
    float smax = 0.0f;
    for (int i = i0-TIME_SEARCH; i <= i0+TIME_SEARCH; i++) { float s = ft8_kern->sync_power(re, im, i, NDELF/2); if (s > smax) { smax = s; ibest = i; } }
    smax = 0.0f;
    for (int f = 0; f < NDELF; f++) { float s = ft8_kern->sync_power(re, im, ibest, f); if (s > smax) { smax = s; fbest = f; } }
    if (fbest != NDELF/2) { f1 = f1 + (fbest - NDELF/2)*FREQ_STEP; downsample(S, f1, re, im); }
    /* time again, within +-20 ms */
    smax = NEGH; int at = ibest;
    for (int i = ibest-TIME_REFINE; i <= ibest+TIME_REFINE; i++) { float s = ft8_kern->sync_power(re, im, i, NDELF/2); if (s > smax) { smax = s; at = i; } }
    ibest = at; xdt = (ibest - 1)*dt2;
    R->f1 = f1; R->xdt = xdt;

    demod_t D;
    ft8_kern->demod(re, im, ibest, &D);
    if (D.nsync <= NSYNC_REJECT) { R->tried = TRY_SYNC_FAIL; return; }

    int nap = 0, first = 0;
    /* With the tracker: LLRs from 1 symbol, which are enough for strong signals, so OSD is left out, then its own (number TRK_LLR). The
     * rest finds few more, so depth 2 leaves it out, and depth 3 only tries it if the tracker's promise much. */
    static const signed char order[NLLR+1] = {0, TRK_LLR, 1, 2, 3};
    const int nllr = !E->track ? NLLR : E->ndeep >= DEPTH_DEEP ? NLLR+1 : 2;
    if (ft8b_known_bits(E)) { nap = E->lapcqonly ? 1 : nappasses[E->nQSOProgress]; R->tried = 0; }
    float tracked[NBIT_PAD]; ALIGNED_LOCAL(track_t, T, E->track ? 1 : 0);
    if (E->track) {                                            /* is there a signal at all? */
        int none = ft8_kern->track_quick(&D) < TRK_QUICK;
        if (!none) { ft8_kern->track_prepare(&D, NULL, NULL, 0, T); none = ft8_kern->track(T, TRK_FAST, TRK_FAST+1, NULL, NULL, NULL) < TRK_FIRST; }
        if (!none) none = ft8_kern->track(T, 0, TRK_MODELS, NULL, NULL, tracked) < TRK_ALL;
        if (none && fabsf(f1 - (float)E->nfqso) > QSO_NEAR) { R->tried = TRY_SYNC_FAIL; return; }
        if (none && !nap) return;                              /* TRY_FAIL: near the QSO, known bits may still help later */
        if (none) {                                            /*   ... or now */
            ft8_kern->track_prepare(&D, NULL, NULL, 0, T); ft8_kern->track(T, 0, TRK_MODELS, NULL, NULL, tracked); first = nllr;
        }
    }
    int maxosd = E->ndeep == DEPTH_FAST ? -1 : E->track ? (E->ndeep >= DEPTH_DEEP ? OSD_MAX_TRIES : TRK_OSD_TRIES) : E->ndeep == DEPTH_NORMAL ? 0 : OSD_TRIES_DEEP;
    const int from = again && maxosd > TRK_OSD_TRIES ? TRK_OSD_TRIES : 0;   /* these have failed in an earlier pass */
    signed char apmask[LDPC_N], cw[LDPC_N]; float llrz[NBIT_PAD], promise = 0.0f;
    for (int ipass = first; ipass < nllr + nap; ipass++) {            /* LLRs from 1, 2, 3 symbols; ratio form; AP */
        const int set = ipass >= nllr ? -1 : E->track ? order[ipass] : ipass;
        const float *llr = set >= 0 && set < NLLR ? D.llr[set] : llrz;
        if (E->track && set > 0 && set < TRK_LLR && promise < TRK_LEAST_OTHERS) continue;
        R->iaptype = 0;
        if (ipass < nllr) memset(apmask, 0, sizeof apmask);
        else if (!apply_ap(E, ipass - nllr, f1, E->track ? tracked : D.llr[0], llrz, apmask, &R->iaptype)) continue;
        else if (E->track) use_known_bits(&D, T, apmask, llrz);
        if (set == TRK_LLR) { memcpy(llrz, tracked, sizeof llrz); R->nharderrors = track_and_decode(T, llrz, apmask, from, maxosd, cw, &R->dmin, &promise); }
        else R->nharderrors = decode174_91(llr, apmask, 0, E->track && set == 0 ? -1 : maxosd, OSD_ALWAYS, cw, &R->dmin, NULL, NULL);
        const int is_message = accept(E, &D, T, apmask, cw, noise, 0, R);
        if (is_message) { R->tried = 0; R->ok = is_message > 0; return; }
    }
    /* the tracker has told that there is a signal; without it, enough sync symbols have to be right */
    if (E->ndeep == DEPTH_FAST || (E->track ? first : D.nsync < NSYNC_SECOND_TRY)) return;
    ft8b_result kept; kept.extra = 0;
    if (E->track && try_with_interference(E, noise, from, maxosd, 0, 1, &D, T, R, &kept)) { R->tried = 0; R->ok = 1; return; }
    if (second_try(E, ibest, f1, noise, from, maxosd, &D, T, R, &kept)) { R->tried = 0; R->ok = 1; return; }
    if (kept.extra) { *R = kept; R->ok = 1; return; }
    if (!E->track) return;
    ft8_kern->demod(re, im, ibest, &D);                         /* as it was before the second tries */
    R->f1 = f1; R->xdt = xdt;
    if (try_with_interference(E, noise, from, maxosd, 2, 2, &D, T, R, &kept)) R->ok = R->extra = 1;
    else if (kept.extra) { *R = kept; R->ok = 1; }
}
