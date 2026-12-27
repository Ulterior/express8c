/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* decode_ft8.c -- the C interface to the FT8 decoder: per-thread decode context,
 * parameter defaults, and decode_ft8(), which runs the same early-decode
 * sequence as jt9 (nzhsym 41, 47, 50) over one 15 s buffer and collects the
 * messages.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "ft8_constants.h"
#include "ft8_core.h"
#include "decode_ft8.h"

static __thread decodeArray* decodes;
static __thread void* decode_context;
static __thread bool beyond_depth2; // is this a stage of extra_deep?

void* decode_context_get_for_thread(void) {
    return decode_context;
}

void decode_context_set_for_thread(void *ptr) {
   decode_context = ptr; // set the thread local variable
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
    memset(v.decoded, 0x0, sizeof(v.decoded));

    // the storage array is statically alocated and always be large enough. But check here before copying to avoid
    // going out of bounds
    size_t decoded_copy_len = decoded_len;
    if (decoded_copy_len > MSGLEN) {
        decoded_copy_len = MSGLEN;
    }
    memcpy(v.decoded, decoded, decoded_copy_len);
    // a decoded message never ends with a space but the decoder's text is always padded with spaces
    // convert trailing spaces into NULL. The C-string allocated here intentionally has an extra byte
    // that should always be NULL, so skip the last byte
    char * iter = (char*)(&v.decoded) + sizeof(v.decoded) - 2;
    while(1) {
        if (iter == (char*)(&v.decoded)) {
            break;
        }
        if(*iter != ' ') {
            break;
        }
        *iter = 0x0;
        iter--;
    }


    // these pointers are always pointers to valid memory addresses, no need to check for NULL
    v.sync = *sync;
    v.snr = *snr;
    v.dr = *dr;
    v.freq = *freq;
    v.nap = *nap;
    v.qual = *qual;
    v.extra_deep = beyond_depth2;

    // append into the results if there is more space
    if (decodes->cnt < decodes->len) {
        decodes->results[decodes->cnt++] = v;
    }
}

void set_default_decode_ft8_params(decodeParamsFT8* p){
    memset(p, 0x0, sizeof(*p));
    strcpy(p->myCall, DEFAULT_MYCALL);
    p->myCallLen = strlen(p->myCall);
    strcpy(p->hisCall, DEFAULT_HISCALL);
    p->hisCallLen = strlen(p->hisCall);
    strcpy(p->hisGrid, DEFAULT_HISGRID);
    memset(p->myGrid, 0x0, sizeof(p->myGrid));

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

    const bool extra_deep = params->extra_deep && params->ndepth >= DEPTH_NORMAL;
    int iterations[ROUND_STAGES + DEEP_STAGES + 1];   // ends with a 0
    memset(iterations, 0x0, sizeof(iterations));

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
    }

    for (int i = 0; iterations[i] != 0; i++) {
        nzhsym = iterations[i];
        const int again = i >= ROUND_STAGES ? i - ROUND_STAGES + 1 : 0;   // number of the stage beyond depth 2
        beyond_depth2 = again && extra_deep;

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
        lft8apon,
        lapcqonly,
        napwid,
        mycall,
        hiscall,
        again,
        again && extra_deep);

    }
    decodes = NULL; // clear thread local variable

    return 0;
}
