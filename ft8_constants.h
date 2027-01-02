/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* ft8_constants.h -- every constant of the project, in one place.
 *
 *   1  FT8 protocol            5  text and callsigns
 *   2  audio and transforms    6  message fields
 *   3  decoder settings        7  command line, files and exit codes
 *   4  implementation limits   8  spectrogram and PNG
 *                              9  mathematics
 *                             10  KiwiSDR example, in examples/kiwi-sdr-skimmer
 *
 * These are #defines, so that they can be used as array bounds and in either
 * integer or floating-point arithmetic. Changing a value in groups 1, 2, 5 or 6
 * breaks compatibility with FT8; one in group 3 changes what is decoded. */
#ifndef EXPRESS8C_FT8_CONSTANTS_H
#define EXPRESS8C_FT8_CONSTANTS_H

#define EXPRESS8C_VERSION "1.8.0"

/* length of a string constant, without the final NUL */
#define STR_LEN(s) ((int)sizeof(s) - 1)
/* a constant as a string */
#define TO_STR(x)  TO_STR_(x)
#define TO_STR_(x) #x

/* ==== 1  FT8 protocol ====================================================== */

/* LDPC (174,91) code */
#define LDPC_N        174       /* bits of a codeword                          */
#define LDPC_K         91       /* information bits: MSGBITS + CRCBITS         */
#define LDPC_M         83       /* parity bits: LDPC_N - LDPC_K                */
#define BIT_CHECKS      3       /* parity checks of each bit                   */
#define NSLOT           7       /* bits of each parity check (some have 6)     */
#define MSGBITS        77       /* message bits                                */
#define CRCBITS        14
#define CRC_MSG_PAD     3       /* zero bits between message and CRC           */
#define CRC_POLYLEN    (CRCBITS+1)
#define CRC_POLY       {1,1,0,0,1,1,1,0,1,0,1,0,1,1,1}
#define GEN_DIGITS     23       /* hexadecimal digits of a row of the parity table ... */
#define GEN_LAST_BITS   3       /*   ... and the bits used of the last one     */
#define CRC_INPUT_BITS 96       /* message, zeros and CRC, a multiple of 8     */

/* the 79 symbols: Costas 7, data 29, Costas 7, data 29, Costas 7 */
#define NSYMBOLS       79
#define NDATA          58
#define NCOSTAS         7       /* symbols of one Costas array                 */
#define NCOSTAS_ARRAYS  3
#define COSTAS_ARRAY   {3,1,4,0,6,5,2}
#define ICOS2          36       /* first symbol of the 2nd Costas array        */
#define ICOS3          72       /* first symbol of the 3rd Costas array        */

/* 8-FSK with Gaussian shaping */
#define NTONES          8
#define NBITSYM         3       /* bits per data symbol                        */
#define GRAY_MAP       {0,1,3,2,5,6,4,7}
#define FT8_BAUD    6.25f       /* symbols per second, and Hz between tones    */
#define GFSK_BT      2.0f       /* bandwidth-time product of the pulse         */
#define PULSE_SYMBOLS   3       /* symbols that a pulse extends over           */
#define RAMP_FRACTION   8       /* 1/8 symbol of fade-in and fade-out          */
#define NOMINAL_START 0.5f      /* s: a signal starts this long after the slot */

/* ==== 2  audio and transforms ============================================== */

#define FT8_FS      12000       /* samples per second                          */
#define NMAX       180000       /* samples of a slot: 15 s                     */
#define NSPS         1920       /* samples per symbol: FT8_FS/FT8_BAUD         */
#define NWAVE      151680       /* samples of a signal: NSYMBOLS*NSPS          */
#define NTAB        65536       /* phases in the table of the waveform maker   */

/* candidates are demodulated at 200 samples per second */
#define NDOWN          60       /* FT8_FS/200                                  */
#define NSPS2          32       /* samples per symbol: NSPS/NDOWN              */
#define NFFT_DS      3200       /* 16 s                                        */
#define NP2          2812       /* samples used; later ones count as empty     */
#define TAPER_BINS    100       /* tapered bins at each edge of the band       */
#define BAND_BELOW   1.5f       /* the band cut out for a signal, in tones     */
#define BAND_ABOVE   8.5f       /*   below and above its lowest tone           */

/* spectra for the sync search and the noise baseline */
#define NFFT_SPEC    3840       /* 2*NSPS                                      */
#define NH_SPEC      1920       /* bins: NFFT_SPEC/2                           */
#define FT8_DF     3.125f       /* Hz per bin: FT8_FS/NFFT_SPEC                */
#define SYMBOL_STEPS    4       /* spectra per symbol                          */
#define NSTEP       (NSPS/SYMBOL_STEPS)
#define NHSYM       ((NMAX-NSPS)/NSTEP+1)                   /* spectra: 372    */
#define NBASE       ((NMAX-NFFT_SPEC)/(NFFT_SPEC/2)+1)      /* for the baseline: 92 */
#define SPEC_SCALE    (1.0f/90000.0f)
#define WINDOW_SCALE  300.0f
#define NUTTALL_A0   0.3635819f /* the window of the baseline spectra          */
#define NUTTALL_A1  -0.4891775f
#define NUTTALL_A2   0.1365995f
#define NUTTALL_A3  -0.0106411f

/* spectrum of the whole recording: 16 s, 1/16 Hz per bin */
#define DS_NFFT1   192000
#define DS_BLK         16       /* bins per block (1 Hz) of the change record  */
#define DS_KMAX     80384       /* bins kept (5024 Hz; the band ends below)    */
#define DS_NBLK    (DS_KMAX/DS_BLK)
#define DS_ALIGN      256       /* the kept band starts and ends at multiples  */
#define TW_FINE_BITS    8
#define TW_FINE    (1<<TW_FINE_BITS)  /* its twiddle factors: a fine table ... */
#define TW_COARSE     384       /*   ... and a coarse one                      */

/* signal subtraction */
#define NFILT        4000       /* length of the low-pass filter               */
#define SUBD           16       /* its output is computed every 16th sample    */
#define SUBBLK     (NWAVE/SUBD) /* blocks in a signal (9480)                   */
#define NFILT_LONG   9600       /* length of the filter of the last stage of --extra-deep */
#define SUBROT_MAX (NFILT_LONG/SUBD) /* 16-sample blocks in its window (600)    */
#define SUB_FILTERS     2       /* the filters: ...                            */
#define FILTER_NORMAL   0
#define FILTER_LONG     1
#define PHB            32       /* samples per phase block                     */
#define TOGETHER_NEAR 50.0f     /* Hz: stations closer than this overlap; their amplitudes are found together, ... */
#define TOGETHER_STEP  64       /*   ... at every 64th sample, ...             */
#define TOGETHER_RATIO (TOGETHER_STEP/SUBD)
#define TOGETHER_POINTS (NMAX/TOGETHER_STEP + 2)
#define TOGETHER_TASK  64       /*   ... this many points per task, ...        */
#define TOGETHER_ROUNDS 15      /*   ... in this many rounds, ...              */
#define TOGETHER_DAMP 0.01f     /*   ... a little too small, in case two of them are hardly different */
#define TOGETHER_LEAST 1e-4     /* less of the filter's window than this is none */
#define TRIALS          3       /* start times compared by the refinement      */
#define TRIAL_STEP     90       /* samples between them                        */
#define TRIAL_LEN  (NMAX+2)     /* samples of the rest that is measured        */
#define TRIAL_PAD_IN   14       /* gaps in its buffer, which keep what follows aligned */
#define TRIAL_PAD_FFT  16
#define TRIAL_NFFT     45000    /* half the real FFT that measures the rest */
/* the corrected refinement measures only the band of the signal, which a filter cuts out */
#define ZOOM           15       /* the output of the filter is needed at every 15th sample. It is a sum of as many samples ... */
#define ZOOM_ORDER     3        /*   ... this many times over */
#define ZOOM_ROW       16       /* a block of samples and one more, for SIMD */
#define ZOOM_NFFT      (NMAX/ZOOM)      /* 12000, the FFT of that output */
#define ZOOM_BLK       (NWAVE/ZOOM)     /* 10112, the blocks of samples in a signal */
#define ZOOM_GAINS     480      /* bins from the middle of the band to its ends, and some more */

/* ==== 3  decoder settings ================================================== */

/* depth */
#define DEPTH_FAST      1
#define DEPTH_NORMAL    2
#define DEPTH_DEEP      3
#define DEPTH_DEFAULT   DEPTH_FAST

/* stages, named by the audio they use, in units of 0.288 s */
#define STAGE_EARLY    41
#define STAGE_MIDDLE   47
#define STAGE_FULL     50
#define STAGE_SAMPLES 3456
#define ROUND_STAGES    3       /* stages of depth 2; beyond it one more follows ... */
#define DEEP_STAGES     4       /*   ... or, with --extra-deep, three, and at depth 3 four */
#define TRACK_STAGES    2       /*   the first ones of these use the tracker, and so does the last one, after subtract_together */
#define EARLY_MAX_DT 0.396f     /* s: later signals are not complete at STAGE_MIDDLE */
#define PASSES_FAST     2       /* passes per stage at depth 1 ...             */
#define PASSES_FULL     3       /*   ... and at depths 2 and 3                 */
#define MAXPASS        18       /* sync8 calls per recording: at most 3 at the early
                                 * stage and 3 at the full one, which may run five times */

