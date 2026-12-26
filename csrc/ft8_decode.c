/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* ft8_decode.c -- decode one 15 s recording.
 *
 * Called for nzhsym = 41, 47 and 50 in turn (only 50 at depth 1), like jt9 while
 * the audio is coming in: decode; subtract those signals from fresh audio;
 * decode what is left. Each stage makes up to 3 passes of
 *     sync8  ->  ft8b on every candidate  ->  subtract the signals found.
 * A second round of 47 and 50 is optional. It starts again from the decodes of
 * stage 41, subtracts them with the corrected time refinement (subtractft8.c), and
 * reports only messages that the first round did not. The first round is not
 * affected by it, so nothing it decodes can be lost.
 * With the channel tracker (track) stage 50 runs once more after the others, in
 * the same way: everything found so far is taken out of fresh audio, with the
 * corrected time refinement, and the tracker looks at what is left.
 *
 * All candidates of a pass see the same audio, so they run in parallel. Their
 * results are then used in candidate order, so the output does not depend on
 * the number of threads. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "../ft8_constants.h"
#include "state.h"
#include "ft8b.h"
#include "pool.h"
extern void ft8apset(char*,char*,int*,int*,int*,void*,size_t,size_t);
extern void subtractft8(ft8_state *S, const int *itone, float f0, float dt, int refine);
extern int  sync8(ft8_state *S, int *nfa, int *nfb, float syncmin, int nfqso, int maxcand, int nzhsym, float *candidate, float *sbase);
extern void unpack77_w(char *c77, int nrx, char *msg, int *success, void *ctx);
extern void *ctx_fd_itone_save(void*),*ctx_fd_f1_save(void*),*ctx_fd_lsubtracted(void*),*ctx_fd_allmessages(void*),
            *ctx_fd_xdt_save(void*),*ctx_fd_ndec_early(void*);

typedef void (*cbt)(void*,float*,int*,float*,float*,char*,int*,float*,size_t);

typedef struct { const ft8b_env *E; const float *cand, *sbase; ft8b_result *R; const int *todo; } pass_t;
static float baseline_at(const float *sbase, float f) {
    return powf(DB_PER_BEL, BEL_PER_DB*(sbase[(int)floorf(f/FT8_DF + 0.5f) - 1] - BASE_REF_DB));
}
static void candidate_task(void *arg, int t) {
    pass_t *P = arg; int c = P->todo[t]; const float *q = P->cand + CAND_FIELDS*c;
    ft8b(P->E, q[0], q[1], baseline_at(P->sbase, q[0]), &P->R[c]);
}
static void load(float *dd, const short *iwave, int from) { for (int i = from; i < NMAX; i++) dd[i] = (float)iwave[i]; }

/* has the end of a signal arrived by stage 47? */
static int early(float xdt) { return xdt - NOMINAL_START < EARLY_MAX_DT; }

