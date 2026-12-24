/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* simd.h -- fixed-width vectors for the hot loops.
 *
 * The kernels are written with GCC/Clang vector types of LANES (8) floats. Sums are
 * kept in 8 lanes and folded in a fixed order, so every build and every CPU
 * computes the same bits: the AVX2 version runs one instruction where the
 * plain version runs two of four lanes, and neither uses fused multiply-add. */
#ifndef FT8_SIMD_H
#define FT8_SIMD_H
#include <stdint.h>
#include "../ft8_constants.h"

typedef float    v4f  __attribute__((vector_size(16)));
typedef float    v4fu __attribute__((vector_size(16), aligned(4), may_alias));
typedef float    v8f  __attribute__((vector_size(32)));
typedef float    v8fu __attribute__((vector_size(32), aligned(4), may_alias));
typedef int32_t  v8i  __attribute__((vector_size(32)));
typedef uint64_t v4u  __attribute__((vector_size(32)));
typedef uint64_t v4uu __attribute__((vector_size(32), aligned(8), may_alias));

#define LD8(p)    (*(const v8fu *)(p))
#define ST8(p,v)  (*(v8fu *)(p) = (v))
#define LD4(p)    (*(const v4fu *)(p))
#define ST4(p,v)  (*(v4fu *)(p) = (v))
#define SET8I(x)  ((v8i){(x),(x),(x),(x),(x),(x),(x),(x)})
/* bitwise select: mask lanes are 0 or -1 */
#define SEL8(m,a,b)  ((v8f)(((v8i)(m) & (v8i)(a)) | (~(v8i)(m) & (v8i)(b))))

/* A local buffer aligned to 64 bytes by hand. (gcc for Windows does not align
 * the stack beyond 16 bytes.) */
#define ALIGNED_LOCAL(type, name, n) \
    char name##_raw[sizeof(type)*(n) + MEM_ALIGN]; \
    type *name = (type *)(((uintptr_t)name##_raw + MEM_ALIGN-1) & ~(uintptr_t)(MEM_ALIGN-1))
#endif