/* band searched, Hz */
#define BAND_LOW      200       /* the command line's band                     */
#define BAND_HIGH    4000
#define BAND_HIGH_DEFAULT 4007  /* default of set_default_decode_ft8_params    */
#define BAND_LOW_LIMIT  100     /* the decoder cannot go beyond these          */
#define BAND_HIGH_LIMIT 4910
#define BAND_MIN_WIDTH  100
#define BAND_MARGIN_LOW  20     /* spectrum kept beyond the band               */
#define BAND_MARGIN_HIGH 70
#define QSO_FREQ     1500       /* tried first ...                             */
#define QSO_NEAR    10.0f       /*   ... with everything this near to it       */
#define AGAIN_NEAR     20       /* half the band when decoding again           */

/* sync search: lags in spectra (1/4 symbol) */
#define SYNCMIN_EARLY  2.0f     /* threshold for candidates                    */
#define SYNCMIN_NORMAL 1.6f
#define SYNCMIN_DEEP   1.3f
#define SYNCMIN_TRACK  1.3f     /* with the channel tracker                    */
#define SYNC_LAG_MAX     62
#define SYNC_LAG_NEAR    10
#define SYNC_LAGS      (2*SYNC_LAG_MAX+1)
#define SYNC_LAG_START   12     /* lag 0 is a start 0.5 s into the slot        */
#define SYNC_PERCENTILE 0.40f   /* the bin that stands for no signal           */
#define MAXPRECAND (2*NH_SPEC)  /* candidates before duplicates are removed: 2 for each frequency */
#define MAXCAND         600     /*   ... and after                             */
#define CAND_FIELDS       3     /* frequency, time, sync strength              */
#define DUP_FREQ       4.0f     /* two candidates nearer than this in Hz ...   */
#define DUP_TIME      0.04f     /*   ... and s are one                         */

/* one candidate */
#define TIME_SEARCH      10     /* 5 ms steps, first search ...                */
#define TIME_REFINE       4     /*   ... and second                            */
#define NDELF            11     /* frequency offsets tried ...                 */
#define FREQ_STEP      0.5f     /*   ... this far apart in Hz                  */
#define FREQ_SEARCH    2.5f     /* the largest one                             */
#define NSYNC_REJECT      6     /* with at most this many good sync symbols a
                                 * candidate is given up                       */
#define NSYNC_WEAK       10     /* with at most this many it needs SNR_MIN     */
#define NLLR              4     /* sets of soft bits: 1, 2, 3 symbols, ratios  */
/* Second try of a signal that did not decode, a little beside the best time and frequency of its sync symbols: steps of
 * 5 ms and of SECOND_TRY_HZ. The first SECOND_TRIES at depth 2, all at depth 3. */
#define NSYNC_SECOND_TRY 10     /* least number of good sync symbols           */
#define SECOND_TRIES      4
#define SECOND_TRIES_DEEP 8
#define SECOND_TRY_HZ  0.25f
#define SECOND_TRY_STEPS {{-1,0}, {1,0}, {0,-1}, {0,1}, {-2,0}, {2,0}, {0,-2}, {0,2}}
#define SECOND_TRY_SETS   3     /* beside the frequency: soft bits from 2 and 3 symbols */
#define SECOND_TRY_OSD    0     /* OSD as at depth 2: more takes long and finds little */
#define LLR_SCALE     2.83f
#define LLR_LIMIT    3.0e38f    /* anything larger is no number                */
#define MAX_HARD_ERRORS  36
#define SNR_MIN     (-24.0f)    /* dB                                          */
#define SNR_NONE    (-99.0f)
#define SNR_BANDWIDTH_DB 27.0f  /* from a tone's bandwidth to 2500 Hz          */
#define SNR_NOISE_SCALE 3.0e6f
#define SNR_RATIO_MIN  0.1f     /* below this ...                              */
#define SNR_RATIO_FLOOR 0.001f  /*   ... the ratio counts as this              */
#define NOISE_TONE_SHIFT  4     /* the noise is measured on another tone       */
#define NOISE_TONES       7
#define QUAL_SCALE    60.0f     /* quality = 1 - (errors + distance)/60        */
#define EME_DELAY      2.0f     /* s                                           */
#define REUSE_CHANGE   1e-8     /* a failed candidate is tried again if its band
                                 * changed by more than this share of its energy, ... */
#define REUSE_CHANGE_DEEP 1e-4  /*   ... beyond depth 2 ...                    */
#define REUSE_CHANGE_LAST 1e-2  /*   ... and in the last stage of --extra-deep */
/* the even stages: the recording is made equally strong everywhere, see limit.c, and then each Hz of the band, see sync8.c */
#define EVEN_STAGES     2       /* the last ones of --extra-deep                */
#define LIMIT_NFFT   1024       /* 85 ms, and bins of 11.7 Hz                  */
#define LIMIT_REACH_BINS   {1, 0}       /* the surroundings of a bin in the first and the second of them: this many bins ... */
#define LIMIT_REACH_FRAMES {1, 3}       /*   ... and frames of 43 ms to each side */
#define LIMIT_LEAST  0.05f      /* they are at least this part of the mean     */
#define LIMIT_TINY  1e-20f
#define EVEN_PERCENTILE 75      /* the block that has gain 1 ...               */
#define EVEN_RANGE_DB  30.0f    /*   ... and the most that a weaker one is raised */
#define EVEN_TINY     1e-20f    /* keeps the logarithm finite                  */

/* noise baseline */
#define BASE_SEGMENTS    10
#define BASE_PERCENTILE  10
#define BASE_TERMS        5     /* of the polynomial                           */
#define BASE_POINTS    1000
#define BASE_RAISE_DB 0.65f
#define BASE_REF_DB   40.0f
#define FIT_MIN_POWER 1e-20     /* a term is left out if its mean square over the
                                 * points is no more than this                 */

/* belief propagation */
#define BP_MAX_ITER      30
#define BP_STALL          5     /* give up after this many rounds without gain */
#define BP_MIN_ITER      10     /*   ... but not before this one               */
#define BP_MIN_CHECKS    15     /*   ... nor with so few checks unsatisfied    */
#define BP_LEARNT         6     /* the round that tells the channel tracker what it has learnt. If it does not
                                 * converge, later ones are chaotic: rounding would change the messages */

/* ordered-statistics decoding */
#define OSD_MAX_TRIES     3     /* sets of soft bits tried after BP            */
#define OSD_TRIES_DEEP    2
#define OSD_PIVOT_EXTRA  20     /* columns past LDPC_K searched for a pivot    */
#define OSD_NT           40     /* parity bits looked at first ...             */
#define OSD_THETA        12     /*   ... and the most errors allowed in them   */
#define OSD_TAU          14     /* parity bits hashed to find triples          */
#define OSD_ROUNDING 1.0001f
#define OSD_ALWAYS    -1e9f     /* no limit to what the soft bits have to promise */
#define OSD_LEAST_MORE 12.0f    /* what they have to promise for more than the first set of them: 20 was the least that found a message in 163 slots */
#define INFO_STEPS       16     /* table of the information in a soft bit: steps for a log-likelihood ratio of 1 ... */
#define INFO_SIZE       256     /*   ... and all of them                       */
#define DECODE_FAILED    -1     /* the error correction found no codeword     */
#define CODE_WORDS        3     /* 64-bit words of a codeword                  */
#define CODE_WORD_BITS   64
#define CODE_WORD_SHIFT   6     /* bit i is in word i >> CODE_WORD_SHIFT ...   */
#define CODE_WORD_MASK   (CODE_WORD_BITS-1)     /*   ... at i & CODE_WORD_MASK */
#define PARITY_BYTES     11     /* bytes of its parity bits                    */
#define BYTE_BITS         8
#define BYTE_VALUES     256
#define BYTE_MASK      0xff

/* channel tracker, see csrc/track_impl.h. The gain of the channel is one of TRK_LEVELS
 * amplitudes and TRK_PHASES phases. */
