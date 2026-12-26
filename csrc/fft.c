/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* fft.c -- see fft.h. Real-input transforms are done as complex ones of half the
 * size and recombined (see kernels_impl.h and sync8.c). */
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pffft.h"
#include "fft.h"
#include "kernels.h"
#include "pool.h"

static const int short_size[FFT_SHORT_COUNT] = {[FFT_SPECTRUM] = NH_SPEC, [FFT_CANDIDATE] = NFFT_DS};
const struct ft8_long_size ft8_long[FFT_LONG_COUNT] = { [FFT_RECORDING] = {FFT_REC_COLS, FFT_REC_ROWS},
    [FFT_TRIAL] = {FFT_TRIAL_COLS, FFT_TRIAL_ROWS}, [FFT_TRIAL_FIX] = {FFT_FIX_COLS, FFT_FIX_ROWS} };

/* the plans of a long transform and its twiddle factors e^{-2 pi i m/(cols*rows)}, m = TW_FINE*a + b */
typedef struct { PFFFT_Setup *col, *row; float *coarse, *fine; } long_plan;
static PFFFT_Setup *short_plan[FFT_SHORT_COUNT];
static long_plan plan[FFT_LONG_COUNT];

static PFFFT_Setup *setup(int n) {
    PFFFT_Setup *s = pffft_new_setup(n, PFFFT_COMPLEX);
    if (!s) { fprintf(stderr, "PFFFT cannot plan %d points\n", n); abort(); }
    return s;
}
static float *circle(int count, int step, int n) {
    float *t = ft8_alloc(sizeof(float)*2*(size_t)count);
    for (int i = 0; i < count; i++) { double a = TWO_PI*i*step/n; t[2*i] = (float)cos(a); t[2*i+1] = (float)-sin(a); }
    return t;
}
static void make(int w) {
    int n1 = ft8_long[w].cols, n2 = ft8_long[w].rows, n = n1*n2;
    plan[w] = (long_plan){setup(n1), setup(n2), circle((n + TW_FINE-1)/TW_FINE, TW_FINE, n), circle(TW_FINE, 1, n)};
}
static void make_short(void) { for (int w = 0; w < FFT_SHORT_COUNT; w++) short_plan[w] = setup(short_size[w]); }
static void m0(void) { make(0); }
static void m1(void) { make(1); }
static void m2(void) { make(2); }
static void (*const maker[FFT_LONG_COUNT])(void) = {m0, m1, m2};
static pthread_once_t once_short = PTHREAD_ONCE_INIT, once[FFT_LONG_COUNT] = {PTHREAD_ONCE_INIT, PTHREAD_ONCE_INIT, PTHREAD_ONCE_INIT};

void ft8_fft_init(void) { pthread_once(&once_short, make_short); pthread_once(&once[FFT_RECORDING], maker[FFT_RECORDING]); }
void ft8_fft(int w, float *x, float *work) { pthread_once(&once_short, make_short); pffft_transform_ordered(short_plan[w], x, x, work, PFFFT_FORWARD); }
void ft8_fft_inv(int w, float *x, float *work) { pthread_once(&once_short, make_short); pffft_transform_ordered(short_plan[w], x, x, work, PFFFT_BACKWARD); }

/* With n1 columns and n2 rows, sample n2*a + b and bin c + n1*d:
 *   X = sum over b of  e^{-2 pi i b c/(n1*n2)} * [sum over a of x e^{-2 pi i a c/n1}] * e^{-2 pi i b d/n2} */
typedef struct { const long_plan *P; const float *x; float *z; int n1, n2, n; } long_job;
static void columns_task(void *arg, int t) {
    const long_job *J = arg; const int n1 = J->n1, n2 = J->n2, b0 = t*FFT_TASK, nb = n2 - b0 < FFT_TASK ? n2 - b0 : FFT_TASK;
    float col[FFT_TASK][2*FFT_COLS_MAX], work[2*FFT_COLS_MAX];
    for (int a = 0; a < n1; a++) {
        const int at = 2*(n2*a + b0), have = J->n - at; const float *s = J->x + at;
        for (int b = 0; b < nb; b++) { col[b][2*a] = 2*b < have ? s[2*b] : 0.0f; col[b][2*a+1] = 2*b+1 < have ? s[2*b+1] : 0.0f; }
    }
    for (int b = 0; b < nb; b++) pffft_transform_ordered(J->P->col, col[b], col[b], work, PFFFT_FORWARD);
    for (int c = 0; c < n1; c++) {
        float *d = J->z + 2*(c*n2 + b0);
        for (int b = 0; b < nb; b++) {
            const int m = (b0 + b)*c; const float *u = J->P->coarse + 2*(m >> TW_FINE_BITS), *v = J->P->fine + 2*(m & (TW_FINE-1));
            float wr = u[0]*v[0] - u[1]*v[1], wi = u[0]*v[1] + u[1]*v[0], xr = col[b][2*c], xi = col[b][2*c+1];
            d[2*b] = xr*wr - xi*wi; d[2*b+1] = xr*wi + xi*wr;
        }
    }
}
static void rows_task(void *arg, int t) {
    const long_job *J = arg; float row[2*FFT_ROWS_MAX], work[2*FFT_ROWS_MAX]; const size_t bytes = sizeof(float)*2*(size_t)J->n2;
    for (int c = t*FFT_TASK; c < (t+1)*FFT_TASK && c < J->n1; c++) {
        float *z = J->z + 2*c*J->n2;
        memcpy(row, z, bytes); pffft_transform_ordered(J->P->row, row, row, work, PFFFT_FORWARD); memcpy(z, row, bytes);
    }
}
void ft8_fft_long(int w, const float *x, int n, float *z) {
    pthread_once(&once[w], maker[w]);
    long_job J = {&plan[w], x, z, ft8_long[w].cols, ft8_long[w].rows, n};
    ft8_parallel(columns_task, &J, (J.n2 + FFT_TASK-1)/FFT_TASK);
    ft8_parallel(rows_task, &J, (J.n1 + FFT_TASK-1)/FFT_TASK);
}

void *ft8_alloc(size_t bytes) {
    void *p = pffft_aligned_malloc(bytes);
    if (!p) { fprintf(stderr, "out of memory\n"); abort(); }
    return p;
}
void ft8_free(void *p) { pffft_aligned_free(p); }
void ft8_power_spectrum(float *x, float *work, float *out, int k0, int n, float scale) {
    ft8_fft(FFT_SPECTRUM, x, work);
    x[2*NH_SPEC] = x[0]; x[2*NH_SPEC+1] = x[1];
    ft8_kern->real_power(x, out, k0, n, scale);
}
