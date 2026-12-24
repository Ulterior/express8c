/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* ft8_constants.h -- every constant of the project, in one place.
 *
 *   1  FT8 protocol            5  text and callsigns
 *   2  audio and transforms    6  message fields
 *   3  decoder settings        7  command line, files and exit codes
 *   4  implementation limits   8  spectrogram
 *
 * These are #defines, so that they can be used as array bounds and in either
 * integer or floating-point arithmetic. Changing a value in groups 1, 2, 5 or 6
 * breaks compatibility with FT8; one in group 3 changes what is decoded. */
#ifndef EXPRESS8C_FT8_CONSTANTS_H
#define EXPRESS8C_FT8_CONSTANTS_H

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

#define TWO_PI  6.283185307179586476925
#define ONE_OVER_TWO_PI 0.15915494309189533577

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
#define SUBROT     (NFILT/SUBD) /* blocks in the filter window (250)           */
#define PHB            32       /* samples per phase block                     */
#define TRIALS          3       /* start times compared by the refinement      */
#define TRIAL_STEP     90       /* samples between them                        */
#define TRIAL_LEN  (NMAX+2)     /* samples of the rest that is measured        */
#define TRIAL_PAD_IN   14       /* gaps in its buffer, which keep what follows aligned */
#define TRIAL_PAD_FFT  16
#define TRIAL_NFFT     45000    /* half the real FFT that measures the rest ... */
#define TRIAL_NFFT_FIX 90000    /*   ... and with the corrected refinement     */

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
#define ROUND_STAGES    3       /* stages of a decode ...                      */
#define SECOND_ROUND_STAGES 2   /*   ... and of its second round (refine_fix)  */
#define EARLY_MAX_DT 0.396f     /* s: later signals are not complete at STAGE_MIDDLE */
#define PASSES_FAST     2       /* passes per stage at depth 1 ...             */
#define PASSES_FULL     3       /*   ... and at depths 2 and 3                 */
#define MAXPASS        10       /* sync8 calls per recording: at most 3 at the early
                                 * stage and 3 at the full one, which may run twice */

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
#define SYNC_LAG_MAX     62
#define SYNC_LAG_NEAR    10
#define SYNC_LAG_START   12     /* lag 0 is a start 0.5 s into the slot        */
#define SYNC_PERCENTILE 0.40f   /* the bin that stands for no signal           */
#define MAXPRECAND     1000     /* candidates before duplicates are removed    */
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
                                 * changed by more than this share of its energy */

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

/* ordered-statistics decoding */
#define OSD_MAX_TRIES     3     /* sets of soft bits tried after BP            */
#define OSD_TRIES_DEEP    2
#define OSD_PIVOT_EXTRA  20     /* columns past LDPC_K searched for a pivot    */
#define OSD_NT           40     /* parity bits looked at first ...             */
#define OSD_THETA        12     /*   ... and the most errors allowed in them   */
#define OSD_TAU          14     /* parity bits hashed to find triples          */
#define OSD_ROUNDING 1.0001f
#define CODE_WORDS        3     /* 64-bit words of a codeword                  */
#define PARITY_BYTES     11     /* bytes of its parity bits                    */
#define BYTE_VALUES     256

/* a-priori decoding: QSO state and the types of known message */
#define QSO_STATES        6
#define AP_MAX_PASSES     4
#define AP_CQ             1     /* CQ ??? ???                                  */
#define AP_MYCALL         2     /* MyCall ??? ???                              */
#define AP_BOTH_CALLS     3     /* MyCall DxCall ???                           */
#define AP_RRR            4     /* MyCall DxCall RRR                           */
#define AP_73             5
#define AP_RR73           6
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
#define SYNC_BLOCK       64     /* bins handled at once by the sync search     */
#define SPEC_TASK        12     /* work per parallel task: spectra ...         */
#define BASE_TASK         8     /*   ... baseline spectra ...                  */
#define SYMBOL_TASK       8     /*   ... and symbols                           */
/* sorting, see csrc/rank_floats.c */
#define RADIX_INDEX_BITS 11
#define RADIX_MAX      (1<<RADIX_INDEX_BITS)
#define RADIX_BITS        8
#define RADIX_PASSES      4
#define FLOAT_INF_BITS 0x7f800000u  /* the bits of +infinity; larger ones, without sign, are NaNs */
#define FLOAT_SIGN_BIT 0x80000000u
#define NEGH (-3.4028235e38f)   /* below every float                           */
#define MAXDECODES      200     /* messages kept per recording                 */
#define MAX_RESULTS     128     /* messages printed                            */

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
#define DEFAULT_MYCALL  "K1ABC"
#define DEFAULT_HISCALL "W9XYZ"
#define DEFAULT_HISGRID "EN37"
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

/* grid locators */
#define GRID_FIELDS      18     /* A to R                                      */
#define GRID_SUBSQUARES  24     /* A to X                                      */
#define GRID_SUBSQ_OPT   25     /*   ... or none                               */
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
#define FD_CLASS_BITS     3
#define FD_SECTION_BITS   7
/* telemetry: 18 hexadecimal digits */
#define TELEMETRY_DIGITS 18
#define TELEMETRY_GROUP   6
#define TELEMETRY_BITS_1 23
#define TELEMETRY_BITS   24
/* WSPR-type messages */
#define WSPR_DBM_BITS     5
#define WSPR_DBM_MAX     60
#define WSPR_DBM_SCALE  0.3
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
/* nonstandard callsigns */
#define NONSTD_RRR        1
#define NONSTD_RR73       2
#define NONSTD_73         3
#define NONSTD_REPORT_BITS 2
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
#define ENV_SPECTROGRAM  "FT8_SPECTROGRAM"
#define EXT_WAV          ".wav"
#define EXT_PNG          ".png"
#define PATH_LEN         1024
#define CSV_HEADER "filename, index, message, sync, SNR, dr, freq, nap, qual\n"
#define CSV_ROW    "%s, %zu, %s, %.1f, %d, %.1f, %.1f, %d, %.2f\n"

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

/* ==== 8  spectrogram ======================================================= */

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
#define SPEC_LABEL_CHARS 40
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

/* PNG files */
#define PNG_SIGNATURE   {137,'P','N','G','\r','\n',26,'\n'}
#define PNG_SIGNATURE_LEN 8
#define PNG_IHDR        "IHDR"
#define PNG_PLTE        "PLTE"
#define PNG_IDAT        "IDAT"
#define PNG_IEND        "IEND"
#define PNG_TAG_LEN       4
#define PNG_CHUNK_LEN     8     /* length, tag                                 */
#define PNG_IHDR_LEN     13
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

#endif