#define TRK_LLR        NLLR     /* number of its set of soft bits              */
#define TRK_PHASES       16
#define TRK_LEVELS        3
#define TRK_FAST          0     /* models: first one where the gain fades fast, ...  */
#define TRK_SLOW          1     /*   ... then slowly, ...                      */
#define TRK_SLOW_OFFSETS  1     /*   ... with this many frequency offsets each way ... */
#define TRK_LOOSE        (TRK_SLOW + 2*TRK_SLOW_OFFSETS + 1)    /*   ... then one where the phase says next to nothing, ... */
#define TRK_STEADY       (TRK_LOOSE + 1)        /*   ... then those where it does not fade, ... */
#define TRK_STEADY_OFFSETS 5
#define TRK_MODELS       (TRK_STEADY + 2*TRK_STEADY_OFFSETS + 1)
#define TRK_OFFSET     0.2f     /* one offset: radians per symbol, 0.2 Hz      */
#define TRK_FAST_STEP  0.8f     /* how much the phase wanders per symbol: standard deviation ... */
#define TRK_SLOW_STEP  0.4f
#define TRK_LOOSE_STEP 3.0f
#define TRK_STEADY_STEP 0.2f
#define TRK_FAST_STAY  0.5f     /*   ... and the probability that the amplitude stays */
#define TRK_SLOW_STAY  0.7f
#define TRK_LOOSE_STAY 0.5f
#define TRK_TAP_MIN    1e-4f    /* less likely steps are left out              */
#define TRK_EVEN_MAX   1e-7     /* a step whose second wave around the circle is less than this counts as a mean and one wave */
#define TRK_ROUNDS        2     /* rounds with what the error correction has learnt ... */
#define TRK_FEEDBACK   0.8f     /*   ... and the share of it that is used      */
#define TRK_FEEDBACK_MAX 8.0f
#define TRK_KNOWN     20.0f     /* log-likelihood ratio of a bit that is known a priori */
#define TRK_OSD_TRIES     2
/* What the soft bits of the tracker have to promise, or OSD is left out: their information in bits, of which a message needs 91,
 * less the least number of failed checks in BP. The least with which a message was found in 861 busy slots is given behind. */
#define TRK_LEAST_FIRST -15.0f  /* in the first round: -8                      */
#define TRK_LEAST_ROUNDS 5.0f   /* in the first round, for more rounds: 11     */
#define TRK_LEAST_LAST   8.0f   /* in the last round: 15                       */
#define TRK_LEAST_OTHERS 45.0f  /* in the first round, to try those of the decoder without the tracker, too */
#define TRIED_TRACKER     8     /* added to the depth for failed candidates that were tried with it */
#define TRK_TRIES         3     /* second tries, as below: at depth 2 ...      */
#define TRK_TRIES_DEEP   10     /*   ... and at depth 3                        */
#define TRK_TRY_STEPS {{-1,0}, {1,0}, {-2,0}, {2,0}, {-3,0}, {3,0}, {0,-1}, {0,1}, {0,-2}, {0,2}}
#define TRK_UNLIKELY   5.0f     /* models this much (e^5) less likely than the best are left out */
#define TRK_SNR_MIN    0.5f     /* signal to noise in a tone is taken as at least this ... */
#define TRK_SNR_MAX   40.0f     /*   ... and at most this                      */
/* The numbers of the tracker have to stay above the least normal one, 1e-38, below which processors are very slow. So the
 * likelihoods, which go down to e^-80, are multiplied by a power of 2, and gains less likely than this are left out. */
#define TRK_SCALE   0x1p110f
#define TRK_GAIN_MIN 1e-32f
#define TRK_PULSE      2.2f     /* a symbol with this many times the usual noise was hit by a pulse */
#define TRK_WEAK_TONES 6.4f     /* mean noise of the tones but the strongest, in units of one tone */
#define TRK_TONE_NOISE_MIN 0.8f /* least noise of one tone, relative to the mean */
/* A signal that does not decode is tried again as if other stations were in the way: with some tones that are hit by them,
 * then with other noise in each tone. */
#define TRK_HIT        0.05f    /* share of the tones that are hit ...         */
#define TRK_HIT_NOISE   5.0f    /*   ... and their noise, relative to the usual */
#define TRK_CALM        0.7f    /* the noise of a tone is the mean of this share of its powers, the weakest ... */
#define TRK_UNEVEN_MIN  0.3f    /*   ... but at least this, relative to the mean of the tones */
/* what a candidate has to reach: log of its probability against noise alone */
#define TRK_QUICK     15.0f     /* in the quick test                           */
#define TRK_FIRST     12.0f     /* with the model TRK_FAST                     */
#define TRK_ALL       25.0f     /* with all models                             */
/* a message with many errors has to explain the recording better than chance, less a margin,
 * as no model of the channel is exact: this much, and this share of the evidence for a signal */
#define TRK_CHECK_ERRORS 24
#define TRK_CHECK_SLACK 10.0f
#define TRK_CHECK_SHARE 0.01f
/* Some kinds of message are rare on the air, but random bits are often one: /R at a callsign, /P at both, R with a locator,
 * the contest messages, a callsign of 11 characters. Free text and telemetry can be any bits. These are checked from fewer
 * errors on, and have to be better than chance by this much */
#define TRK_CHECK_ERRORS_RARE 16
#define TRK_CHECK_LEAST_RARE 5.0f
#define TRK_CHECK_LEAST_TEXT 0.0f

/* Expected messages, see csrc/memory.c: what the stations of the last slots have sent, or would send next, is compared with what is
 * left of the audio. */
#define MEMORY_SLOTS      8     /* slots back                                  */
#define MEMORY_ANSWERS    3     /*   ... and for messages that ask for an answer */
#define MEMORY_MESSAGES (2*MAXDECODES)  /* kept per slot                       */
#define MEMORY_STATIONS 600     /* looked for in a slot                        */
#define MEMORY_PARTNERS   4     /* whom a station has called, its last ones    */
#define MEMORY_TEXTS   2048     /* expected of a station                       */
#define MEMORY_NEAR   10.0f     /* Hz: a station heard at two places further apart than this sends two signals */
#define MEMORY_DF         4     /* it is looked for around its last place, this many steps each way in frequency ... */
#define MEMORY_DT         4     /*   ... and in time ...                       */
#define MEMORY_HZ      0.5f     /*   ... of 0.5 Hz and 5 ms, ...               */
#define MEMORY_COARSE     2     /*   ... first only at every second one        */
#define MEMORY_GROUPS     4     /* the amplitudes of 1, 2, 4 and 8 symbols are added before they are squared */
#define MEMORY_CAP    12.0f     /* the most that one group can count, in units of the noise */
#define MEMORY_CHANCE    64     /* random messages that show what chance reaches ... */
#define MEMORY_CHANCE_COARSE 16 /*   ... and in the first look                 */
#define MEMORY_SEED   12345
#define MEMORY_REPORT_MIN (-26) /* dB: reports that are expected               */
#define MEMORY_REPORT_MAX  24
#define MEMORY_LOCATOR_BITS 14  /* 2^14 stations whose locator is kept         */
#define MEMORY_LOCATOR_TRIES 4  /* places for a station                        */
#define MEMORY_LOCATOR_HASH 2654435761u /* 2^32 by the golden ratio: spreads the callsigns over them */
/* What a message has to reach, in standard deviations of the random ones: all of it, and its second half alone, which has nothing but
 * parity and checksum, so that it is different for each text of a station. More for a report, as there are 51 of them, and for a call to
 * a station that it has not called before */
#define MEMORY_LEAST        6.0f
#define MEMORY_LEAST_HALF   4.0f
#define MEMORY_LEAST_STRICT 7.0f
#define MEMORY_LEAST_STRICT_HALF 5.5f
#define MEMORY_LEAST_COARSE 2.5f        /* in the first look                   */

/* a-priori decoding: QSO state and the types of known message */
#define QSO_STATES        6
#define AP_MAX_PASSES     5
#define AP_PASSES {2,2,2,5,5,3} /* passes for each QSO state                   */
#define AP_CQ             1     /* CQ ??? ???                                  */
#define AP_MYCALL         2     /* MyCall ??? ???                              */
#define AP_BOTH_CALLS     3     /* MyCall DxCall ???                           */
#define AP_RRR            4     /* MyCall DxCall RRR                           */
#define AP_73             5
#define AP_RR73           6     /* sent as a locator, as most programs do      */
#define AP_RR73_REPORT    7     /* sent as a report, as WSJT-X does from version 3.3 on; counts as AP_RR73 */
#define AP_UNKNOWN       99     /* marks a callsign that is not known          */
#define AP_WIDTH         75     /* Hz around the QSO frequency                 */
#define AP_LLR_GAIN   1.01f
#define HOUND_MAX_FREQ 950.0f

/* contest modes of WSJT-X */
#define CONTEST_NONE      0
#define CONTEST_NA_VHF    1
#define CONTEST_EU_VHF    2
#define CONTEST_FIELD_DAY 3
#define CONTEST_RTTY      4
#define CONTEST_WW_DIGI   5
#define CONTEST_FOX       6
#define CONTEST_HOUND     7
#define CONTEST_ARRL_DIGI 8

/* ==== 4  implementation limits ============================================= */

