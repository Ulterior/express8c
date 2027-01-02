/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* memory.c -- look for messages that are expected from what was heard in the slots before.
 *
 * To read a message that can be anything, a signal has to be strong enough to tell its 91 bits. To tell whether a message that is known
 * already is there takes much less. So when the decoder is done with a slot and has subtracted all it has found, each station
 * that was heard at this time of the minute in the last MEMORY_SLOTS slots, and not now, is looked for in what is left, near its
 * last frequency and time, and on the frequency of its partner, where some go to call or to answer. These are the texts it may send:
 *     what it has sent already;
 *     to the stations it has called: RR73, 73, RRR, and R with a report if it has sent a locator, or another report if it has sent
 *     one, because it may have changed;
 *     CQ with its locator;
 *     to those that have just called it: RR73, 73, RRR, and a report;
 *     to those that have just called CQ or ended a contact, at the other time of the minute: its locator.
 *
 * With a text all 79 tones are known, so the amplitudes of these tones can be added over several symbols: over 1, 2, 4 and 8, as
 * nobody knows how fast the channel changes. How much of that is chance is measured at the same place with random messages, which gives
 * the result in standard deviations. All 58 data symbols have to be clear enough, and the last 29 of them alone, too. Those are only
 * parity and checksum, so they are different for each text: a station that sends another text to the same
 * partner, whose first half is nearly the same, does not pass.
 *
 * What was found goes into the memory as well. A station that is not there any more is not found again, whatever the memory says. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "../ft8_constants.h"
#include "fft.h"
#include "ft8b.h"
#include "memory.h"
#include "pool.h"
extern void get_ft8_tones_from_77bits(signed char *msgbits, int *itone, void *ctx);
extern int  sync8(ft8_state *S, int *nfa, int *nfb, float syncmin, int nfqso, int maxcand, int nzhsym, float *candidate, float *sbase, float *parts);

typedef struct { unsigned char tone[NSYMBOLS]; signed char bits[MSGBITS]; } text_t;
typedef struct { text_t text; float f1, xdt; } heard_t;
typedef struct { unsigned call, grid; } locator_t;
struct ft8_memory {
    heard_t heard[MEMORY_SLOTS][MEMORY_MESSAGES];              /* slot s is in heard[s % MEMORY_SLOTS] ... */
    long slot[MEMORY_SLOTS]; int count[MEMORY_SLOTS];          /*   ... if this says so */
    text_t chance[MEMORY_CHANCE]; int ready;
    locator_t locator[1 << MEMORY_LOCATOR_BITS];               /* the last locator of each station */
};

ft8_memory *ft8_memory_new(void) {
    ft8_memory *M = malloc(sizeof *M);
    if (!M) abort();
    M->ready = 0;
    memset(M->count, 0, sizeof M->count); memset(M->locator, 0, sizeof M->locator);
    return M;
}
void ft8_memory_free(ft8_memory *M) { free(M); }
void ft8_memory_clear(ft8_memory *M) { memset(M->count, 0, sizeof M->count); }

/* the messages of a slot, and their number */
static const heard_t *heard_in(const ft8_memory *M, long slot, int *n) {
    const int i = (int)(((slot % MEMORY_SLOTS) + MEMORY_SLOTS) % MEMORY_SLOTS);
    *n = M->slot[i] == slot ? M->count[i] : 0;
    return M->heard[i];
}

/* ---- texts ---------------------------------------------------------------- */
static unsigned number(const signed char *bits, int at, int n) { unsigned v = 0; while (n--) v = 2*v + (unsigned)bits[at++]; return v; }
static void put(signed char *bits, int at, int n, unsigned v) { while (n--) { bits[at+n] = v & 1; v >>= 1; } }
static void set_tones(text_t *t, void *ctx) {
    int itone[NSYMBOLS];
    get_ft8_tones_from_77bits(t->bits, itone, ctx);
    for (int i = 0; i < NSYMBOLS; i++) t->tone[i] = (unsigned char)itone[i];
}
static void from_tones(text_t *t, const int *itone) {
    static const int gray[NTONES] = GRAY_MAP; int bits_of[NTONES];
    for (int i = 0; i < NTONES; i++) bits_of[gray[i]] = i;
    for (int i = 0; i < NSYMBOLS; i++) t->tone[i] = (unsigned char)itone[i];
    for (int i = 0; i < MSGBITS; i++) t->bits[i] = bits_of[itone[NCOSTAS + i/NBITSYM]] >> (NBITSYM-1 - i % NBITSYM) & 1;
}

