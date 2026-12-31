/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
#ifndef __EXPRESS8C_DECODE_FT8
#define __EXPRESS8C_DECODE_FT8

#include <stdint.h>
#include <stdbool.h>

#include "ft8_constants.h"
#include "ft8_core.h"

typedef struct{
    float sync;
    int snr;
    float dr;
    float freq;
    char decoded[MSG_LENGTH];
    int nap;
    float qual;
    bool extra_deep; // only the stages of extra_deep found it
    bool expected;   // only the memory found it, see decodeParamsFT8. sync: how far it is above chance, in standard deviations;
                     // qual: share of its data symbols whose strongest tone is the right one
}decodeResult;

typedef struct{
    size_t cnt;
    size_t len;
    decodeResult* results;
}decodeArray;

// What was heard in the last slots, for a program that decodes one slot after another; see csrc/memory.c
typedef struct ft8_memory ft8_memory;
ft8_memory *ft8_memory_new(void);
void ft8_memory_clear(ft8_memory *memory); // forget what was heard, for another receiver or band; the locators stay
void ft8_memory_free(ft8_memory *memory);

typedef struct {
    char myCall[CALLSIGN_LENGTH];
    size_t myCallLen;  
    char hisCall[CALLSIGN_LENGTH];
    size_t hisCallLen;
    char myGrid[GRID_LENGTH];
    char hisGrid[GRID_LENGTH];
    int nfqso;
    int nfa;
    int nfb;
    int ndepth;
    float emedelay;      
    int16_t * audio_samples; // FT8 decoder always reads NMAX (180000) samples from this
    bool apriori;
    int nqsoprogress;
    bool refine_fix; // at depth 2, one more stage with the corrected time refinement, which can only add messages; default off
    bool extra_deep; // after all of depth 2, decode weaker signals with the channel tracker; at depth 3 it tries harder; needs ndepth 2 or 3; default off
    ft8_memory *memory; // if not NULL, at last look for messages that are expected from what was heard in the slots before; default NULL
    long slot;          // with memory: number of this slot, for example the UTC time in s / 15
} decodeParamsFT8;


void set_default_decode_ft8_params(decodeParamsFT8* p);

int decode_ft8(decodeParamsFT8 * const params, decodeArray * const outputArray);

void decode_context_set_for_thread(void *ptr);
void* decode_context_get_for_thread(void);


#endif