#define ENV_THREADS   "FT8_NTHREADS"
#define ENV_NOAVX2    "FT8_NOAVX2"
#define MEM_ALIGN        64     /* bytes                                       */
#define LANES             8     /* floats handled at once                      */
#define NCHK_PAD         88     /* LDPC_M rounded up to whole vectors          */
#define NBIT_PAD        176     /* LDPC_N rounded up to whole vectors          */
#define SYNC_BLOCK       64     /* bins handled at once by the sync search ... */
#define SYNC_ROW       (SYNC_BLOCK+2*LANES)     /*   ... and the tones above them */
#define SPEC_TASK        12     /* work per parallel task: spectra ...         */
#define BASE_TASK         8     /*   ... baseline spectra ...                  */
#define SYMBOL_TASK       8     /*   ... and symbols                           */
/* sorting, see csrc/rank_floats.c */
#define RADIX_INDEX_BITS 12
#define RADIX_MAX      (1<<RADIX_INDEX_BITS)
#define RADIX_BITS        8
#define RADIX_PASSES      4
#define FLOAT_INF_BITS 0x7f800000u  /* the bits of +infinity; larger ones, without sign, are NaNs */
#define FLOAT_SIGN_BIT 0x80000000u
#define NEGH (-3.4028235e38f)   /* below every float                           */
#define MAXDECODES      200     /* messages kept per recording                 */
#define MAX_RESULTS     200     /* messages printed                            */

/* ==== 5  text and callsigns ================================================ */

/* inside the decoder text has a fixed width and is padded with spaces */
#define MSGLEN           37     /* a message                                   */
#define CALLLEN          12     /* a callsign from the caller                  */
#define CALL13LEN        13     /* a callsign, with room for < and >           */
#define CALL11LEN        11     /* the longest callsign                        */
#define BASECALL_LEN      6     /* a callsign without prefix or suffix         */
#define GRID4LEN          4
#define GRID6LEN          6
#define FREE_TEXT_LEN    13
#define MAXWORDS         19     /* words of a message                          */
/* outside it, it ends with a NUL */
#define MSG_LENGTH      (MSGLEN+1)
#define CALLSIGN_LENGTH (CALLLEN+1)
#define GRID_LENGTH     (GRID6LEN+1)
#define AP_DUMMY_CALL   "KA1ABC"

/* callsign memory */
#define HASH10_BITS      10
#define HASH12_BITS      12
#define HASH22_BITS      22
#define HASH10_SIZE    1024
#define HASH12_SIZE    4096
#define MAXHASH        1000     /* callsigns with a 22-bit hash                */
#define MAXRECENT        10
#define MIN_CALL_LEN      3
#define HASH_BASE        38     /* characters in HASH_CHARS                    */
#define HASH_MULTIPLIER 47055833459ULL
#define HASH_PRODUCT_BITS 64    /* the hash is the upper bits of the product   */
#define HASHED_MIN_LEN    5     /* a callsign of 3 characters in < >           */
#define HASH_FILE_HEADER "# express8c hashtable v1\n"
#define HASH_FILE_COMMENT '#'
#define HASH_FILE_FIELDS  3     /* hash size, hash, callsign                   */
#define HASH_FILE_ROW   " %d %s\n"          /* after the hash size           */
#define HASH_FILE_SCAN  "%d %d %63s"        /* the 63 is HASH_WORD_LEN-1      */
#define HASH_LINE_LEN   128
#define HASH_WORD_LEN    64

/* alphabets */
#define HASH_CHARS      " 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ/"
#define CALL_CHARS_1    " 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"
#define CALL_CHARS_2    "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"
#define CALL_CHARS_3    "0123456789"
#define CALL_CHARS_4    " ABCDEFGHIJKLMNOPQRSTUVWXYZ"
#define FREE_TEXT_CHARS " 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ+-./?"
#define FREE_TEXT_BASE  42
#define FREE_TEXT_BYTES  9     /* 71 bits: 7 in the first byte, then 8 in each */
#define FREE_TEXT_FIRST_BITS 7
#define HEX_CHARS       "0123456789ABCDEF"
#define HEX_BASE        16
#define HEX_BITS         4

/* words with a meaning */
#define WORD_CQ         "CQ"
#define WORD_CQ_SP      "CQ "
#define WORD_CQ_MOD     "CQ_"   /* CQ with a modifier: "CQ DX" becomes CQ_DX   */
#define WORD_DE         "DE"
#define WORD_DE_SP      "DE "
#define WORD_QRZ        "QRZ"
#define WORD_QRZ_SP     "QRZ "
#define WORD_RRR        "RRR"
#define WORD_RR73       "RR73"
#define WORD_73         "73"
#define WORD_R_SP       "R "
#define WORD_TU         "TU;"
#define WORD_RR73_NEXT  "RR73;" /* DXpedition: one gets RR73, the next a report */
#define WORD_DXBASE     "$DX"
#define UNKNOWN_CALL    "<...>"
#define PLACEHOLDER_CALL "QU1RK"
#define BAD_CQ          "CQ <"
#define SUFFIX_P        "/P"
#define SUFFIX_R        "/R"
#define TEXT_BAD_UNPACK "failed unpack"
#define TEXT_BAD_MESSAGE "*** bad message ***                  "

/* ==== 6  message fields ==================================================== */

/* message types: i3, and n3 when i3 is 0 */
#define TYPE_BITS         3     /* bits of i3 and of n3                        */
#define N3_BIT           71     /* their place in the message                  */
#define I3_BIT           74
#define SUFFIX1_BIT      28     /* in a standard message: /R or /P at the first callsign, */
#define SUFFIX2_BIT      57     /*   at the second,                            */
#define ROGER_BIT        58     /*   R before what follows,                    */
#define GRID4_BIT        59     /*   and the locator or report                 */
#define CALL58_LONG 6278211847988224LL /* 38^10: with this number or more a callsign does not start with a blank */
#define I3_N3             0
#define I3_STANDARD       1     /* with /R                                     */
#define I3_STANDARD_P     2     /* with /P                                     */
#define I3_RTTY           3
#define I3_NONSTANDARD    4
#define I3_EU_VHF         5
#define I3_LAST           5
#define N3_FREE_TEXT      0
#define N3_DXPEDITION     1
#define N3_UNUSED         2
#define N3_FIELD_DAY      3     /* up to 16 transmitters                       */
#define N3_FIELD_DAY_2    4     /* 17 to 32                                    */
#define N3_TELEMETRY      5
#define N3_WSPR           6
#define N3_LAST           6

/* callsigns */
#define CALL_BITS        28
#define AP_CALL_BITS     29     /* a callsign and its /R or /P                 */
#define AP_END_BITS      19     /* message bits after two of them              */
#define NTOKENS     2063592     /* CQ, DE, QRZ and CQ with a modifier          */
#define MAX22       4194304     /* 22-bit hashes: 2^HASH22_BITS                */
#define TOKEN_DE          0
#define TOKEN_QRZ         1
#define TOKEN_CQ          2
#define TOKEN_CQ_NUM      3     /* CQ 000 ...                                  */
#define TOKEN_CQ_NUM_LAST 1002
#define TOKEN_CQ_ABC   1003     /* CQ with 1 to 4 letters ...                  */
#define TOKEN_CQ_ABC_LAST 532443
#define LETTER_BASE      27     /* a letter or a space                         */
#define ALNUM_BASE       36     /* a digit or a letter                         */
#define DIGIT_BASE       10
#define LETTERS_2  (LETTER_BASE*LETTER_BASE)            /* place values in a callsign */
#define LETTERS_3  (LETTER_BASE*LETTER_BASE*LETTER_BASE)
#define CALL58_BITS      58     /* a whole callsign                            */
#define CALL_AREA_MIN     2     /* place of the digit of a standard callsign: 2nd ... */
#define CALL_AREA_MAX     3     /*   ... or 3rd character                      */
#define CALL_SUFFIX_MAX   3     /* letters after it                            */
#define CQ_NUM_DIGITS     3     /* CQ 000 to CQ 999                            */
#define CQ_ABC_LEN        4     /* CQ A to CQ ZZZZ                             */
#define CQ_SHIFT_WORDS   12     /* words moved when CQ and its modifier become one */

/* grid locators */
#define GRID_FIELDS      18     /* A to R                                      */
#define GRID_SUBSQUARES  24     /* A to X                                      */
#define GRID_SUBSQ_OPT   25     /*   ... or none                               */
#define GRID_FIELD_LAST 'R'
#define GRID_SUBSQUARE_LAST 'X'
#define GRID_DIGITS_2  (DIGIT_BASE*DIGIT_BASE)          /* place values in a locator */
#define GRID_LETTER_1  (GRID_FIELDS*GRID_DIGITS_2)
#define SUBSQUARES_2   (GRID_SUBSQUARES*GRID_SUBSQUARES)
#define SUBSQ_OPT_2    (GRID_SUBSQ_OPT*GRID_SUBSQ_OPT)
#define GRID4_BITS       15
#define GRID6_BITS       25
#define MAXGRID4      32400     /* 18*18*10*10; larger values are reports      */
#define MAXGRID6   18662400     /* 18*18*10*10*24*24                           */