/* A standard message: two callsigns, each with its /R or /P, and what follows. The other kinds are only expected again as they were. */
enum { SECOND_BIT = AP_CALL_BITS, REPORT_ANY = MAXGRID4 + REPORT_OFFSET };
static unsigned kind(const text_t *t)   { return number(t->bits, I3_BIT, TYPE_BITS); }
static int standard(const text_t *t)    { return kind(t) == I3_STANDARD || kind(t) == I3_STANDARD_P; }
static unsigned first(const text_t *t)  { return number(t->bits, 0, AP_CALL_BITS); }
static unsigned second(const text_t *t) { return number(t->bits, SECOND_BIT, AP_CALL_BITS); }
static unsigned rest(const text_t *t)   { return number(t->bits, GRID4_BIT, GRID4_BITS); }
static int is_call(unsigned call)       { return call >> 1 >= NTOKENS; }      /* and not CQ, DE or QRZ */
static int same(const text_t *a, const text_t *b) { return memcmp(a->tone, b->tone, sizeof a->tone) == 0; }
static unsigned rr73(void) {                                   /* it is sent as a locator */
    static const char word[] = WORD_RR73;
    return (unsigned)((((word[0]-'A')*GRID_FIELDS + word[1]-'A')*DIGIT_BASE + word[2]-'0')*DIGIT_BASE + word[3]-'0');
}
static int has_locator(const text_t *t) { return rest(t) < MAXGRID4 && rest(t) != rr73() && !t->bits[ROGER_BIT]; }

static int has_report(const text_t *t)  { return rest(t) >= MAXGRID4 + REPORT_FIRST; }

static int is_cq(const text_t *t)       { return first(t) >> 1 >= TOKEN_CQ && !is_call(first(t)); }    /* also CQ DX ... */
static int is_end(const text_t *t) {
    const unsigned r = rest(t);
    return is_call(first(t)) && !t->bits[ROGER_BIT] && (r == rr73() || r == MAXGRID4 + REPORT_73 || r == MAXGRID4 + REPORT_RRR);
}
/* Where the locator of a station is, or where to put it: at its place or the next ones, or else instead of the station at its place */
static unsigned place_of(const ft8_memory *M, unsigned call) {
    const unsigned home = call*MEMORY_LOCATOR_HASH >> (32 - MEMORY_LOCATOR_BITS);
    for (unsigned i = 0; i < MEMORY_LOCATOR_TRIES; i++) {
        const unsigned place = (home + i) & ((1u << MEMORY_LOCATOR_BITS) - 1);
        if (M->locator[place].call == call || !M->locator[place].call) return place;
    }
    return home;
}

