/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
#include <math.h>
#include <stdlib.h>
#include "../ft8_constants.h"
/* Fit a baseline to the FT8 spectrum; port of WSJT-X baseline. */
extern void pctile(float *, int *, int *, float *);
extern void fit_curve(const double *x, const double *y, int n, double first, int count, double *curve);
static int nint_d(double v){ return v >= 0.0 ? (int)floor(v + 0.5) : (int)ceil(v - 0.5); }
void baseline(float *s0, int *nfap, int *nfbp, float *sbase0) {
    float *s = s0 - 1;          /* s(1..NH_SPEC) */
    float *sbase = sbase0 - 1;  /* sbase(1..NH_SPEC) */
    int nfa = *nfap, nfb = *nfbp;
    int nseg = BASE_SEGMENTS, npct = BASE_PERCENTILE;
    double df = (double)FT8_FS / NFFT_SPEC;      /* = FT8_DF = 3.125 Hz */
    int ia = nint_d(nfa / df); if (ia < 1) ia = 1;   /* at least 1 */
    int ib = nint_d(nfb / df);
    for (int i = ia; i <= ib; i++) s[i] = DB_PER_BEL * log10f(s[i]);  /* to dB */
    int nlen = (ib - ia + 1) / nseg;
    int i0 = (ib - ia + 1) / 2;
    int k = 0;
    struct { double x[BASE_POINTS+1], y[BASE_POINTS+1], curve[NH_SPEC]; } *W = malloc(sizeof *W);   /* x, y: from 1 */
    if (!W) abort();
    double *x = W->x, *y = W->y, *curve = W->curve;
    for (int n = 1; n <= nseg; n++) {
        int ja = ia + (n - 1) * nlen;
        int jb = ja + nlen - 1;
        float base;
        pctile(&s[ja], &nlen, &npct, &base);
        for (int i = ja; i <= jb; i++) {
            if (s[i] <= base) {
                if (k < BASE_POINTS) k = k + 1;
                x[k] = (double)(i - i0);
                y[k] = (double)s[i];
            }
        }
    }
    fit_curve(&x[1], &y[1], k, ia - i0, ib - ia + 1, curve);
    for (int i = 1; i <= NH_SPEC; i++) sbase[i] = 0.0f;
    for (int i = ia; i <= ib; i++) sbase[i] = (float)(curve[i-ia] + (double)BASE_RAISE_DB);
    free(W);
}