/* reports, after MAXGRID4 */
#define REPORT_BLANK      1
#define REPORT_RRR        2
#define REPORT_RR73       3
#define REPORT_73         4
#define REPORT_FIRST      5     /* a number from here on: dB + REPORT_OFFSET   */
#define REPORT_OFFSET    35
#define REPORT_LEN        3     /* sign and two digits                         */
#define REPORT_MAX       50     /* reports of -50 to -31 dB are sent as 51 to 70 */
#define REPORT_WRAP     101
#define REPORT_WRAP_MIN (-50)
#define REPORT_WRAP_MAX (-31)

/* words of each kind of message */
#define DXP_WORDS         5
#define FD_WORDS_MIN      4
#define FD_WORDS_MAX      5     /* with R                                      */
#define WSPR_WORDS        2
#define WSPR_WORDS_GRID   3
#define STD_WORDS_MIN     2
#define STD_WORDS_MAX     4     /* with R                                      */
#define RTTY_WORDS_MIN    4
#define RTTY_WORDS_MAX    6     /* with TU; and R                              */
#define NONSTD_WORDS_MIN  2
#define NONSTD_WORDS_MAX  3
#define VHF_WORDS_MIN     4
#define VHF_WORDS_MAX     5     /* with R                                      */
/* DXpedition */
#define DXP_REPORT_BITS   5     /* (dB + 30)/2                                 */
#define DXP_REPORT_OFFSET 30
#define DXP_REPORT_MAX   31
/* ARRL Field Day */
#define FD_SECTIONS      86
#define AREA_LEN          3     /* characters of a section, state or serial area */
#define FD_TX_BITS        4
#define FD_TX_PER_TYPE   16
#define FD_TX_MAX        32
#define FD_ENTRY_LEN      3     /* two digits and the class                    */
#define FD_SECTION_MIN    2     /* characters of the shortest section          */
#define FD_CLASS_BITS     3
#define FD_SECTION_BITS   7
#define FD_SECTIONS_NAMES { \
    "AB ", "AK ", "AL ", "AR ", "AZ ", "BC ", "CO ", "CT ", "DE ", "EB ", "EMA", "ENY", "EPA", "EWA", "GA ", \
    "GH ", "IA ", "ID ", "IL ", "IN ", "KS ", "KY ", "LA ", "LAX", "NS ", "MB ", "MDC", "ME ", "MI ", "MN ", \
    "MO ", "MS ", "MT ", "NC ", "ND ", "NE ", "NFL", "NH ", "NL ", "NLI", "NM ", "NNJ", "NNY", "TER", "NTX", \
    "NV ", "OH ", "OK ", "ONE", "ONN", "ONS", "OR ", "ORG", "PAC", "PR ", "QC ", "RI ", "SB ", "SC ", "SCV", \
    "SD ", "SDG", "SF ", "SFL", "SJV", "SK ", "SNJ", "STX", "SV ", "TN ", "UT ", "VA ", "VI ", "VT ", "WCF", \
    "WI ", "WMA", "WNY", "WPA", "WTX", "WV ", "WWA", "WY ", "DX ", "PE ", "NB "}
/* telemetry: 18 hexadecimal digits */
#define TELEMETRY_DIGITS 18
#define TELEMETRY_GROUP   6
#define TELEMETRY_GROUPS  3
#define TELEMETRY_NONE  (-99)   /* a group that is not a number                */
#define TELEMETRY_BITS_1 23
#define TELEMETRY_BITS   24
/* WSPR-type messages */
#define WSPR_DBM_BITS     5
#define WSPR_DBM_MAX     60
#define WSPR_DBM_SCALE  0.3
#define WSPR_DBM_NUM   10.0     /* a step of the power is 10/3 dB              */
#define WSPR_DBM_DEN    3.0
#define WSPR_DBM_LEN      2     /* digits                                      */
#define WSPR_AFFIX_LEN    3     /* characters of a prefix or suffix            */
#define WSPR_CALL_MIN     5     /* length of a callsign with one ...           */
#define WSPR_CALL_MAX    10
#define WSPR_HASHED_MAX  12     /*   ... and of a hashed one                   */
#define WSPR_PREFIX_BITS 16
#define WSPR_PREFIXES 46656     /* 36^3; larger values are suffixes            */
#define WSPR_FILL_BITS   21
#define WSPR_KIND_BIT    48     /* two bits that tell the kinds apart          */
#define WSPR_KIND_GRID    1     /* callsign, grid, power                       */
#define WSPR_KIND_AFFIX   2     /* callsign with prefix or suffix, power       */
#define WSPR_KIND_HASHED  3     /* hashed callsign, 6-character grid           */
#define WSPR_HASHED_CODE  2     /* binary 010, from bit 47                     */
#define WSPR_HASHED_BITS  3
/* RTTY Roundup */
#define RTTY_STATES     171
#define RTTY_STATE_BASE 8000    /* smaller values are serial numbers           */
#define RTTY_REPORT_BITS  3
#define RTTY_REPORT_MAX   7
#define RTTY_REPORT_LEN   3
#define RTTY_REPORT_BASE 509    /* 529 to 599 are sent as 0 to 7               */
#define RTTY_REPORT_FIRST 2     /* the middle digit of the lowest              */
#define RTTY_SERIAL_LEN   4
#define RTTY_EXCH_BITS   13
#define RTTY_STATES_NAMES { \
    "AL ", "AK ", "AZ ", "AR ", "CA ", "CO ", "CT ", "DE ", "FL ", "GA ", "HI ", "ID ", "IL ", "IN ", "IA ", \
    "KS ", "KY ", "LA ", "ME ", "MD ", "MA ", "MI ", "MN ", "MS ", "MO ", "MT ", "NE ", "NV ", "NH ", "NJ ", \
    "NM ", "NY ", "NC ", "ND ", "OH ", "OK ", "OR ", "PA ", "RI ", "SC ", "SD ", "TN ", "TX ", "UT ", "VT ", \
    "VA ", "WA ", "WV ", "WI ", "WY ", "NB ", "NS ", "QC ", "ON ", "MB ", "SK ", "AB ", "BC ", "NWT", "NF ", \
    "LB ", "NU ", "YT ", "PEI", "DC ", "DR ", "FR ", "GD ", "GR ", "OV ", "ZH ", "ZL ", "X01", "X02", "X03", \
    "X04", "X05", "X06", "X07", "X08", "X09", "X10", "X11", "X12", "X13", "X14", "X15", "X16", "X17", "X18", \
    "X19", "X20", "X21", "X22", "X23", "X24", "X25", "X26", "X27", "X28", "X29", "X30", "X31", "X32", "X33", \
    "X34", "X35", "X36", "X37", "X38", "X39", "X40", "X41", "X42", "X43", "X44", "X45", "X46", "X47", "X48", \
    "X49", "X50", "X51", "X52", "X53", "X54", "X55", "X56", "X57", "X58", "X59", "X60", "X61", "X62", "X63", \
    "X64", "X65", "X66", "X67", "X68", "X69", "X70", "X71", "X72", "X73", "X74", "X75", "X76", "X77", "X78", \
    "X79", "X80", "X81", "X82", "X83", "X84", "X85", "X86", "X87", "X88", "X89", "X90", "X91", "X92", "X93", \
    "X94", "X95", "X96", "X97", "X98", "X99"}
/* nonstandard callsigns */
#define NONSTD_RRR        1
#define NONSTD_RR73       2
#define NONSTD_73         3
#define NONSTD_REPORT_BITS 2
#define NONSTD_CQ_MIN     5     /* length of the shortest callsign after CQ    */
/* EU VHF contest: a report of 52 to 59 and a serial number, 520001 to 594095 */
#define VHF_EXCH_MIN 520001
#define VHF_EXCH_MAX 594095
#define VHF_EXCH_DIV  10000
#define VHF_REPORT_BASE  52
#define VHF_EXCH_LEN      6
#define VHF_REPORT_BITS   3
#define VHF_SERIAL_BITS  11
#define VHF_SERIAL_MAX 2047

/* ==== 7  command line, files and exit codes ================================ */

/* exit codes */
#define EXIT_OK            0
#define EXIT_BAD_INPUT     1    /* decoder: the WAV; encoder: an option        */
#define EXIT_USAGE         2
#define ENCODE_NOT_POSSIBLE 51
#define OUTPUT_ERROR      60
#define INPUT_ERROR       70
#define WAVEFORM_ERROR   100
#define BAD_MESSAGE_COUNT (-1)  /* seen as 255                                 */

