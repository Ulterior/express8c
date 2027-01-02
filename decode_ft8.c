/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* decode_ft8.c -- the C interface to the FT8 decoder: per-thread decode context,
 * parameter defaults, and decode_ft8(), which runs the same early-decode
 * sequence as jt9 (nzhsym 41, 47, 50) over one 15 s buffer and collects the
 * messages.
 */
#include <stdbool.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "ft8_constants.h"
#include "ft8_core.h"
#include "decode_ft8.h"

#include "csrc/memory.h"

extern void *ctx_fd_allmessages(void*), *ctx_fd_itone_save(void*), *ctx_fd_f1_save(void*), *ctx_fd_xdt_save(void*);
extern void unpack77_w(char *c77, int nrx, char *msg, int *success, void *ctx);

static __thread decodeArray* decodes;
static __thread void* decode_context;
static __thread bool beyond_depth2; // is this a stage of extra_deep?

void* decode_context_get_for_thread(void) {
    return decode_context;
}

void decode_context_set_for_thread(void *ptr) {
   decode_context = ptr; // set the thread local variable
}

// the decoder's text is padded with spaces; here it ends with a NUL
static void set_text(decodeResult *result, const char *text, size_t length) {
    if (length > MSGLEN) length = MSGLEN;
    while (length > 0 && text[length-1] == ' ') length--;
    memset(result->decoded, 0x0, sizeof(result->decoded));
    memcpy(result->decoded, text, length);
}

// A callsign that was <...> at first can be known later in the slot, so a message can be there twice, with the same bits (tones)
// but another text. The decoder keeps both, because taking out what is left of the signal uncovers others. Here the first one
// stays, with the newer text. before: results that were there already
static void merge_doubles(decodeArray *out, size_t before, void *context) {
    const char *texts = ctx_fd_allmessages(context);
    const int *tones = ctx_fd_itone_save(context);
    decodeResult *results = out->results + before;
    const size_t count = out->cnt - before;
    size_t place[MAXDECODES], kept = 0;
    for (size_t i = 0; i < count; i++) {
        size_t first = 0;
        while (first < i && memcmp(tones + first*NSYMBOLS, tones + i*NSYMBOLS, NSYMBOLS*sizeof *tones) != 0) first++;
        place[i] = first < i ? place[first] : kept++;
        if (first == i) results[place[i]] = results[i];
        set_text(&results[place[i]], texts + i*MSGLEN, MSGLEN);
    }
    out->cnt = before + kept;
}

// The last step, with a memory: messages that are expected from the slots before
static void find_expected(const decodeParamsFT8 *params, decodeArray *out, void *context) {
    static __thread expected_t found[MAXDECODES];
    ft8_state *state = ctx_state(context);
    const int n = memory_slot(params->memory, state, context, params->slot, params->nfa, params->nfb, params->nfqso, state->nfound,
                              ctx_fd_itone_save(context), ctx_fd_f1_save(context), ctx_fd_xdt_save(context), found, MAXDECODES);
    for (int i = 0; i < n && out->cnt < out->len; i++) {
        expected_t *e = &found[i];
        decodeResult v = {.sync = e->clear, .snr = (int)lrintf(e->xsnr), .dr = e->xdt - NOMINAL_START, .freq = e->f1, .qual = e->match, .expected = true};
        char text[MSGLEN]; int success;
        unpack77_w(e->c77, 1, text, &success, context);
        if (params->emedelay != 0.0f) v.dr += EME_DELAY;
        set_text(&v, text, MSGLEN);
        out->results[out->cnt++] = v;
    }
}

static void mycallback(
void* self,
    float* sync,
    int* snr,
    float* dr,
    float* freq,
    char* decoded,
    int* nap,
    float* qual,
    size_t decoded_len){
    decodeResult v;
    set_text(&v, decoded, decoded_len);

    // these pointers are always pointers to valid memory addresses, no need to check for NULL
    v.sync = *sync;
    v.snr = *snr;
    v.dr = *dr;
    v.freq = *freq;
    v.nap = *nap;
    v.qual = *qual;
    v.extra_deep = beyond_depth2;
    v.expected = false;

    // append into the results if there is more space
    if (decodes->cnt < decodes->len) {
        decodes->results[decodes->cnt++] = v;
    }
}

void set_default_decode_ft8_params(decodeParamsFT8* p){
    memset(p, 0x0, sizeof(*p)); /* no callsigns: any other one could match the hash of a callsign that was never heard */

    p->nfqso = QSO_FREQ;
    p->nfa = BAND_LOW;
    p->nfb = BAND_HIGH_DEFAULT;
    p->ndepth = DEPTH_DEFAULT;
    p->emedelay = 0.0f;
}

