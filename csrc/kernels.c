/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* kernels.c -- builds the kernels twice and picks a set at start-up.
 * FT8_NOAVX2=1 in the environment forces the plain set (results are the same). */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "../ft8_constants.h"
#include "kernels.h"
#include "simd.h"
#ifdef __GNUC__
#pragma GCC diagnostic ignored "-Wpsabi"     /* vector helpers are always inlined */
#endif
extern void rank_floats(const float *v, int n, int *order);

#define KFN  static
#define KIN  static inline __attribute__((always_inline))
#define KN(x) x##_base
#define KAVX 0
#include "kernels_impl.h"
#undef KFN
#undef KIN
#undef KN
#undef KAVX

#if defined(__x86_64__) || defined(__i386__)
#define HAVE_AVX2_SET 1
#include <immintrin.h>
#define KFN  static __attribute__((target("avx2,popcnt")))
#define KIN  static inline __attribute__((always_inline, target("avx2,popcnt")))
#define KN(x) x##_avx2
#define KAVX 1
#include "kernels_impl.h"
#endif

const ft8_kernels *ft8_kern = &kernels_base;
void ft8_kernels_init(void) {
#ifdef HAVE_AVX2_SET
    __builtin_cpu_init();
    if (__builtin_cpu_supports("avx2") && __builtin_cpu_supports("popcnt") && !getenv(ENV_NOAVX2))
        ft8_kern = &kernels_avx2;
#endif
}