/* decoder */
#define OPT_PNG          "--png"
#define OPT_PNG_FILE     "--png="
#define OPT_REFINE_FIX   "--refine-fix"
#define OPT_EXTRA_DEEP   "--extra-deep"
#define OPT_JSON         "--json"
#define OPT_CTY          "--cty.dat"    /* add the country of the caller, ...  */
#define OPT_CTY_FILE     "--cty.dat="   /*   ... from another file             */
#define CTY_FILE         "cty.dat"      /* next to the program ...             */
#define CTY_SOURCE       "../../" CTY_FILE  /*   ... or, for the example, two folders up */
#define ENV_SPECTROGRAM  "FT8_SPECTROGRAM"
#define EXT_WAV          ".wav"
#define EXT_PNG          ".png"
#define PATH_LEN         1024
#define NS_TO_S          1e-9
#define CSV_HEADER "filename, index, message, sync, SNR, dr, freq, nap, qual"
#define CSV_ROW    "%s, %zu, %s, %.1f, %d%s, %.1f, %.1f, %d, %.2f"
#define CSV_COUNTRY_HEADER ", country"     /* with --cty.dat, the last column     */
#define CSV_COUNTRY        ", %s"
#define EXTRA_DEEP_MARK  "*"    /* deep search: after the SNR of a message that only --extra-deep finds */
#define EXPECTED_MARK    "^"    /* confirmed prediction: after the SNR of a message that was only found because it was expected */
/* with --json: one object per message, on a line of its own. File or slot first, then the message with JSON_ROW */
#define JSON_FILE_ROW    ", \"index\": %zu, "
#define JSON_ROW         ", \"snr\": %d, \"dt\": %.1f, \"freq\": %.1f, \"sync\": %.1f, \"quality\": %.2f, \"extra_deep\": %s, \"expected\": %s"
#define JSON_CALLER_ROW  ", \"caller\": {\"callsign\": "    /* the callsign, then: */
#define JSON_COUNTRY_ROW ", \"prefix\": \"%s\", \"continent\": \"%s\", \"cq_zone\": %d, \"itu_zone\": %d, \"latitude\": %.2f, " \
                         "\"longitude\": %.2f, \"utc_offset\": %g, \"wae_only\": %s"

/* cty.dat, see cty.c */
#define CTY_FIELDS       8      /* that end with a colon, before the prefixes of a country */
#define CTY_SPACE        " \t\r\n"
#define CTY_MARKS        "([<{~"
#define CTY_CALL_LEN     16     /* longest callsign and the NUL                */
#define CTY_WORDS        6      /* of a message; more do not matter            */
#define CTY_DIGITS       "0123456789"
#define CTY_LETTERS      "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
#define CTY_NO_PREFIX_LETTERS CTY_DIGITS "AMPQR"        /* after a slash alone: says nothing about the country ... */
#define CTY_NO_PREFIX {"FD", "FF", "AM", "MM", "LH", "LT", "LGT"}       /*   ... nor do these, nor QRP */

/* encoder */
#define CMD_FT8          "ft8"
#define CMD_MULTIFT8     "multift8"
#define OPT_HELP         "help"
#define OPT_VERBOSE      "verbose"
#define OPT_SAMPLE_RATE  "sample-rate"
#define OPT_BASEBAND     "baseband"
#define OPT_SPEEDUP      "speedup"
#define OPT_SINGLE_CHANNEL "single-channel"
#define OPT_SPACING      "spacing"
#define ARG_OUTPUT       "output-file-name"
#define ARG_SOURCE       "source-file-name"
#define ARG_MESSAGE      "message"
#define VALUE_NUMBER     " N"   /* kinds of option value, as the help shows them */
#define VALUE_REAL       " F"
#define VALUE_TEXT       " STRING"
#define VALUE_OFF        "false"
#define OPTION_SHORT_LEN 4      /* "-x, "                                      */
#define STD_STREAM       "-"    /* standard input or output                    */
#define SAMPLE_RATE_LOW  FT8_FS
#define SAMPLE_RATE_HIGH 48000
#define SAMPLE_RATE_DEFAULT SAMPLE_RATE_HIGH
#define BASEBAND_MIN     51.0   /* Hz                                          */
#define BASEBAND_FT8     1500
#define BASEBAND_MULTIFT8 235
#define SPACING_DEFAULT  55     /* Hz                                          */
#define SPEEDUP_DEFAULT  1
#define MULTIFT8_MAX_MESSAGES 255
#define MAX_MSG_PARTS    16     /* words of a message on the command line      */
#define INPUT_LINE_LEN   64
#define MAX_NUM_SYMBOLS  250    /* size of the tone buffers                    */
#define OPTION_TEXT_LEN  63
#define OPTION_ERROR_LEN 2000
#define FILE_MODE        0755
#define USAGE_PREFIX     "usage: "
#define DECIMAL          10
/* why an option value was not accepted */
#define VALUE_MISSING     1
#define VALUE_BAD_INTEGER 2
#define VALUE_BAD_NUMBER  3
#define VALUE_BAD_KIND    4
/* why a command line was not accepted */
#define PARSE_NO_OPTIONS  1
#define PARSE_EMPTY       2
#define PARSE_UNKNOWN     3
#define PARSE_REPEATED    4
#define PARSE_BAD_VALUE   5
#define PARSE_NO_VALUE    6
#define PARSE_MISSING     7

/* WAV files */
#define WAV_RIFF         "RIFF"
#define WAV_WAVE         "WAVE"
#define WAV_FMT          "fmt "
#define WAV_DATA         "data"
#define WAV_TAG_LEN       4
#define WAV_RIFF_LEN     12     /* RIFF, size, WAVE                            */
#define WAV_CHUNK_LEN     8     /* tag, size                                   */
#define WAV_FMT_LEN      16
#define WAV_FMT_CHANNELS  2     /* byte offsets in the fmt chunk               */
#define WAV_FMT_RATE      4
#define WAV_FMT_BITS     14
#define WAV_FMT_START    "\x10\x00\x00\x00\x01\x00"  /* length 16, format 1 (PCM) */
#define WAV_BITS_16      "\x10\x00"
#define WAV_HEADER_REST  36     /* bytes of the header after the first size    */
#define SAMPLE_BITS      16
#define SAMPLE_BYTES      2
#define SAMPLE_MAX    32767

/* ==== 8  spectrogram and PNG ======================================================= */

/* settings in the environment, and their defaults */
#define ENV_SPEC_FMIN     "FT8_SPEC_FMIN"
#define ENV_SPEC_FMAX     "FT8_SPEC_FMAX"
#define ENV_SPEC_MIN      "FT8_SPEC_MIN"
#define ENV_SPEC_MAX      "FT8_SPEC_MAX"
#define ENV_SPEC_FLATTIME "FT8_SPEC_FLATTIME"
#define ENV_SPEC_ROWPX    "FT8_SPEC_ROWPX"
#define ENV_SPEC_MARKS    "FT8_SPEC_MARKS"
#define ENV_SPEC_LABELS   "FT8_SPEC_LABELS"
#define ENV_SPEC_BOX      "FT8_SPEC_BOX"
#define ENV_SPEC_SYNC     "FT8_SPEC_SYNC"
#define ENV_SPEC_RULER    "FT8_SPEC_RULER"
#define ENV_SPEC_SYNCMAX  "FT8_SPEC_SYNCMAX"
#define ENV_SPEC_SYNCH    "FT8_SPEC_SYNCH"
#define ENV_SPEC_DEBUG    "FT8_SPEC_DEBUG"
#define SPEC_FMIN_HZ      0.0f
#define SPEC_FMAX_HZ   4000.0f
#define SPEC_MIN_DB     (-8.0f)
#define SPEC_MAX_DB      24.0f
#define SPEC_ROWPX        2.0f
#define SPEC_ROWPX_MAX    8
#define SPEC_SYNCMAX      6.0f
#define SPEC_SYNCMAX_MIN  0.1f
#define SPEC_SYNCH       90.0f
#define SPEC_SYNCH_MIN    8     /* no curve if it would be lower than this     */
#define SPEC_ON           1.0f
#define SPEC_OFF          0.0f

/* noise reference */
#define SPEC_P10_TO_MEAN (1.0f/0.105361f)  /* 10th percentile of noise power to its mean */
#define SPEC_MEDIAN_DB    1.6f  /* median of noise, dB below the mean          */
#define SPEC_SILENT      1e-6f  /* a row is silent below this share of the median */
#define SPEC_MIN_ROWS     8
#define SPEC_MIN_FFTS     4     /* recordings shorter than this are drawn whole */
#define SPEC_QUANTILE    10     /* 1/10                                        */
#define SPEC_TINY       1e-20f
#define SPEC_MIN_SPAN    1e-6f  /* dB                                          */

/* picture */
#define SPEC_MARGIN      20     /* height of the frequency scale, pixels       */
#define SPEC_RULER_END 6000     /* Hz                                          */
#define SPEC_TICK       100
#define SPEC_TICK_LABEL 500
#define SPEC_TICK_LEN     2
#define SPEC_TICK_LEN_LABEL 5
#define SPEC_RULER_TEXT_Y 8
#define SPEC_LABEL_STEP  20
#define SPEC_LABEL_GAP    4
#define SPEC_LABEL_CHARS 48
#define SPEC_LABEL_EDGE   3     /* a label is this much narrower than the picture */
#define SPEC_NUMBER_LEN  12     /* room for a number                           */
#define SPEC_DIM          3     /* the background of the sync curve is 1/3 as bright */
#define SPEC_DASH         3
#define GLYPH_W           6
#define GLYPH_H           9
#define GLYPH_ADV         7     /* from one character to the next              */
#define GLYPH_FIRST      32     /* ASCII codes in the font                     */
#define GLYPH_LAST       95
#define GLYPH_COUNT     (GLYPH_LAST-GLYPH_FIRST+1)

