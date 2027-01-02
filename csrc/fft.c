/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* fft.c -- see fft.h. Real-input transforms are done as complex ones of half the
 * size (see kernels_impl.h): faster than FFTW's estimated real plans here. The plans
 * are in fft_plans.h. */
#include <fftw3.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fft.h"
#include "fft_plans.h"
#include "kernels.h"

static const struct { int n, sign; } spec[FFT_COUNT] = {
    [FFT_SPECTRUM] = {NH_SPEC, FFTW_FORWARD}, [FFT_RECORDING] = {DS_NFFT1/2, FFTW_FORWARD},
    [FFT_CANDIDATE_INV] = {NFFT_DS, FFTW_BACKWARD}, [FFT_TRIAL] = {TRIAL_NFFT, FFTW_FORWARD}, [FFT_ZOOM] = {ZOOM_NFFT, FFTW_FORWARD},
    [FFT_LIMIT] = {LIMIT_NFFT, FFTW_FORWARD}, [FFT_LIMIT_INV] = {LIMIT_NFFT, FFTW_BACKWARD} };
static fftwf_plan plan[FFT_COUNT];
static pthread_once_t once[FFT_COUNT] = {PTHREAD_ONCE_INIT, PTHREAD_ONCE_INIT, PTHREAD_ONCE_INIT, PTHREAD_ONCE_INIT, PTHREAD_ONCE_INIT, PTHREAD_ONCE_INIT, PTHREAD_ONCE_INIT};
static pthread_mutex_t planner = PTHREAD_MUTEX_INITIALIZER;     /* FFTW's planner is not thread-safe */

/* Give FFTW the stored plans. Their text has to begin with the line by which this FFTW knows its own. FFTW refuses them
 * if it lacks one of the routines, and then plans by itself, which is slower but otherwise the same. */
static int offer(const char *own, size_t header, const char *plans) {
    size_t n = strlen(plans);
    char *text = malloc(header + n + sizeof ")\n");
    if (!text) return 0;
    memcpy(text, own, header); memcpy(text + header, plans, n); memcpy(text + header + n, ")\n", sizeof ")\n");
    int taken = fftwf_import_wisdom_from_string(text);
    free(text);
    return taken;
}
static void stored_plans(void) {
    static int done = 0;
    if (done) return;
    done = 1;
    char *own = fftwf_export_wisdom_to_string(), *end = own ? strchr(own, '\n') : NULL;
    static const char *const plans[] = {FFT_PLANS_AVX, FFT_PLANS_SSE2, FFT_PLANS_NEON};      /* the best first */
    for (size_t i = 0; end && i < sizeof plans/sizeof *plans && !offer(own, (size_t)(end + 1 - own), plans[i]); i++) {}
    free(own);
}

static void make(int w) {
    size_t bytes = sizeof(fftwf_complex)*(size_t)spec[w].n;
    fftwf_complex *a = ft8_alloc(bytes), *b = ft8_alloc(bytes);
    pthread_mutex_lock(&planner);
    stored_plans();
    plan[w] = fftwf_plan_dft_1d(spec[w].n, a, b, spec[w].sign, FFTW_ESTIMATE | FFTW_PRESERVE_INPUT);
    pthread_mutex_unlock(&planner);
    ft8_free(a); ft8_free(b);
    if (!plan[w]) { fprintf(stderr, "FFTW cannot plan %d points\n", spec[w].n); abort(); }
}
static void m0(void) { make(0); }
static void m1(void) { make(1); }
static void m2(void) { make(2); }
static void m3(void) { make(3); }
static void m4(void) { make(4); }
static void m5(void) { make(5); }
static void m6(void) { make(6); }
static void (*const maker[FFT_COUNT])(void) = {m0, m1, m2, m3, m4, m5, m6};

void ft8_fft_init(void) { for (int w = 0; w < FFT_TRIAL; w++) pthread_once(&once[w], maker[w]); }
void ft8_fft(int w, const float *in, float *out) {
    pthread_once(&once[w], maker[w]);
    fftwf_execute_dft(plan[w], (fftwf_complex *)in, (fftwf_complex *)out);
}
void *ft8_alloc(size_t bytes) {
    void *p = fftwf_malloc(bytes);
    if (!p) { fprintf(stderr, "out of memory\n"); abort(); }
    return p;
}
void ft8_free(void *p) { fftwf_free(p); }
void ft8_power_spectrum(const float *x, float *z, float *out, int n, float scale) {
    ft8_fft(FFT_SPECTRUM, x, z);
    z[2*NH_SPEC] = z[0]; z[2*NH_SPEC+1] = z[1];
    ft8_kern->real_power(z, out, n, scale);
}
