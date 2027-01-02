/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* ft8_core.h -- the functions in csrc/ that the programs call.
 *
 * Text buffers have a fixed width, are padded with spaces and do not end with a
 * NUL. Their widths are passed after the other arguments. */
#ifndef EXPRESS8C_FT8_CORE_H
#define EXPRESS8C_FT8_CORE_H

#include <stddef.h>
#include <stdint.h>
#include "ft8_constants.h"

typedef void (*ft8_callback)(
    void* self,
    float* sync,
    int* snr,
    float* dr,
    float* freq,    
    char* decoded,
    int* nap,
    float* qual,
    size_t decoded_len);

/* csrc/ft8_decode.c — decode one 15 s buffer, one callback per message */
void ft8_decode_run(
    ft8_callback cb,
    void* ctx,
    int16_t* id2,
    int nQSOProgress,
    int nfqso,
    int nftx,
    int nutc,
    int nfa,
    int nfb,
    int nzhsym,
    int ndepth,
    float emedelay,
    int ncontest,
    int nagain,
    int lft8apon,
    int lapcqonly,
    int napwid,
    char* mycall,      /* CALLLEN wide, padded with spaces */
    char* hiscall,     /* CALLLEN wide, padded with spaces */
    int again,         /* number of the stage beyond depth 2, or 0, see csrc/ft8_decode.c */
    int track,         /* use the channel tracker, see csrc/track_impl.h */
    int together, int even);     /* subtract overlapping stations together, see csrc/subtractft8.c */

/* csrc/genft8.c — pack a message and produce its 79 channel symbols */
void genft8(
    char* msg,
    int* i3,
    int* n3,
    char* msgsent,
    signed char* msgbits,
    int* itone,
    void* ctx,
    size_t msglen,
    size_t msgsent_len);

/* csrc/gen_ft8wave.c — synthesise the GFSK waveform for those symbols */
void synth_ft8wave(
    int itone[],
    int* nsym,
    int* nsps,
    float* bt,
    float* fsample,
    float* f0,
    float cwave[],
    float wave[],
    int* icmplx,
    int* nwave,
    void* ctx);

/* csrc/decode_context.c — the state of one decoder or encoder */
void new_decode_context(void** out, float * nsps);
void destroy_decode_context(void** in);
void reset_decode_context(void** in);


#endif