/* mycall12/hiscall12 are blank-padded, NOT NUL-terminated (CALLLEN wide). */
void ft8_decode_run(cbt callback, void *ctx, short *iwave,
                    int nQSOProgress, int nfqso, int nftx, int nutc,
                    int nfa, int nfb, int nzhsym, int ndepth, float emedelay,
                    int ncontest, int nagain, int lft8apon, int lapcqonly,
                    int napwid, char *mycall12, char *hiscall12, int second_round, int track) {
    (void)nutc;
    ft8_state *S = ctx_state(ctx);
    const int more = second_round || track;                    /* only messages that are not known yet */
    S->refine_fix = more;
    const int refine_early = ndepth > DEPTH_NORMAL;            /* refine the time of early decodes, too */
    float *dd = S->dd, *dd1 = S->dd1, *f1_save = ctx_fd_f1_save(ctx), *xdt_save = ctx_fd_xdt_save(ctx);
    int *itone_save = ctx_fd_itone_save(ctx), *subtracted = ctx_fd_lsubtracted(ctx), *ndec_early = ctx_fd_ndec_early(ctx);
    char *messages = ctx_fd_allmessages(ctx);
    if (ndepth == DEPTH_FAST && nzhsym < STAGE_FULL) { *ndec_early = 0; return; }
    if (second_round) {                                        /* would it do anything differently? */
        int differs = 0;                                       /* it does if a signal is refined: see below */
        for (int i = 0; i < S->nearly; i++) differs |= refine_early || !early(xdt_save[i]);
        if (ndepth == DEPTH_FAST || nagain || !differs) return;
        *ndec_early = S->nearly;
        if (nzhsym == STAGE_MIDDLE && !refine_early) return;               /* no refinement at this stage: dd1 is still right */
    }

    if (track) {
        load(dd, iwave, 0);
        for (int i = 0; i < S->nfound; i++) subtractft8(S, itone_save + i*NSYMBOLS, f1_save[i], xdt_save[i], 1);
    }
    if (nzhsym == STAGE_EARLY || ndepth == DEPTH_FAST || nagain) load(dd, iwave, 0);
    if (nzhsym == STAGE_EARLY || ndepth == DEPTH_FAST || nagain) state_new_audio(S);
    if (nzhsym == STAGE_EARLY) memset(messages, ' ', MAXDECODES*MSGLEN);
    int ndecodes = nzhsym == STAGE_EARLY ? 0 : *ndec_early;

    if (nzhsym == STAGE_MIDDLE) {                                        /* take the early decodes out of fresh audio */
        /* the first nclean are out already, unless stage 41 refined nothing but we should */
        int first = refine_early ? 0 : S->nclean;
        if (refine_early) load(dd, iwave, 0);
        else if (S->diverged) memcpy(dd, dd1, sizeof(float)*NMAX);
        for (int i = 0; i < ndecodes; i++) {
            subtracted[i] = early(xdt_save[i]);
            if (subtracted[i] && i >= first) subtractft8(S, itone_save + i*NSYMBOLS, f1_save[i], xdt_save[i], refine_early);
        }
        memcpy(dd1, dd, sizeof(float)*NMAX);
        return;
    }
    if (nzhsym == STAGE_FULL && *ndec_early >= 1 && !nagain) {         /* continue from there, with the end as received */
        int n = STAGE_MIDDLE*STAGE_SAMPLES;
        memcpy(dd, dd1, sizeof(float)*n); load(dd, iwave, n);
        for (int i = 0; i < ndecodes; i++) if (!subtracted[i]) subtractft8(S, itone_save + i*NSYMBOLS, f1_save[i], xdt_save[i], 1);
    }
    /* the messages this round has found; ndecodes counts those of all rounds */
    unsigned char mine[MAXDECODES]; int found = ndecodes;
    memset(mine, 0, sizeof mine); memset(mine, 1, (size_t)found);
    if (more) ndecodes = S->nfound;
    int ifa = nfa, ifb = nfb;
    if (nzhsym == STAGE_FULL && nagain) { ifa = nfqso - AGAIN_NEAR; ifb = nfqso + AGAIN_NEAR; }

    int apsym[NDATA], aph10[HASH10_BITS];
    ft8apset(mycall12, hiscall12, &ncontest, apsym, aph10, ctx, CALLLEN, CALLLEN);
    ft8b_env E = {S, ctx, nQSOProgress, nfqso, nftx, 0, nzhsym, lft8apon, lapcqonly, napwid, nagain, ncontest, track, mycall12, hiscall12, apsym, aph10};
    ft8b_prepare(&E);
    const float syncmin = track ? SYNCMIN_TRACK : nzhsym == STAGE_EARLY ? SYNCMIN_EARLY : ndepth <= DEPTH_NORMAL ? SYNCMIN_NORMAL : SYNCMIN_DEEP;
    const int npass = ndepth == DEPTH_FAST ? PASSES_FAST : PASSES_FULL;
    ft8b_result *R = malloc(sizeof *R * MAXCAND);
    float sbase[NH_SPEC], cand[CAND_FIELDS*MAXCAND]; int todo[MAXCAND];
    if (!R) abort();
    int n2 = 0;
    for (int ipass = 1; ipass <= npass; ipass++) {
        if (ipass == 2) n2 = found;                            /* pass 2 needs a decode so far, pass 3 one from pass 2 */
        if ((ipass == 2 && found == 0) || (ipass == PASSES_FULL && found == n2)) break;
        E.ndeep = ipass == 1 && ndepth == DEPTH_DEEP ? DEPTH_NORMAL : ndepth;
        const int method = track ? TRIED_TRACKER + E.ndeep : E.ndeep;           /* what a failed candidate was tried with */
        int ncand = sync8(S, &ifa, &ifb, syncmin, nfqso, MAXCAND, nzhsym, cand, sbase), ntodo = 0;
        for (int c = 0; c < ncand; c++) {
            const tried_t *t = state_find(S, cand[CAND_FIELDS*c], cand[CAND_FIELDS*c+1], method, ft8b_known_bits(&E));
            if (t) { R[c].ok = 0; R[c].tried = 0; } else todo[ntodo++] = c;
        }
        pass_t P = {&E, cand, sbase, R, todo};
        ft8_parallel(candidate_task, &P, ntodo);

        for (int c = 0; c < ncand; c++) {
            ft8b_result *r = &R[c]; float *q = cand + CAND_FIELDS*c;
            if (!r->ok) { if (r->tried) state_record(S, q[0], q[1], method, r->tried); continue; }
            int success; unpack77_w(r->c77, 1, r->msg37, &success, ctx);
            float xdt = r->xdt - NOMINAL_START, hd = r->nharderrors + r->dmin;
            int nsnr = r->xsnr < 0 ? (int)ceilf(r->xsnr - 0.5f) : (int)floorf(r->xsnr + 0.5f);
            int dupe = 0, i;
            /* in a later round a <...> may read differently, so compare the message bits (tones) too */
            for (i = 0; i < ndecodes && !dupe; i++) dupe = memcmp(r->msg37, messages + i*MSGLEN, MSGLEN) == 0
                || (more && memcmp(r->itone, itone_save + i*NSYMBOLS, sizeof(int)*NSYMBOLS) == 0);
            if (dupe) { if (!mine[i-1]) { mine[i-1] = 1; found++; } }
            else if (ndecodes < MAXDECODES) {
                mine[ndecodes] = 1; found++;
                memcpy(messages + ndecodes*MSGLEN, r->msg37, MSGLEN);
                memcpy(itone_save + ndecodes*NSYMBOLS, r->itone, sizeof(int)*NSYMBOLS);
                f1_save[ndecodes] = r->f1; xdt_save[ndecodes] = xdt + NOMINAL_START;
                ndecodes++;
                float qual = 1.0f - hd/QUAL_SCALE, xdtc = emedelay != 0.0f ? xdt + EME_DELAY : xdt;
                if (callback) callback(NULL, &q[2], &nsnr, &xdtc, &r->f1, r->msg37, &r->iaptype, &qual, MSGLEN);
            }
            /* keep dd1 for stage 47 (see state.h). xdt_save went through a rounding,
             * so make sure it selects the same sample */
            if (nzhsym == STAGE_EARLY && !S->diverged) {
                if (!dupe && S->nclean == ndecodes - 1 && early(xdt_save[ndecodes-1])
                    && (int)(xdt_save[ndecodes-1]*(float)FT8_FS + 1.0f) == (int)(r->xdt*(float)FT8_FS + 1.0f)) S->nclean++;
                else { memcpy(dd1, dd, sizeof(float)*NMAX); S->diverged = 1; }
            }
            subtractft8(S, r->itone, r->f1, r->xdt, 0);
        }
    }
    free(R);
    if (nzhsym == STAGE_EARLY) S->nearly = ndecodes;
    if (nzhsym == STAGE_FULL) S->nfound = ndecodes;
    *ndec_early = nzhsym < STAGE_FULL ? ndecodes : 0;
}
