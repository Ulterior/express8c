/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* decode174_91.c -- hybrid belief-propagation / ordered-statistics decoder for
 * the (174,91) code. Kernels: bp and osd in kernels_impl.h.
 *
 * maxosd < 0: belief propagation only.  = 0: then one OSD attempt on the channel
 * LLRs.  > 0: OSD on the LLR sums saved in the first maxosd iterations. */
#include <math.h>
#include <string.h>
#include "../ft8_constants.h"
#include "kernels.h"
#include "tables.h"

/* the information in all soft bits together, in bits: 1 for a bit that is certain, 0 for one that may be anything */
static float information(const float *llr) {
    const float *table = ft8_tab.information; float sum = 0.0f;
    for (int i = 0; i < LDPC_N; i++) {
        float at = fabsf(llr[i])*INFO_STEPS;
        if (!(at < INFO_SIZE)) { sum += 1.0f; continue; }
        int k = (int)at; sum += table[k] + (at - (float)k)*(table[k+1] - table[k]);
    }
    return sum;
}

/* Returns the number of hard errors corrected, or DECODE_FAILED. cw: the codeword (its first 77 bits are the message);
 * dmin: weight of the corrected bits. learnt, if not NULL: the LLRs of round BP_LEARNT, if belief propagation got that far.
 * OSD takes most of the time. It is left out if the soft bits promise less than least: their information, less the fewest failed
 * checks of BP. promise, if not NULL, gets that value if BP failed and there is a limit. All but the first of its attempts need still
 * more, OSD_LEAST_MORE. from: leave out this many attempts, which have failed on the same soft bits before. */
int decode174_91(const float *llr, const signed char *apmask, int from, int maxosd, float least, signed char *cw, float *dmin, float *learnt, float *promise) {
    float zsave[OSD_MAX_TRIES][NBIT_PAD];
    int nhard, fewest; float hope = 0.0f;
    if (maxosd > OSD_MAX_TRIES) maxosd = OSD_MAX_TRIES;
    *dmin = 0.0f;
    if (ft8_kern->bp(llr, apmask, maxosd > 0 ? maxosd : 0, zsave, cw, learnt, &fewest)) {
        nhard = 0;
        for (int i = 0; i < LDPC_N; i++) if ((2*cw[i]-1)*llr[i] < 0.0f) nhard++;
    } else {
        if (maxosd < 0) return DECODE_FAILED;
        if (least > OSD_ALWAYS) {
            hope = information(llr) - (float)fewest;
            if (promise) *promise = hope;
            if (hope < least) return DECODE_FAILED;
        }
        int nosd = maxosd > 0 ? maxosd : 1;
        if (maxosd == 0) memcpy(zsave[0], llr, sizeof(float)*LDPC_N);
        nhard = -1;
        for (int i = from; i < nosd && nhard <= 0; i++) {
            if (i && least > OSD_ALWAYS && hope < OSD_LEAST_MORE) break;
            float d; ft8_kern->osd(zsave[i], apmask, cw, &nhard, &d);
        }
        if (nhard <= 0) return DECODE_FAILED;
    }
    float d = 0.0f;
    for (int i = 0; i < LDPC_N; i++) if ((llr[i] >= 0.0f) != cw[i]) d += fabsf(llr[i]);
    *dmin = d;
    return nhard;
}