typedef struct { text_t *text; char *strict; int n; void *ctx; } list_t;       /* what a station may send; strict: has to be clearer */
static void add(list_t *L, const text_t *t, int strict) {
    if (L->n == MEMORY_TEXTS) return;
    for (int i = 0; i < L->n; i++) if (same(&L->text[i], t)) return;
    L->strict[L->n] = (char)strict; L->text[L->n++] = *t;
}
static void add_new(list_t *L, unsigned to, unsigned from, int roger, unsigned what, unsigned i3, int strict) {
    text_t t;
    memset(&t, 0, sizeof t);
    put(t.bits, 0, AP_CALL_BITS, to); put(t.bits, SECOND_BIT, AP_CALL_BITS, from);
    t.bits[ROGER_BIT] = (signed char)roger; put(t.bits, GRID4_BIT, GRID4_BITS, what); put(t.bits, I3_BIT, TYPE_BITS, i3);
    set_tones(&t, L->ctx);
    add(L, &t, strict);
}
static void add_end(list_t *L, unsigned to, unsigned from, unsigned i3) {
    add_new(L, to, from, 0, rr73(), i3, 0);
    add_new(L, to, from, 0, MAXGRID4 + REPORT_73, i3, 0);
    add_new(L, to, from, 0, MAXGRID4 + REPORT_RRR, i3, 0);
}
static void add_reports(list_t *L, unsigned to, unsigned from, int roger, unsigned i3) {
    for (int r = MEMORY_REPORT_MIN; r <= MEMORY_REPORT_MAX; r++) add_new(L, to, from, roger, (unsigned)(REPORT_ANY + r), i3, 1);
}

/* Calls to those that have called CQ or ended a contact in the slots before */
static void add_calls(const ft8_memory *M, long slot, unsigned me, unsigned i3, list_t *L) {
    const locator_t *own = &M->locator[place_of(M, me)];
    if (own->call != me) return;
    for (int back = 1; back <= MEMORY_ANSWERS; back += 2) {
        int n; const heard_t *h = heard_in(M, slot - back, &n);
        for (int i = 0; i < n; i++) {
            const text_t *t = &h[i].text;
            if (!standard(t) || !(is_cq(t) || is_end(t)) || second(t) == me || !is_call(second(t))) continue;
            const int suffix = second(t) & 1, own_suffix = me & 1;                      /* /P and /R do not go together */
            if (suffix && own_suffix && kind(t) != i3) continue;
            add_new(L, second(t), me, 0, own->grid, suffix ? kind(t) : own_suffix ? i3 : I3_STANDARD, 1);
        }
    }
}

static void expect(const ft8_memory *M, long slot, const text_t *last, list_t *L) {
    int n; const heard_t *h;
    if (!standard(last)) { add(L, last, 0); return; }
    const unsigned me = second(last); unsigned i3 = kind(last), partner[MEMORY_PARTNERS], locator = 0, cq = TOKEN_CQ << 1;
    int partners = 0, asked[MEMORY_PARTNERS], told[MEMORY_PARTNERS], located = 0, calling = 0;
    for (int back = 2; back <= MEMORY_SLOTS; back += 2) {      /* what it has sent */
        h = heard_in(M, slot - back, &n);
        for (int i = 0; i < n; i++) {
            const text_t *t = &h[i].text;
            if (!standard(t) || second(t) != me) continue;
            add(L, t, 0);
            if (has_locator(t)) { locator = rest(t); located = 1; }
            if (!is_call(first(t))) { if (!calling) cq = first(t); calling = 1; continue; }
            int k = 0;
            while (k < partners && partner[k] != first(t)) k++;
            if (k == MEMORY_PARTNERS) continue;
            if (k == partners) { partner[partners] = first(t); asked[partners] = told[partners] = 0; partners++; }
            if (has_locator(t) && back <= MEMORY_SLOTS/2) asked[k] = 1;
            if (has_report(t)) { if (t->bits[ROGER_BIT]) asked[k] = 1; else told[k] = 1; }
        }
    }
    for (int k = 0; k < partners; k++) add_end(L, partner[k], me, i3);
    if (located) add_new(L, cq, me, 0, locator, i3, 0);
    for (int back = 1; back <= MEMORY_ANSWERS; back += 2) {    /* who has called it */
        h = heard_in(M, slot - back, &n);
        for (int i = 0; i < n; i++) {
            const text_t *t = &h[i].text;
            if (!standard(t) || first(t) != me) continue;
            add_end(L, second(t), me, i3);
            if (has_locator(t)) add_reports(L, second(t), me, 0, i3);
            else if (has_report(t) && !t->bits[ROGER_BIT]) add_reports(L, second(t), me, 1, i3);
        }
    }
    for (int k = 0; k < partners; k++) { if (asked[k]) add_reports(L, partner[k], me, 1, i3); if (told[k]) add_reports(L, partner[k], me, 0, i3); }
    add_calls(M, slot, me, i3, L);
}

