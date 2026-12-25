/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
#include <math.h>
#include <stdlib.h>
#include "../ft8_constants.h"
/* The npct-th percentile of x; port of WSJT-X pctile. */
extern void rank_floats(const float *v, int n, int *order);
void pctile(float *x, int *nptsp, int *npctp, float *xpct) {
    int npts = *nptsp, npct = *npctp;
    *xpct = 0.0f;
    if (npts < 1) return;
    int *order = malloc(sizeof(int) * npts);
    if (!order) abort();
    rank_floats(x, npts, order);
    float v = (npts * PERCENT) * npct;
    int j = (int)(v >= 0.0f ? floorf(v + 0.5f) : ceilf(v - 0.5f));  /* round to nearest */
    if (j < 1) j = 1;
    if (j > npts) j = npts;
    *xpct = x[order[j - 1] - 1];
    free(order);
}
