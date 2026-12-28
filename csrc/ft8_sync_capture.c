/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* ft8_sync_capture.c — see ft8_sync_capture.h */
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "ft8_sync_capture.h"

static int    sy_on = 0, sy_have = 0, sy_n = 0, sy_ia = 0, sy_ib = 0;
static int    sy_stage = -1;    /* highest nzhsym captured so far */
static float  sy_df = 0.0f, sy_min = 0.0f;
static float *sy_red = NULL;

void ft8_sync_capture_enable(int on) { sy_on = on; sy_have = 0; sy_stage = -1; }

void ft8_sync_publish(const float *red, int nbin, int ia, int ib,
                      float df, float syncmin, int nzhsym) {
    /* FIRST call of a decode wins. Measured, not assumed -- and the first
     * attempt at this was wrong in a way worth recording.
     *
     * decode_ft8 drives three stages (nzhsym 41/47/50). I changed this to "first
     * call of the HIGHEST stage", reasoning that stage 50 sees the full 15 s and
     * so should match the waterfall. It appeared to make no difference, and I
     * wrote that off as "only stage 41 reaches the capture". It was actually a
     * compiler warning I ignored: sync8's nzhsym is an int*, and passing the
     * POINTER made every stage compare as a huge number, so the first call always
     * won. Fixing the dereference finally ran the intended rule, and it is worse:
     *
     *   stage 41 (first call)   max 39.6, decodes 1.5x-4.0x above the median
     *                           floor, 5 of 8 clear syncmin.
     *   stage 50 (highest)      max 5.9, decodes 1.2x-1.7x, 1 of 8 clears.
     *
     * Because stage 47 SUBTRACTS its early decodes into dd before stage 50 runs,
     * so by then the strong signals are gone from the data. The short early view
     * is the only one that still contains everything.
     *
     * nzhsym is kept and reported as sync_stage, so a client can say which stage
     * the curve came from rather than having to know this. */
    if (!sy_on || sy_have) return;
    float *copy = (float *)malloc(sizeof(float) * (size_t)nbin);
    if (!copy) return;                                /* diagnostic only: fail quietly */
    memcpy(copy, red, sizeof(float) * (size_t)nbin);
    free(sy_red);
    sy_red = copy; sy_n = nbin; sy_ia = ia; sy_ib = ib;
    sy_df = df; sy_min = syncmin; sy_have = 1; sy_stage = nzhsym;
}

/* Which nzhsym stage the captured curve came from (41/47/50), or -1. */
int ft8_sync_stage(void) { return sy_stage; }

int ft8_sync_get(const float **red, int *ia, int *ib, float *df, float *syncmin) {
    if (!sy_have) return 0;
    *red = sy_red; *ia = sy_ia; *ib = sy_ib; *df = sy_df; *syncmin = sy_min;
    return sy_n;
}