/* palette: a gradient, then fixed colours */
#define PALETTE_SIZE    256
#define RGB               3
#define GRADIENT_SIZE   248
#define COL_RULER       248     /* background of the frequency scale           */
#define COL_TICK        249
#define COL_TEXT        250
#define COL_TEXT_HOT    251
#define COL_TEXT_BACK   252
#define COL_BOX         253
#define COL_SYNC        254
#define COL_THRESHOLD   255
#define GRADIENT { \
    { 0.00f,   0,   0,  36 }, { 0.18f,   8,  16, 150 }, { 0.38f,  22,  36, 210 }, \
    { 0.55f,  70, 110, 205 }, { 0.66f, 170, 185, 190 }, { 0.76f, 236, 232, 120 }, \
    { 0.86f, 255, 224,  40 }, { 0.94f, 255, 150,  10 }, { 1.00f, 214,  26,  20 } }
#define RGB_RULER       {  0,   0,   0}
#define RGB_TICK        {190, 190, 190}
#define RGB_TEXT        {255, 255, 255}
#define RGB_TEXT_HOT    {255,  60,  60}
#define RGB_TEXT_BACK   { 12,  12,  28}
#define RGB_BOX         {255,   0, 255}
#define RGB_SYNC        {255, 255, 255}
#define RGB_THRESHOLD   {140, 140, 150}

/* PNG files */
#define PNG_SIGNATURE   {137,'P','N','G','\r','\n',26,'\n'}
#define PNG_SIGNATURE_LEN 8
#define PNG_IHDR        "IHDR"
#define PNG_PLTE        "PLTE"
#define PNG_IDAT        "IDAT"
#define PNG_IEND        "IEND"
#define PNG_TAG_LEN       4
#define PNG_CHUNK_LEN     8     /* length, tag                                 */
#define PNG_CRC_LEN       4
#define PNG_IHDR_LEN     13
#define PNG_IHDR_HEIGHT   4     /* byte offsets in it, after the width at 0    */
#define PNG_IHDR_DEPTH    8
#define PNG_IHDR_COLOR    9     /* the rest is 0: deflate, no filter, not interlaced */
#define PNG_BIT_DEPTH     8
#define PNG_COLOR_PALETTE 3
#define CRC32_POLY    0xEDB88320u
#define CRC32_START   0xffffffffu
#define ADLER_MOD     65521
#define ZLIB_CMF       0x78
#define ZLIB_FLG       0x01
#define ZLIB_HEADER_LEN   2
#define DEFLATE_MAX   65535     /* bytes in a stored block                     */
#define DEFLATE_HEADER_LEN 5
#define ADLER_LEN         4

/* ==== 9  mathematics ======================================================= */

#define PI              3.14159265358979323846
#define TWO_PI          6.283185307179586476925
#define ONE_OVER_TWO_PI 0.15915494309189533577
#define HALF_SQRT2      0.70710678f     /* cos 45                              */
#define DB_PER_BEL     10.0f            /* dB = 10 log10(ratio) ...            */
#define BEL_PER_DB      0.1f            /*   ... and ratio = 10^(dB/10)        */
#define PERCENT         0.01f

/* e^x: 2^n times a polynomial of x less n ln 2, which is subtracted in two parts */
#define LN2         0.693147180559945309417
#define ONE_OVER_LN2 1.44269504f
#define SQRT2       1.41421356237309504880
#define LN2_A       0.693359375f
#define LN2_B      -2.12194440e-4f
#define EXP_X3      1.66666667e-1f
#define EXP_X4      4.31e-2f            /* a little more than 1/24, for the terms left out */
#define EXP_MIN    -80.0f               /* anything less counts as this        */
#define FLOAT_EXP_SHIFT 23              /* the exponent in the bits of a float */
#define FLOAT_TINY  1e-37f
#define DOUBLE_EXP_SHIFT 52             /* the same for a double, its offset, the bits of the fraction and of 1.0 */
#define DOUBLE_EXP_BIAS 1023
#define DOUBLE_FRACTION 0x000FFFFFFFFFFFFFULL
#define DOUBLE_ONE  0x3FF0000000000000ULL
#define TRK_TINY    1e-200              /* products of probabilities go into a logarithm below this */

/* tanh x = x (P1 + P3 x^2 + ... + P13 x^12)/(Q0 + Q2 x^2 + Q4 x^4 + Q6 x^6) for
 * |x| <= TANH_LIMIT; beyond it tanh is 1 to float accuracy */
#define TANH_LIMIT  7.90531110763549805f
#define TANH_P1     4.89352455891786e-03f
#define TANH_P3     6.37261928875436e-04f
#define TANH_P5     1.48572235717979e-05f
#define TANH_P7     5.12229709037114e-08f
#define TANH_P9    -8.60467152213735e-11f
#define TANH_P11    2.00018790482477e-13f
#define TANH_P13   -2.76076847742355e-16f
#define TANH_Q0     4.89352518554385e-03f
#define TANH_Q2     2.26843463243900e-03f
#define TANH_Q4     1.18534705686654e-04f
#define TANH_Q6     1.19825839466702e-06f

/* atanh in straight pieces, as in WSJT-X: (x - offset)/slope between the limits,
 * and ATANH_MAX above the last one */
#define ATANH_LIMIT_1  0.664f
#define ATANH_LIMIT_2  0.9217f
#define ATANH_LIMIT_3  0.9951f
#define ATANH_LIMIT_4  0.9998f
#define ATANH_OFFSET_2 0.4064f          /* the first piece starts at 0         */
#define ATANH_OFFSET_3 0.8378f
#define ATANH_OFFSET_4 0.9914f
#define ATANH_SLOPE_1  0.83f
#define ATANH_SLOPE_2  0.322f
#define ATANH_SLOPE_3  0.0524f
#define ATANH_SLOPE_4  0.0012f
#define ATANH_MAX      7.0f

/* sine and cosine: x less the nearest multiple of pi/2, which is subtracted in
 * three parts, then a polynomial */
#define TWO_OVER_PI 0.636619772367581f
#define HALF_PI_A   1.5703125f
#define HALF_PI_B   4.837512969970703e-4f
#define HALF_PI_C   7.549789948768648e-8f
#define SIN_X3     -1.6666654611e-1f
#define SIN_X5      8.3321608736e-3f
#define SIN_X7     -1.9515295891e-4f
#define COS_X2     -0.5f
#define COS_X4      4.166664568298827e-2f
#define COS_X6     -1.388731625493765e-3f
#define COS_X8      2.443315711809948e-5f
#define SIGN_SHIFT 30                   /* from bit 1 to the sign bit of a float */

/* cos and -sin of 2 pi a k/32: tones k = 0..7, a = 0..3 */
#define DFT32_COS { \
    {1,1,1,1}, {1,.98078528f,.92387953f,.83146961f}, {1,.92387953f,.70710678f,.38268343f}, {1,.83146961f,.38268343f,-.19509032f}, \
    {1,.70710678f,0,-.70710678f}, {1,.55557023f,-.38268343f,-.98078528f}, {1,.38268343f,-.70710678f,-.92387953f}, {1,.19509032f,-.92387953f,-.55557023f}}
#define DFT32_SIN { \
    {0,0,0,0}, {0,-.19509032f,-.38268343f,-.55557023f}, {0,-.38268343f,-.70710678f,-.92387953f}, {0,-.55557023f,-.92387953f,-.98078528f}, \
    {0,-.70710678f,-1,-.70710678f}, {0,-.83146961f,-.92387953f,-.19509032f}, {0,-.92387953f,-.70710678f,.38268343f}, {0,-.98078528f,-.38268343f,.83146961f}}

/* counting the set bits of a word: alternate bits, pairs, nibbles and bytes */
#define BITS_ALTERNATE 0x5555555555555555ULL
#define BITS_PAIRS     0x3333333333333333ULL
#define BITS_NIBBLES   0x0F0F0F0F0F0F0F0FULL
#define BITS_BYTES     0x0101010101010101ULL
#define BITS_LOW_HALF  0x00000000FFFFFFFFULL    /* start of a 64x64 bit transposition */

/* ==== 10  KiwiSDR example, in examples/kiwi-sdr-skimmer =================== */

