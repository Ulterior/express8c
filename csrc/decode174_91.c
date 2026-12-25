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

/* Returns the number of hard errors corrected, or -1. cw: the codeword (its
 * first 77 bits are the message); dmin: weight of the corrected bits. learnt, if not
 * NULL: the LLRs of round BP_LEARNT, if belief propagation got that far. */
int decode174_91(const float *llr, const signed char *apmask, int maxosd, signed char *cw, float *dmin, float *learnt) {
    float zsave[OSD_MAX_TRIES][NBIT_PAD];
    int nhard;
    if (maxosd > OSD_MAX_TRIES) maxosd = OSD_MAX_TRIES;
    *dmin = 0.0f;
    if (ft8_kern->bp(llr, apmask, maxosd > 0 ? maxosd : 0, zsave, cw, learnt)) {
        nhard = 0;
        for (int i = 0; i < LDPC_N; i++) if ((2*cw[i]-1)*llr[i] < 0.0f) nhard++;
    } else {
        int nosd = maxosd > 0 ? maxosd : maxosd + 1;
        if (maxosd == 0) memcpy(zsave[0], llr, sizeof(float)*LDPC_N);
        nhard = -1;
        for (int i = 0; i < nosd && nhard <= 0; i++) { float d; ft8_kern->osd(zsave[i], apmask, cw, &nhard, &d); }
        if (nhard <= 0) return -1;
    }
    float d = 0.0f;
    for (int i = 0; i < LDPC_N; i++) if ((llr[i] >= 0.0f) != cw[i]) d += fabsf(llr[i]);
    *dmin = d;
    return nhard;
}