/* The decoder wants callsigns padded with spaces; those in the parameters end with a NUL. */
static void pad_call(char *dst, const char *src) {
    size_t len = strnlen(src, CALLLEN);
    memcpy(dst, src, len);
    memset(dst + len, ' ', CALLLEN - len);
}

int decode_ft8(decodeParamsFT8 * const params, decodeArray * const outputArray) {
    // nQSOprogress is the state of a QSO in WSJT-X. Values are [0,5]. This also controls
    // the type of AP decoding done based on the chart in WSJT-X's ft8b for 'iaptype'
    // setting this to a higher number results in the number of passes in ft8b increasing

    // values that are always the same
    int nftx = 0; /* WJST-X passes the current transmit frequency here, the exact function I am unsure of */
    _Bool newdat = true;
    int nutc = 0; /* appears to usually be 0 in jt9, WSJT-X sets this to the UTC timestamp with some strange format. Can be ignored */
    /* this value is somehow tied to the number of samples to decode, but I am unsure exactly how */
    /* possible values seem to be 50, 47, or 41 */
    int nzhsym = 0;
    int ncontest = CONTEST_NONE;
    _Bool nagain = false;

    _Bool lft8apon = params->apriori; /* always set to true in jt9; 'AP' mean apriori decoding */
    _Bool lapcqonly = false; /* always set in jt9, WSJT-X sets this to true when it has been more than six minutes since last TX */
    int napwid = AP_WIDTH; /* always set in jt9, WSJT-X sets this to 50 for FT8. I'm not sure what this does. 'AP' means apriori decoding */
    _Bool ndiskdat = true; /* always set to true in jt9 */
    void * decode_context_ptr = decode_context;

    // MUSTDO - make `syncmin` parameter of sync8 be overridden here

    char mycall[CALLLEN], hiscall[CALLLEN];
    pad_call(mycall, params->myCall);
    pad_call(hiscall, params->hisCall);

    decodes = outputArray; // assign thread local variable to get output
    const size_t before = decodes->cnt;

    const bool extra_deep = params->extra_deep && params->ndepth >= DEPTH_NORMAL;
    int iterations[ROUND_STAGES + DEEP_STAGES + EVEN_STAGES + 1];   // ends with a 0
    memset(iterations, 0x0, sizeof(iterations));
    int last = 0;                                     // the stage that subtracts overlapping stations together, if any

    if (params->ndepth == DEPTH_FAST) {
        // make one pass
        iterations[0] = STAGE_FULL;
    } else {
        // mimic what JT9 does
        iterations[0] = STAGE_EARLY;
        iterations[1] = STAGE_MIDDLE;
        iterations[2] = STAGE_FULL;
        // all of depth 2 first, so that nothing it finds can be lost, then what goes beyond it
        if (extra_deep || params->ndepth >= DEPTH_DEEP || params->refine_fix) iterations[ROUND_STAGES] = STAGE_FULL;
        if (extra_deep) iterations[ROUND_STAGES + 1] = STAGE_FULL;
        // the tracker misses a few messages that the methods of depth 3 find
        if (extra_deep && params->ndepth >= DEPTH_DEEP) iterations[ROUND_STAGES + 2] = STAGE_FULL;
        // the last one, after a cleaner subtraction of the stations that overlap
        if (extra_deep) {
            last = ROUND_STAGES + (params->ndepth >= DEPTH_DEEP ? DEEP_STAGES : DEEP_STAGES - 1) - 1;
            iterations[last] = STAGE_FULL;
            // and then with what is left made equally strong everywhere
            for (int e = 1; e <= EVEN_STAGES; e++) iterations[last + e] = STAGE_FULL;
        }
    }

    for (int i = 0; iterations[i] != 0; i++) {
        nzhsym = iterations[i];
        const int again = i >= ROUND_STAGES ? i - ROUND_STAGES + 1 : 0;   // number of the stage beyond depth 2
        const bool even = last && i > last, together = last && i >= last;
        const bool track = extra_deep && again && (again <= TRACK_STAGES || together);
        beyond_depth2 = track;

        ft8_decode_run(&mycallback,
        decode_context_ptr,
        params->audio_samples,
        params->nqsoprogress,
        params->nfqso,
        nftx,
        nutc,
        params->nfa,
        params->nfb,
        nzhsym,
        params->ndepth > DEPTH_NORMAL && !again ? DEPTH_NORMAL : params->ndepth,
        params->emedelay,
        ncontest,
        nagain,
        lft8apon || even,                             // it may assume a CQ
        lapcqonly || even,
        napwid,
        mycall,
        hiscall,
        again,
        track,
        together, even ? i - last : 0);

    }
    merge_doubles(decodes, before, decode_context_ptr);
    if (params->memory) find_expected(params, decodes, decode_context_ptr);
    decodes = NULL; // clear thread local variable

    return 0;
}