/* ---- comparison ------------------------------------------------------------ */
typedef struct { float all, half, sync; signed char df, dt; } score_t;         /* data symbols, the second half of them, with the sync symbols */
typedef struct { double all, half; } clear_t;

/* Adds to out the power of the sums over groups of 1, 2, 4 and 8 of the n symbols. Overwrites them. */
static void group_powers(float *r, float *q, int n, float out[MEMORY_GROUPS]) {
    int groups = n, last = 1;                                  /* the last group has the symbols that are left */
    for (int g = 0, size = 1; g < MEMORY_GROUPS; g++, size *= 2) {
        float sum = 0.0f;
        for (int k = 0; k < groups; k++) {
            const float p = (r[k]*r[k] + q[k]*q[k])/(float)(k < groups-1 ? size : last);
            sum += p < MEMORY_CAP ? p : MEMORY_CAP;
        }
        out[g] += sum;
        const int half = (groups + 1)/2; int k = 0;
        for (; 2*k + 1 < groups; k++) { r[k] = r[2*k] + r[2*k+1]; q[k] = q[2*k] + q[2*k+1]; }
        if (k < half) { r[k] = r[2*k]; q[k] = q[2*k]; }
        groups = half; last = n - (groups-1)*2*size;
    }
}
static void part(float (*xr)[NTONES], float (*xi)[NTONES], const unsigned char *tone, int from, int n, float out[MEMORY_GROUPS]) {
    float r[NDATA/2], q[NDATA/2];
    for (int k = 0; k < n; k++) { r[k] = xr[from+k][tone[from+k]]; q[k] = xi[from+k][tone[from+k]]; }
    group_powers(r, q, n, out);
}

typedef struct { const ft8_state *S; float f1, xdt, noise; int at; } place_t;

/* The best place for each of n texts, all of them against the first chance ones that follow. clear[i]: how far text i is above those */
static void compare(const place_t *P, const text_t *text, int n, const text_t *chance, int chances, int step,
                    score_t (*score)[MEMORY_GROUPS], clear_t *clear) {
    ALIGNED_FFT(re, NP2 + LANES); ALIGNED_FFT(im, NP2 + LANES);
    float xr[NSYMBOLS][NTONES], xi[NSYMBOLS][NTONES];
    const int all = n + chances;
    #define TEXT(i) ((i) < n ? &text[i] : &chance[(i) - n])
    for (int i = 0; i < all; i++) for (int g = 0; g < MEMORY_GROUPS; g++) score[i][g].sync = -1.0f;
    for (int df = -MEMORY_DF; df <= MEMORY_DF; df += step) {
        downsample(P->S, P->f1 + df*MEMORY_HZ, re, im);
        for (int dt = -MEMORY_DT; dt <= MEMORY_DT; dt += step) {
            float sync[MEMORY_GROUPS] = {0};
            ft8_kern->tone_amplitudes(re, im, P->at + dt, P->noise, xr, xi);
            for (int a = 0; a < NCOSTAS_ARRAYS; a++) part(xr, xi, chance[0].tone, a*ICOS2, NCOSTAS, sync);
            for (int i = 0; i < all; i++) {
                float one[MEMORY_GROUPS] = {0}, two[MEMORY_GROUPS] = {0};
                part(xr, xi, TEXT(i)->tone, NCOSTAS, NDATA/2, one);
                part(xr, xi, TEXT(i)->tone, ICOS2 + NCOSTAS, NDATA/2, two);
                for (int g = 0; g < MEMORY_GROUPS; g++) {
                    const float total = one[g] + two[g];
                    if (total + sync[g] > score[i][g].sync) score[i][g] = (score_t){total, two[g], total + sync[g], (signed char)df, (signed char)dt};
                }
            }
        }
    }
    #undef TEXT
    /* against the random messages: for each size of the groups, then for the sum over them */
    memset(clear, 0, sizeof *clear*(size_t)all);
    for (int g = 0; g < MEMORY_GROUPS; g++) {
        double sum[2] = {0}, square[2] = {0};
        for (int i = n; i < all; i++) {
            const double a = score[i][g].all, h = score[i][g].half;
            sum[0] += a; square[0] += a*a; sum[1] += h; square[1] += h*h;
        }
        double mean[2], spread[2];
        for (int j = 0; j < 2; j++) { mean[j] = sum[j]/chances; const double v = square[j]/chances - mean[j]*mean[j]; spread[j] = sqrt(v > 0.0 ? v : 0.0) + 1e-3; }
        for (int i = 0; i < all; i++) { clear[i].all += (score[i][g].all - mean[0])/spread[0]; clear[i].half += (score[i][g].half - mean[1])/spread[1]; }
    }
    double all2 = 0.0, half2 = 0.0;
    for (int i = n; i < all; i++) { all2 += clear[i].all*clear[i].all; half2 += clear[i].half*clear[i].half; }
    all2 = sqrt(all2/chances) + 1e-9; half2 = sqrt(half2/chances) + 1e-9;
    for (int i = 0; i < all; i++) { clear[i].all /= all2; clear[i].half /= half2; }
}

