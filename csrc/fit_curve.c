/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* fit_curve.c -- the smooth curve of BASE_TERMS terms that lies closest to n points
 * (least squares).
 *
 * The curve is a sum of polynomials p0, p1, ... that are orthogonal over the points:
 * the sum of pj*pk is 0 for j != k. So the share of each one is found by itself, and
 * no system of equations has to be solved. Each polynomial follows from the two
 * before it:
 *
 *     p0 = 1      p(j+1) = (x - centre)*pj - ratio*p(j-1)
 *
 *     centre = sum(x*pj*pj) / sum(pj*pj)
 *     ratio  = sum(pj*pj) / sum(p(j-1)*p(j-1))
 *
 * The same steps give the polynomials at the points and along the curve. x is scaled
 * to about -1 ... 1. If the points allow fewer terms, the curve has fewer. */
#include <stdlib.h>
#include "../ft8_constants.h"

/* the curve at first, first+1, ..., count values; n <= BASE_POINTS, count <= NH_SPEC */
void fit_curve(const double *x, const double *y, int n, double first, int count, double *curve) {
    struct {
        double at_point[2][BASE_POINTS], at_curve[2][NH_SPEC];  /* p(j-1) and pj */
        double rest[BASE_POINTS];                   /* what the terms so far leave of y */
    } *W = malloc(sizeof *W);
    if (!W) abort();
    double *p = W->at_point[0], *p_before = W->at_point[1], *c = W->at_curve[0], *c_before = W->at_curve[1], *rest = W->rest;
    const double scale = 2.0 / (count > 1 ? count : 2);
    double power_before = 1.0;

    for (int i = 0; i < n; i++)     { p[i] = 1.0; p_before[i] = 0.0; rest[i] = y[i]; }
    for (int i = 0; i < count; i++) { c[i] = 1.0; c_before[i] = 0.0; curve[i] = 0.0; }

    for (int term = 0; term < BASE_TERMS && term < n; term++) {
        double power = 0.0, moment = 0.0, match = 0.0;
        for (int i = 0; i < n; i++) {
            double square = p[i]*p[i];
            power  += square;
            moment += square*(x[i]*scale);
            match  += p[i]*rest[i];
        }
        if (power <= n*FIT_MIN_POWER) break;        /* pj is 0 at every point */

        const double share = match/power, centre = moment/power, ratio = term ? power/power_before : 0.0;
        for (int i = 0; i < n; i++) {
            rest[i] -= share*p[i];
            p_before[i] = (x[i]*scale - centre)*p[i] - ratio*p_before[i];
        }
        for (int i = 0; i < count; i++) {
            curve[i] += share*c[i];
            c_before[i] = ((first + i)*scale - centre)*c[i] - ratio*c_before[i];
        }
        double *t = p; p = p_before; p_before = t;
        t = c; c = c_before; c_before = t;
        power_before = power;
    }
    free(W);
}
