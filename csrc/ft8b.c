/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* ft8b.c -- demodulate and decode one candidate.
 *
 * Runs on several threads at once: it only reads the shared state, and writes
 * its result. */
#include <math.h>
#include <string.h>
#include "../ft8_constants.h"
#include "state.h"
#include "fft.h"
#include "ft8b.h"
extern int  decode174_91(const float *llr, const signed char *apmask, int maxosd, signed char *cw, float *dmin);
extern void get_ft8_tones_from_77bits(signed char *msgbits, int *itone, void *ctx);
extern int  unpack77_check(char *c77, void *ctx);
extern void *ctx_ft8b_mcq(void*),*ctx_ft8b_mcqru(void*),*ctx_ft8b_mcqfd(void*),*ctx_ft8b_mcqtest(void*),
            *ctx_ft8b_mcqww(void*),*ctx_ft8b_mrrr(void*),*ctx_ft8b_m73(void*),*ctx_ft8b_mrr73(void*),
            *ctx_pjt_mycall13(void*),*ctx_pjt_dxcall13(void*);

static const signed char nappasses[QSO_STATES] = AP_PASSES;         /* AP passes for each QSO state... */
static const signed char naptypes[QSO_STATES][AP_MAX_PASSES] = {
    {AP_CQ,AP_MYCALL,0,0}, {AP_MYCALL,AP_BOTH_CALLS,0,0}, {AP_MYCALL,AP_BOTH_CALLS,0,0},
    {AP_BOTH_CALLS,AP_RRR,AP_73,AP_RR73}, {AP_BOTH_CALLS,AP_RRR,AP_73,AP_RR73}, {AP_BOTH_CALLS,AP_CQ,AP_MYCALL,0}};   /* ...and their types */

/* Hand the callsigns to the message unpacker. Called once before the threads start. */
void ft8b_prepare(const ft8b_env *E) {
    char *dx = ctx_pjt_dxcall13(E->ctx), *my = ctx_pjt_mycall13(E->ctx);
    memcpy(dx, E->hiscall12, CALLLEN); dx[CALLLEN] = ' ';
    memcpy(my, E->mycall12, CALLLEN);  my[CALLLEN] = ' ';
}

/* Cut the band f0-1.5 .. f0+8.5 tones out of the spectrum of the recording, move
 * f0 to zero and transform back: 2812 complex samples at 200 S/s, split into re
 * and im. */
static void downsample(const ft8_state *S, float f0, float *re, float *im) {
    ALIGNED_FFT(c, 2*NFFT_DS); ALIGNED_FFT(out, 2*NFFT_DS);
    const float df = (float)FT8_FS/DS_NFFT1, baud = FT8_BAUD, *xr = S->xr[S->cur], *xi = S->xi[S->cur], *taper = ft8_tab.taper;
    int i0 = (int)floorf(f0/df + 0.5f), it = (int)floorf((f0 + BAND_ABOVE*baud)/df + 0.5f), ib = (int)floorf((f0 - BAND_BELOW*baud)/df + 0.5f);
    int k = it - ib + 1, neg = i0 - ib;                        /* the first neg bins are negative frequencies */
    memset(c + 2*(k - neg), 0, sizeof(float)*2*(NFFT_DS - k));
    for (int part = 0; part < 2; part++) {
        int q0 = part ? neg : 0, q1 = part ? k : neg; float *d = c + 2*(part ? -neg : NFFT_DS - neg);
        for (int q = q0; q < q1; q++) { d[2*q] = xr[ib+q]; d[2*q+1] = xi[ib+q]; }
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
    const int iap = E->lapcqonly ? AP_CQ : naptypes[E->nQSOProgress][n];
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

void ft8b(const ft8b_env *E, float f1, float xdt, float xbase, ft8b_result *R) {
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

    int nap = 0;
    if (E->nzhsym >= STAGE_FULL && (E->lapon || E->ncontest == CONTEST_HOUND)) { nap = E->lapcqonly ? 1 : nappasses[E->nQSOProgress]; R->tried = 0; }
    int maxosd = E->ndeep == DEPTH_FAST ? -1 : E->ndeep == DEPTH_NORMAL ? 0 : OSD_TRIES_DEEP;
    signed char apmask[LDPC_N], cw[LDPC_N]; float llrz[NBIT_PAD];
    for (int ipass = 0; ipass < NLLR + nap; ipass++) {            /* LLRs from 1, 2, 3 symbols; ratio form; AP */
        const float *llr = D.llr[ipass & (NLLR-1)];
        R->iaptype = 0;
        if (ipass < NLLR) memset(apmask, 0, sizeof apmask);
        else { if (!apply_ap(E, ipass - NLLR, f1, D.llr[0], llrz, apmask, &R->iaptype)) continue; llr = llrz; }
        R->nharderrors = decode174_91(llr, apmask, maxosd, cw, &R->dmin);
        if (R->nharderrors < 0 || R->nharderrors > MAX_HARD_ERRORS) continue;
        int ones = 0; for (int i = 0; i < LDPC_N; i++) ones += cw[i];
        if (!ones) continue;
        for (int i = 0; i < MSGBITS; i++) R->c77[i] = cw[i] ? '1' : '0';
        int n3 = 4*cw[N3_BIT] + 2*cw[N3_BIT+1] + cw[N3_BIT+2], i3 = 4*cw[I3_BIT] + 2*cw[I3_BIT+1] + cw[I3_BIT+2];
        if (i3 > I3_LAST || (i3 == I3_N3 && (n3 > N3_LAST || n3 == N3_UNUSED))) continue;
        if (!unpack77_check(R->c77, E->ctx)) continue;
        get_ft8_tones_from_77bits(cw, R->itone, E->ctx);
        float xsig = 0.0f, xnoi = 0.0f;
        for (int k = 0; k < NSYMBOLS; k++) { xsig += D.s2[k][R->itone[k]]; xnoi += D.s2[k][(R->itone[k]+NOISE_TONE_SHIFT)%NOISE_TONES]; }
        float arg = E->nagain ? xsig/xnoi - 1.0f : xsig/xbase/SNR_NOISE_SCALE - 1.0f;
        R->xsnr = DB_PER_BEL*log10f(arg > SNR_RATIO_MIN ? arg : SNR_RATIO_FLOOR) - SNR_BANDWIDTH_DB;
        R->tried = 0;
        if (D.nsync <= NSYNC_WEAK && R->xsnr < SNR_MIN) return;         /* too weak to be believed */
        if (R->xsnr < SNR_MIN) R->xsnr = SNR_MIN;
        R->ok = 1;
        return;
    }
}