/* ---- one station ---------------------------------------------------------- */
typedef struct { const heard_t *last; float f1; int moved, ok; expected_t found; } station_t;     /* f1: where to look; moved: on the partner's frequency */
typedef struct { ft8_memory *M; const ft8_state *S; void *ctx; long slot; const float *sbase; station_t *station; } job_t;

static int clearest(const clear_t *clear, int n) {
    int best = 0;
    for (int i = 1; i < n; i++) if (clear[i].all > clear[best].all) best = i;
    return best;
}

static void describe(const job_t *J, const text_t *t, float f1, int at, float noise, expected_t *E) {
    ALIGNED_FFT(re, NP2 + LANES); ALIGNED_FFT(im, NP2 + LANES);
    float xr[NSYMBOLS][NTONES], xi[NSYMBOLS][NTONES], power = 0.0f; int right = 0;
    downsample(J->S, f1, re, im);
    ft8_kern->tone_amplitudes(re, im, at, noise, xr, xi);
    for (int k = 0; k < NSYMBOLS; k++) {
        const int tone = t->tone[k], i1 = at + k*NSPS2, sync = k % ICOS2 < NCOSTAS; int best = 0;
        for (int j = 1; j < NTONES; j++) if (xr[k][j]*xr[k][j] + xi[k][j]*xi[k][j] > xr[k][best]*xr[k][best] + xi[k][best]*xi[k][best]) best = j;
        right += !sync && best == tone;
        if (i1 < 0 || i1 + NSPS2 > NP2) continue;
        double a = 0.0, b = 0.0;
        for (int i = 0; i < NSPS2; i++) {
            const double w = TWO_PI*tone*i/NSPS2, c = cos(w), s = sin(w);
            a += re[i1+i]*c + im[i1+i]*s; b += im[i1+i]*c - re[i1+i]*s;
        }
        power += (float)(a*a + b*b);
    }
    for (int k = 0; k < NSYMBOLS; k++) E->itone[k] = t->tone[k];
    for (int i = 0; i < MSGBITS; i++) E->c77[i] = t->bits[i] ? '1' : '0';
    E->f1 = f1; E->match = (float)right/NDATA;
    E->xsnr = snr_db(power/baseline_at(J->sbase, f1)/SNR_NOISE_SCALE);
    if (E->xsnr < SNR_MIN) E->xsnr = SNR_MIN;
}

