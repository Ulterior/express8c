/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* tables.c -- see tables.h */
#include <math.h>
#include <string.h>
#include "tables.h"
#include "ldpc_174_91_c_parity.h"
extern void get_crc14(signed char *mc, int *lenp, int *ncrc);
extern float gfsk_pulse(float *b, float *t);
extern void nuttal_window(float *win, int *np);

ft8_tables ft8_tab __attribute__((aligned(MEM_ALIGN)));
static void ldpc(const signed char *osd_gen) {
    ft8_tables *T = &ft8_tab;
    for (int t = 0; t < NSLOT; t++) for (int m = 0; m < NCHK_PAD; m++) {
        int has = m < LDPC_M && t < NRW_DATA[m];
        T->chk_has[t][m] = has ? -1 : 0;
        T->chk_bit[t][m] = has ? NM_DATA[t + m*NSLOT] - 1 : LDPC_N;
    }
    /* bit_edge keeps the check order of the Mn table, so sums over a bit's
     * messages are added in the same order as in WSJT-X */
    for (int k = 0; k < BIT_CHECKS; k++) for (int b = 0; b < NBIT_PAD; b++) {
        T->bit_edge[k][b] = NSLOT*NCHK_PAD;                    /* the zero slot */
        if (b >= LDPC_N) continue;
        int m = MN_DATA[k + b*BIT_CHECKS] - 1;
        for (int t = 0; t < NRW_DATA[m]; t++) if (NM_DATA[t + m*NSLOT] - 1 == b) T->bit_edge[k][b] = t*NCHK_PAD + m;
    }
    for (int j = 0; j < LDPC_N; j++) {                              /* osd_gen(i,j), column-major */
        T->gcol[j][0] = T->gcol[j][1] = 0;
        for (int i = 0; i < LDPC_K; i++) if (osd_gen[i + j*LDPC_K]) T->gcol[j][i>>CODE_WORD_SHIFT] |= 1ULL << (i & CODE_WORD_MASK);
    }
    /* the CRC is linear over GF(2): the check of a word is the XOR of the
     * checks of its set bits */
    for (int i = 0; i < LDPC_K; i++) {
        signed char m96[CRC_INPUT_BITS]; memset(m96, 0, sizeof m96);
        if (i < MSGBITS) m96[i] = 1; else m96[CRC_INPUT_BITS - CRCBITS + i - MSGBITS] = 1;
        int len = CRC_INPUT_BITS, c; get_crc14(m96, &len, &c);
        T->crc_bit[i] = (uint32_t)c;
    }
}

static void demod(void) {
    ft8_tables *T = &ft8_tab;
    static const int icos7[NCOSTAS] = COSTAS_ARRAY;
    for (int f = 0; f < NDELF; f++) for (int i = 0; i < NCOSTAS; i++) for (int j = 0; j < NSPS2; j++) {
        double ph = TWO_PI * (icos7[i]*j/(double)NSPS2 + (f - NDELF/2)*(double)FREQ_STEP*j*NDOWN/FT8_FS);
        T->csr[f][i][j] = (float)cos(ph); T->csi[f][i][j] = (float)sin(ph);
    }
    for (int l = 0; l < SYNC_LAGS; l++) for (int a = 0; a < NCOSTAS_ARRAYS; a++) for (int n = 0; n < NCOSTAS; n++) {
        int m = l - SYNC_LAG_MAX + SYNC_LAG_START + SYMBOL_STEPS*(n + a*ICOS2) - 1;
        if (m < 0 || m > NHSYM) m = NHSYM;
        T->sync_tone[l][a][n] = m*SYNC_ROW + 2*icos7[n]; T->sync_sum[l][a][n] = m*SYNC_BLOCK;
    }
    for (int k = 0; k < NH_SPEC+LANES; k++) {
        T->tw3840r[k] = (float)cos(TWO_PI*k/NFFT_SPEC); T->tw3840i[k] = (float)-sin(TWO_PI*k/NFFT_SPEC);
    }
    for (int k = 0; k < TW_COARSE; k++) { double a = TWO_PI*k*TW_FINE/DS_NFFT1; T->twAr[k] = (float)cos(a); T->twAi[k] = (float)-sin(a); }
    for (int k = 0; k < TW_FINE; k++) { double a = TWO_PI*k/DS_NFFT1;     T->twBr[k] = (float)cos(a); T->twBi[k] = (float)-sin(a); }
    int n = NFFT_SPEC; nuttal_window(T->window, &n);
    float s = 0.0f; for (int t = 0; t < n; t++) s += T->window[t];
    for (int t = 0; t < n; t++) T->window[t] = T->window[t]/s*(float)NSPS*2.0f/WINDOW_SCALE;
    float pi = (float)PI;
    for (int i = 0; i <= TAPER_BINS; i++) T->taper[i] = 0.5f*(1.0f + cosf((float)i*pi/(float)TAPER_BINS));
}

static void one_filter(sub_filter *F, int length) {
    F->blocks = length/SUBD;
    for (int r = 0; r < SUBD; r++) { F->c[r] = (float)cos(TWO_PI*r/length); F->s[r] = (float)sin(TWO_PI*r/length); }
    for (int b = 0; b < F->blocks; b++) { F->rot_c[b] = cos(TWO_PI*b/F->blocks); F->rot_s[b] = sin(TWO_PI*b/F->blocks); }
    /* window cos^2(pi j/length), |j| <= length/2: its sum, and the correction for
     * the part of it that hangs over the ends of the frame */
    static double w[NFILT_LONG/2 + 2];                         /* w[j+1] = window at j >= -1 */
    double sumw = 0.0;
    for (int j = -length/2; j <= length/2; j++) { double c = cos(PI*j/length); sumw += c*c; if (j >= -1) w[j+1] = c*c; }
    F->sum = sumw;
    for (int e = 0; e < 2; e++) {                              /* e=1: counted from the last sample */
        double tail = 0.0; int j = length/2;
        for (int q = F->blocks/2; q >= 0; q--) {
            for (; j >= q*SUBD - e; j--) tail += w[j+1];
            F->end[e][q] = 1.0/(1.0 - tail/sumw);
        }
    }
}

