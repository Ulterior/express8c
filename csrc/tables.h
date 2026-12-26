/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* tables.h -- constants computed once per process and shared, read-only, by
 * every decode context and thread. */
#ifndef FT8_TABLES_H
#define FT8_TABLES_H
#include <stdint.h>
#include "../ft8_constants.h"

/* How the gain of the channel changes from one symbol to the next. ahead: probability of a turn by lo ... hi phases,
 * number h at h + TRK_PHASES/2; behind: the same seen backwards. */
typedef struct { int levels, lo, hi; float stay, odds, ahead[TRK_PHASES], behind[TRK_PHASES]; } track_model;

typedef struct {
    /* LDPC graph. An edge is (slot, check); chk_bit gives its bit, bit_edge the
     * three edges of a bit as slot*NCHK_PAD+check. Missing 7th slots point at
     * bit N, which is always 0; chk_has is their mask. */
    int32_t  chk_bit[NSLOT][NCHK_PAD], chk_has[NSLOT][NCHK_PAD];
    int32_t  bit_edge[BIT_CHECKS][NBIT_PAD];
    uint64_t gcol[LDPC_N][2];               /* generator matrix columns, 91 bits   */
    uint32_t crc_bit[LDPC_K];               /* CRC-14 syndrome of each message bit */
    /* Costas tones at 200 S/s, shifted by each trial frequency offset */
    float csr[NDELF][NCOSTAS][NSPS2], csi[NDELF][NCOSTAS][NSPS2];
    /* sync search: for each lag, array and tone, where the block of spectra has the sync
     * tone and the block of tone sums its symbol. Symbols outside the recording are in row
     * NHSYM, which is 0. */
    int32_t sync_tone[SYNC_LAGS][NCOSTAS_ARRAYS][NCOSTAS], sync_sum[SYNC_LAGS][NCOSTAS_ARRAYS][NCOSTAS];
    /* channel tracker: amplitudes, 1 and then the levels of fading; the first half of the phases; the models */
    float trk_level[TRK_LEVELS+1], trk_cos[TRK_PHASES/2], trk_sin[TRK_PHASES/2];
    track_model trk_model[TRK_MODELS];
    /* recombination of half-size complex FFTs into real-input spectra */
    float tw3840r[NH_SPEC+LANES], tw3840i[NH_SPEC+LANES];              /* e^{-2 pi i k/3840}       */
    float twAr[TW_COARSE], twAi[TW_COARSE], twBr[TW_FINE], twBi[TW_FINE];          /* e^{-2 pi i k/192000}: k = TW_FINE*a+b */
    float window[NFFT_SPEC];           /* baseline spectrum window            */
    float taper[TAPER_BINS+1];                  /* band edges of the downsampler       */
    /* transmitted phase, 2^32 = one turn, for one tone, from the GFSK pulse of the previous, current and next
     * symbol: at each phase block, and its first and second difference from sample to sample there */
    uint32_t ph_cum[PULSE_SYMBOLS][NSPS/PHB+1];
    int32_t  ph_step[PULSE_SYMBOLS][NSPS/PHB], ph_bend[PULSE_SYMBOLS][NSPS/PHB];
    float  sine[WAVE_SIZE + WAVE_QUARTER];     /* the cosine is a quarter turn ahead */
    float  ramp[NSPS/RAMP_FRACTION];
    /* subtraction low-pass filter: its phase in the middle and at the edges of the blocks; its scale, by the
     * distance from the ends of the frame in blocks */
    float  mid_c[SUBROT], mid_s[SUBROT], edge_c[SUBROT], edge_s[SUBROT], filt_end[2][SUBROT/2+1], filt_scale;
} ft8_tables;

extern ft8_tables ft8_tab;
void ft8_tables_init(const signed char *osd_gen);   /* once; see decode_context.c */
#endif