static void station_task(void *arg, int t) {
    job_t *J = arg; station_t *K = &J->station[t]; const float rate = (float)FT8_FS/NDOWN;
    if (K->ok) return;                                         /* found with the other look */
    place_t P = {J->S, K->f1, K->last->xdt, 0.0f, (int)floorf(K->last->xdt*rate + 1.5f)};
    enum { ALL = MEMORY_TEXTS + MEMORY_CHANCE };
    list_t L = {malloc(sizeof(text_t)*MEMORY_TEXTS), malloc(MEMORY_TEXTS), 0, J->ctx};
    score_t (*score)[MEMORY_GROUPS] = malloc(sizeof *score*ALL); clear_t *clear = malloc(sizeof *clear*ALL);
    if (!L.text || !L.strict || !score || !clear) abort();
    expect(J->M, J->slot, &K->last->text, &L);

    ALIGNED_FFT(re, NP2 + LANES); ALIGNED_FFT(im, NP2 + LANES); double power = 0.0;
    downsample(J->S, P.f1 - MEMORY_DF*MEMORY_HZ, re, im);
    for (int i = 0; i < NP2; i++) power += re[i]*re[i] + im[i]*im[i];
    P.noise = (float)(power/NP2*NSPS2*rate/((BAND_BELOW + BAND_ABOVE)*FT8_BAUD));     /* mean power of a tone in this band */

    compare(&P, L.text, L.n, J->M->chance, MEMORY_CHANCE_COARSE, MEMORY_COARSE, score, clear);
    int best = clearest(clear, L.n);
    if (clear[best].all > MEMORY_LEAST_COARSE) {
        compare(&P, L.text, L.n, J->M->chance, MEMORY_CHANCE, 1, score, clear);
        best = clearest(clear, L.n);
        const int strict = L.strict[best];
        if (clear[best].all > (strict ? MEMORY_LEAST_STRICT : MEMORY_LEAST) && clear[best].half > (strict ? MEMORY_LEAST_STRICT_HALF : MEMORY_LEAST_HALF)) {
            const score_t *s = &score[best][MEMORY_GROUPS/2];
            describe(J, &L.text[best], P.f1 + s->df*MEMORY_HZ, P.at + s->dt, P.noise, &K->found);
            K->found.xdt = K->last->xdt + (float)s->dt/rate; K->found.clear = (float)clear[best].all; K->ok = 1;
        }
    }
    free(L.text); free(L.strict); free(score); free(clear);
}

/* ---- one slot ------------------------------------------------------------- */
static void random_messages(ft8_memory *M, void *ctx) {
    unsigned v = MEMORY_SEED;
    for (int c = 0; c < MEMORY_CHANCE; c++) {
        for (int i = 0; i < MSGBITS; i++) { v = v*1103515245u + 12345u; M->chance[c].bits[i] = v >> 16 & 1; }
        set_tones(&M->chance[c], ctx);
    }
    M->ready = 1;
}

/* Adds the frequencies where the partners of station k were heard sending in the last slots: those it has called, and those that
 * have called it. station has wanted places so far. Returns how many it has added. */
static int partner_places(const ft8_memory *M, long slot, station_t *station, int k, int wanted) {
    const text_t *t = &station[k].last->text; int added = 0;
    if (!standard(t)) return 0;
    const unsigned me = second(t), partner = first(t);
    for (int back = 1; back <= MEMORY_ANSWERS; back += 2) {
        int n; const heard_t *h = heard_in(M, slot - back, &n);
        for (int i = 0; i < n && wanted + added < MEMORY_STATIONS; i++) {
            if (!standard(&h[i].text) || (second(&h[i].text) != partner && first(&h[i].text) != me)) continue;
            int there = 0;
            for (int j = 0; j < wanted + added && !there; j++)
                there = standard(&station[j].last->text) && second(&station[j].last->text) == me && fabsf(station[j].f1 - h[i].f1) <= MEMORY_DF*MEMORY_HZ;
            if (!there) station[wanted + added++] = (station_t){.last = station[k].last, .f1 = h[i].f1, .moved = 1};
        }
    }
    return added;
}
/* a station that was found near its last frequency has not moved */
static int found_at_home(const station_t *station, int k) {
    for (int j = 0; j < k; j++) if (station[j].ok && standard(&station[j].last->text) && second(&station[j].last->text) == second(&station[k].last->text)) return 1;
    return 0;
}

