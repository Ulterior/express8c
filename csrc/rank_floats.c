/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* rank_floats.c -- sort by index: order[] gets the positions of the values from
 * the smallest to the largest, counted from 1.
 *
 * A radix sort, 8 bits at a time. The bits of a float, with the sign bit turned
 * over and those of a negative number inverted, sort like the numbers themselves.
 * Each key carries the position of its value in the lowest bits. Equal values stay
 * in their original order, and NaNs come last. n <= RADIX_MAX. */
#include <stdint.h>
#include <string.h>
#include "../ft8_constants.h"

_Static_assert(NH_SPEC <= RADIX_MAX && MAXPRECAND <= RADIX_MAX && LDPC_N <= RADIX_MAX, "RADIX_MAX is too small");

static uint32_t sort_key(float v) {
    uint32_t bits; memcpy(&bits, &v, sizeof bits);
    if ((bits & ~FLOAT_SIGN_BIT) > FLOAT_INF_BITS) return UINT32_MAX;          /* NaN */
    return bits & FLOAT_SIGN_BIT ? ~bits : bits | FLOAT_SIGN_BIT;
}

void rank_floats(const float *v, int n, int *order) {
    uint64_t keys[RADIX_MAX], scratch[RADIX_MAX], *from = keys, *to = scratch;
    uint16_t start[RADIX_PASSES][BYTE_VALUES] = {{0}};         /* how often each byte occurs, then where its keys go */
    for (int i = 0; i < n; i++) {
        uint32_t key = sort_key(v[i]);
        keys[i] = (uint64_t)key << RADIX_INDEX_BITS | (unsigned)i;
        for (int p = 0; p < RADIX_PASSES; p++) start[p][key >> RADIX_BITS*p & (BYTE_VALUES-1)]++;
    }
    for (int p = 0; p < RADIX_PASSES; p++) {
        unsigned next = 0;
        for (int b = 0; b < BYTE_VALUES; b++) { unsigned many = start[p][b]; start[p][b] = (uint16_t)next; next += many; }
        for (int i = 0; i < n; i++) to[start[p][from[i] >> (RADIX_INDEX_BITS + RADIX_BITS*p) & (BYTE_VALUES-1)]++] = from[i];
        uint64_t *t = from; from = to; to = t;
    }
    for (int i = 0; i < n; i++) order[i] = (int)(from[i] & (RADIX_MAX-1)) + 1;
}
