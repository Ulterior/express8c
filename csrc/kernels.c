/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* kernels.c -- the hot loops, see kernels_impl.h */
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
const ft8_kernels *ft8_kern = &kernels_base;
void ft8_kernels_init(void) {}