int memory_slot(ft8_memory *M, ft8_state *S, void *ctx, long slot, int nfa, int nfb, int nfqso,
                int n, const int *itone, const float *f1, const float *xdt, expected_t *found, int max) {
    if (!M->ready) random_messages(M, ctx);
    if (n > MEMORY_MESSAGES) n = MEMORY_MESSAGES;
    heard_t *now = malloc(sizeof *now*MEMORY_MESSAGES); station_t *station = malloc(sizeof *station*MEMORY_STATIONS);
    if (!now || !station) abort();
    for (int i = 0; i < n; i++) { from_tones(&now[i].text, itone + i*NSYMBOLS); now[i].f1 = f1[i]; now[i].xdt = xdt[i]; }

    /* the stations of this period, each as it was heard last */
    int stations = 0;
    for (int back = 2; back <= MEMORY_SLOTS; back += 2) {
        int m; const heard_t *h = heard_in(M, slot - back, &m);
        for (int i = 0; i < m && stations < MEMORY_STATIONS; i++) {
            const text_t *t = &h[i].text; const int std = standard(t); int k = 0;
            #define FROM_SAME(u) (std ? standard(u) && second(u) == second(t) : same(u, t))
            while (k < stations && !(FROM_SAME(&station[k].last->text) && fabsf(station[k].last->f1 - h[i].f1) < MEMORY_NEAR)) k++;
            if (k < stations) continue;
            station[stations++] = (station_t){.last = &h[i], .f1 = h[i].f1};
        }
    }
    int wanted = 0;                                            /* those that were not heard now */
    for (int k = 0; k < stations; k++) {
        const text_t *t = &station[k].last->text; const int std = standard(t); int i = 0;
        while (i < n && !FROM_SAME(&now[i].text)) i++;
        if (i == n) station[wanted++] = station[k];
    }
    #undef FROM_SAME
    for (int k = 0, own = wanted; k < own; k++) wanted += partner_places(M, slot, station, k, wanted);

    int count = 0;
    if (wanted) {
        float cand[CAND_FIELDS*MAXCAND], sbase[NH_SPEC], parts[NH_SPEC];
        job_t J = {M, S, ctx, slot, sbase, station};
        for (int k = 0; k < wanted; k++) station[k].ok = 0;
        for (S->even = 1; S->even >= 0; S->even--) {           /* with the band made even, which finds more, then as it is */
            sync8(S, &nfa, &nfb, SYNCMIN_NORMAL, nfqso, MAXCAND, STAGE_FULL, cand, sbase, parts);      /* for the spectrum and the noise */
            ft8_parallel(station_task, &J, wanted);
        }
        S->even = 0;
        for (int k = 0; k < wanted && count < max && n < MEMORY_MESSAGES; k++) {
            if (!station[k].ok || (station[k].moved && found_at_home(station, k))) continue;
            from_tones(&now[n].text, station[k].found.itone); now[n].f1 = station[k].found.f1; now[n].xdt = station[k].found.xdt;
            int i = 0;
            while (i < n && !same(&now[i].text, &now[n].text)) i++;
            if (i < n) continue;                               /* a station at two places */
            n++; found[count++] = station[k].found;
        }
    }
    for (int i = 0; i < n; i++) {
        const text_t *t = &now[i].text;
        if (standard(t) && is_call(second(t)) && has_locator(t)) M->locator[place_of(M, second(t))] = (locator_t){second(t), rest(t)};
    }
    const int at = (int)(((slot % MEMORY_SLOTS) + MEMORY_SLOTS) % MEMORY_SLOTS);
    memcpy(M->heard[at], now, sizeof *now*(size_t)n); M->slot[at] = slot; M->count[at] = n;
    free(now); free(station);
    return count;
}