static void subtraction(void) {
    ft8_tables *T = &ft8_tab;
    /* pulse part x covers the symbol after (0), under (1) and before (2) the
     * current one; each is integrated from the start of the symbol */
    for (int x = 0; x < PULSE_SYMBOLS; x++) {
        double sum = 0.0, at_block = 0.0;
        for (int u = 0; u < NSPS; u++) {
            if (u % PHB == 0) { at_block = sum; T->ph_cum[x][u/PHB] = sum * TWO_PI/NSPS; }
            T->ph_dev[x][u] = (float)((sum - at_block) * TWO_PI/NSPS);
            float bt = GFSK_BT, tt = ((float)(x*NSPS + u + 1) - PULSE_SYMBOLS/2.0f*(float)NSPS)/(float)NSPS;
            sum += gfsk_pulse(&bt, &tt);
        }
        T->ph_cum[x][NSPS/PHB] = sum * TWO_PI/NSPS;
    }
    for (int i = 0; i < NSPS/RAMP_FRACTION; i++) T->ramp[i] = (float)((1.0 - cos(TWO_PI*i/(2.0*(NSPS/RAMP_FRACTION))))/2.0);
    one_filter(&T->filter[FILTER_NORMAL], NFILT);
    one_filter(&T->filter[FILTER_LONG], NFILT_LONG);
}

static void one_model(track_model *M, int levels, double wander, double stay, int offset, int offsets) {
    double p[TRK_PHASES], sum = 0.0;
    M->levels = levels; M->stay = (float)stay; M->odds = (float)-log(offsets);
    for (int h = -TRK_PHASES/2; h < TRK_PHASES/2; h++) {
        double s = 0.0;
        for (int turn = -1; turn <= 1; turn++) { double x = (TWO_PI*((double)h/TRK_PHASES + turn) - offset*(double)TRK_OFFSET)/wander; s += exp(-0.5*x*x); }
        p[h + TRK_PHASES/2] = s; sum += s;
    }
    double kept = 0.0; M->lo = TRK_PHASES; M->hi = -TRK_PHASES;
    for (int h = 1-TRK_PHASES/2; h < TRK_PHASES/2; h++) if (p[h + TRK_PHASES/2] >= TRK_TAP_MIN*sum) { kept += p[h + TRK_PHASES/2]; if (h < M->lo) M->lo = h; M->hi = h; }
    for (int h = M->lo; h <= M->hi; h++) M->ahead[TRK_PHASES/2 + h] = M->behind[TRK_PHASES/2 - h] = (float)(p[h + TRK_PHASES/2]/kept);
    const double even = sum/kept/TRK_PHASES;
    M->nearly_even = exp(-2.0*wander*wander) < TRK_EVEN_MAX;
    M->mean = (float)even; M->wave = (float)(2.0*exp(-0.5*wander*wander)*even); M->gap = (float)(p[0]/kept);
}
static void information(void) {
    for (int i = 0; i <= INFO_SIZE; i++) {
        double p = 1.0/(1.0 + exp((double)i/INFO_STEPS));      /* the probability that the bit is wrong */
        ft8_tab.information[i] = (float)(1.0 + p*log2(p) + (1.0 - p)*log2(1.0 - p));
    }
}
static void tracker(void) {
    ft8_tables *T = &ft8_tab;
    T->trk_level[0] = 1.0f;                                    /* fading: equally likely amplitudes, Rayleigh distribution, mean square 1 */
    for (int l = 0; l < TRK_LEVELS; l++) T->trk_level[l+1] = (float)sqrt(-log(1.0 - (l + 0.5)/TRK_LEVELS));
    for (int q = 0; q < TRK_PHASES/2; q++) { T->trk_cos[q] = (float)cos(TWO_PI*q/TRK_PHASES); T->trk_sin[q] = (float)sin(TWO_PI*q/TRK_PHASES); }
    one_model(&T->trk_model[TRK_FAST], TRK_LEVELS, TRK_FAST_STEP, TRK_FAST_STAY, 0, 1);
    for (int i = 0; i <= 2*TRK_SLOW_OFFSETS; i++) one_model(&T->trk_model[TRK_SLOW+i], TRK_LEVELS, TRK_SLOW_STEP, TRK_SLOW_STAY, i - TRK_SLOW_OFFSETS, 2*TRK_SLOW_OFFSETS+1);
    one_model(&T->trk_model[TRK_LOOSE], TRK_LEVELS, TRK_LOOSE_STEP, TRK_LOOSE_STAY, 0, 1);
    for (int i = 0; i <= 2*TRK_STEADY_OFFSETS; i++) one_model(&T->trk_model[TRK_STEADY+i], 1, TRK_STEADY_STEP, 1.0, i - TRK_STEADY_OFFSETS, 2*TRK_STEADY_OFFSETS+1);
}

void ft8_tables_init(const signed char *osd_gen) { ldpc(osd_gen); information(); demod(); subtraction(); tracker(); }