/* command line */
#define KIWI_OPT_DEPTH     "--depth"
#define KIWI_OPT_LIST      "--list"
#define KIWI_OPT_USER      "--user"
#define KIWI_OPT_PASSWORD  "--password"
#define KIWI_OPT_CENTRE    "--cf"
#define KIWI_OPT_WIDTH     "--bw"
#define KIWI_OPT_SAVE      "--save"
#define KIWI_OPT_OUTPUT    "--output"
#define KIWI_OPT_HELP      "--help"
/* the usual FT8 frequencies of the bands a KiwiSDR receives, in kHz */
#define KIWI_BANDS { {"160m", 1840}, {"80m", 3573}, {"60m", 5357}, {"40m", 7074}, {"30m", 10136}, \
                     {"20m", 14074}, {"17m", 18100}, {"15m", 21074}, {"12m", 24915}, {"10m", 28074} }
#define KIWI_BAND_EXAMPLE  "20m"
#define KIWI_FREQ_EXAMPLE  14074.0
#define KIWI_FREQ_MIN        100.0
#define KIWI_FREQ_MAX      32000.0
#define KIWI_CENTRE_DEFAULT 1500    /* Hz above the dial frequency             */
#define KIWI_WIDTH_DEFAULT  2400
#define KIWI_WIDTH_MIN       100
#define KIWI_PASSBAND_MAX   6000    /* half the sample rate                    */
#define KIWI_USER_DEFAULT  "express8c"  /* shown in the receiver's list of users */
#define KIWI_LIST_FILE     "kiwi_receivers.txt"                 /* next to the program ... */
#define KIWI_LIST_SOURCE   "examples/kiwi-sdr-skimmer/" KIWI_LIST_FILE  /*   ... or here */
#define KIWI_SAVE_NAME     "/%y%m%d_%H%M%S" EXT_WAV   /* start of the slot, UTC */
#define KIWI_DEPTH_DEFAULT DEPTH_DEEP
#define KIWI_ROW           "%02d%02d%02d %4d%-1s%5.1f %5.0f ~  "      /* as in WSJT-X; %-1s: a mark or empty; then the message: */
#define KIWI_MESSAGE       "%s\n"
#define KIWI_MESSAGE_COUNTRY "%-22s  %s\n"                          /* with --cty.dat, if the country is known */
#if defined _WIN32
#define PLATFORM "Windows"
#elif defined __aarch64__
#define PLATFORM "Linux arm64"
#else
#define PLATFORM "Linux"
#endif
/* the file of --output: every line starts with the time and one of these kinds */
#define KIWI_LOG_TIME      "%Y-%m-%d %H:%M:%S"
#define KIWI_LOG_START     "%s  %-5s  "
#define KIWI_LOG_BEGIN     "start"      /* version and settings                  */
#define KIWI_LOG_NOTE      "note"       /* what stderr tells: connections, errors */
#define KIWI_LOG_SLOT      "slot"       /* a decoded slot; the time is its start, also for the next two */
#define KIWI_LOG_MESSAGE   "msg"
#define KIWI_LOG_SKIP      "skip"       /* a slot that was not decoded           */
#define KIWI_LOG_COLUMNS   "msg: SNR in dB (" EXTRA_DEEP_MARK " deep search, only extra deep found it, " EXPECTED_MARK " confirmed prediction), time offset in s, Hz, sync, quality, message | country"
#define KIWI_LOG_SLOT_ROW  "receiver=%s level=%.0f received=%.2f delay=%.2f rms=%.0f peak=%d messages=%zu decode_s=%.2f ready_s=%.1f"
#define KIWI_LOG_ROW       "%4d%-1s %5.1f %6.1f %5.1f %5.2f  %s%s%s"
#define KIWI_JSON_TIME     "{\"time\": \"%Y-%m-%dT%H:%M:%SZ\", \"receiver\": "
#define KIWI_JSON_ROW      ", \"level_dbm\": %.0f, \"received\": %.2f, \"dial_khz\": %.3f, \"rf_khz\": %.3f, "

/* sizes */
#define KIWI_HOST_LEN       256
#define KIWI_URL_LEN        512
#define KIWI_NAME_LEN        64     /* user name, password                     */
#define KIWI_JSON_TIME_LEN   64     /* KIWI_JSON_TIME filled in                */
#define KIWI_LABEL_LEN      280     /* host:port                               */
#define KIWI_REASON_LEN     900
#define KIWI_TELL_LEN      1400
#define KIWI_LOG_TIME_LEN    32
#define KIWI_COMMAND_LEN    320
#define KIWI_MSG_LEN       2048
#define KIWI_CHUNK         2048     /* samples handled at a time               */
#define KIWI_LIST_GROW      256     /* receivers                               */
#define KIWI_QUEUE            2     /* slots that wait to be decoded           */

/* times */
#define SLOT_SECONDS         15
#define MS_PER_S           1000
#define NS_PER_MS       1000000
#define KIWI_STEP_MS        100     /* wait at most this long for the network  */
#define KIWI_KEEPALIVE_MS  1000
#define KIWI_CONNECT_MS   30000     /* lookup, connection and login            */
#define KIWI_CONNECT_LIST_MS 10000  /*   ... with others left to try           */
#define KIWI_STALL_MS     10000     /* no audio for this long: reconnect       */
#define KIWI_BACKOFF_MIN_MS 2000    /* pauses between attempts, doubled each time */
#define KIWI_BACKOFF_MAX_MS 60000
#define KIWI_ADDRESS_MS    5000     /* the receiver looks up its own address   */
#define KIWI_BUSY_MS      30000     /* the receiver is full or down            */
#define KIWI_UPDATE_MS    60000     /* the receiver updates its database       */
#define KIWI_REDIRECT_MS   2000
#define KIWI_MOVE_ON_MS    1000     /* before the next receiver of the list    */
#define KIWI_PASS_MS      60000     /* before the list is tried again          */
#define KIWI_MAX_REDIRECTS    6
#define KIWI_RATE_SPREAD    100     /* samples/s; other rates than FT8_FS are not supported */
#define KIWI_RANGE_DEFAULT 30000.0  /* kHz, highest frequency of a receiver    */
#define HZ_PER_KHZ         1000
/* when audio arrives, against the number of samples; s */
#define KIWI_GAP_S          1.0     /* all of a window later than this: audio is missing ... */
#define KIWI_DRIFT_S      0.010     /*   ... or than this: the receiver's clock is slow */
#define KIWI_WINDOW_MS     3000
#define KIWI_SLIP_S         0.2     /* within a slot, corrections up to this wait for the next one */
#define KIWI_FLUSH_S        3.0     /* a slot is closed this long after its end */
#define KIWI_COVER_MIN     0.75     /* part of a slot that has to be there     */
#define KIWI_QUIET_SLOTS      5     /* after so many slots without a message it goes on to another receiver */
/* the delay of the audio, from the time offsets of the messages */
#define KIWI_DELAY_MESSAGES   5     /* needs this many ...                     */
#define KIWI_DELAY_KEEP      50     /*   ... and uses the last ones            */
#define KIWI_DELAY_STEP     0.1     /* s; smaller changes are not made         */
#define KIWI_DELAY_MAX      5.0
#define KIWI_DELAY_EMPTY      2     /* after so many slots without a message ...  */
#define KIWI_DELAY_GUESS    2.5     /*   ... it tries this, as the decoder finds nothing that is later */

/* protocol of the KiwiSDR */
#define KIWI_PORT          8073
#define HTTP_PORT            80
#define HTTPS_PORT          443
#define MAX_PORT          65535
#define KIWI_TAG_LEN          3     /* "SND" or "MSG"                          */
#define KIWI_SND_HEADER       7     /* flags, sequence number, S-meter         */
#define KIWI_SND_METER        5     /* byte offset of the S-meter              */
#define KIWI_FLAG_STEREO   0x08
#define KIWI_FLAG_ADPCM    0x10
#define KIWI_FLAG_LITTLE   0x80     /* little-endian samples                   */
#define KIWI_METER_SCALE    0.1     /* S-meter in dBm                          */
#define KIWI_METER_ZERO  (-127.0)
#define ADPCM_STEPS          89
#define ADPCM_CODES          16

/* WebSocket, RFC 6455 */
#define WS_KEY_BYTES         16
#define WS_KEY_LEN           25     /* in base 64, with the final NUL          */
#define WS_BUFFER         65536     /* longer messages, such as a receiver's settings, are left out ... */
#define WS_LONGEST     (1 << 26)    /*   ... up to this size                   */
#define WS_SEND_MAX        1024
#define WS_FINAL           0x80     /* first byte of a frame: last of its message */
#define WS_OPCODE          0x0f
#define WS_MASKED          0x80     /* second byte                             */
#define WS_LENGTH          0x7f
#define WS_LENGTH_16        126     /*   ... the length follows in 2 bytes     */
#define WS_LENGTH_64        127     /*   ... in 8 bytes                        */
#define WS_MASK_LEN           4
#define WS_OP_CONTINUE        0
#define WS_OP_TEXT            1
#define WS_OP_BINARY          2
#define WS_OP_CLOSE           8
#define WS_OP_PING            9
#define WS_OP_PONG           10
#define HTTP_SWITCHING      101
#define HTTP_REDIRECT       300
#define HTTP_ERROR          400
#define HTTP_LINE_LEN        80     /* of an answer that is shown              */

#endif
