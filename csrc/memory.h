/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* memory.h -- see memory.c */
#ifndef FT8_MEMORY_H
#define FT8_MEMORY_H
#include "state.h"
typedef struct ft8_memory ft8_memory;
typedef struct {                       /* an expected message that was found */
    int itone[NSYMBOLS]; char c77[MSGBITS];
    float f1, xdt, xsnr;               /* xdt from the start of the slot */
    float clear, match;                /* standard deviations above chance; share of the data symbols whose strongest tone is right */
} expected_t;

/* The decoder is done with this slot and has found n messages: tones, frequencies and times, as in the decode context. Looks for expected
 * ones, puts up to max of them into found, returns their number, and keeps all of them for the next slots. */
int memory_slot(ft8_memory *M, ft8_state *S, void *ctx, long slot, int nfa, int nfb, int nfqso,
                int n, const int *itone, const float *f1, const float *xdt, expected_t *found, int max);
#endif
