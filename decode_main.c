/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* decode_main.c — command-line FT8 decoder: a 15 s, 12 kHz mono WAV in, one CSV
 * or JSON line per message out. ft8_decode_buffer() is the reusable entry point for a
 * program that already has the samples in memory.
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <stdbool.h>
#include <time.h>

#include "decode_ft8.h"
#include "ft8_core.h"
#include "ft8_constants.h"
#include "json_line.h"
#include "spectrogram.h"
#include "csrc/ft8_sync_capture.h"
#include "csrc/pool.h"

/* Wall and CPU clocks for the closing timing line. Both are reported because
 * their ratio is the parallel speedup actually achieved on this machine, which
 * is the number that matters when tuning FT8_NTHREADS on a small board -- a
 * ratio well under the thread count means threads are contending or the core is
 * throttling, not that the work failed to divide. */
static double wall_now(void) {
    struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + NS_TO_S * t.tv_nsec;
}
static double cpu_now(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t) != 0) return 0.0;
    return t.tv_sec + NS_TO_S * t.tv_nsec;
}

/* Minimal 16-bit PCM mono WAV reader -> int16 buffer. Returns #samples, or -1. */
static int read_wav12k(const char *path, int16_t *dst, int maxn, uint32_t *rate_out) {
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "cannot open %s\n", path); return -1; }
    unsigned char riff[WAV_RIFF_LEN];
    if (fread(riff, 1, WAV_RIFF_LEN, f) != WAV_RIFF_LEN || memcmp(riff, WAV_RIFF, WAV_TAG_LEN) || memcmp(riff + WAV_CHUNK_LEN, WAV_WAVE, WAV_TAG_LEN)) {
        fclose(f); fprintf(stderr, "not a WAV file\n"); return -1;
    }
    uint32_t rate = 0; uint16_t channels = 0, bits = 0; int got_fmt = 0, n = 0;
    unsigned char ch[WAV_CHUNK_LEN];
    while (fread(ch, 1, WAV_CHUNK_LEN, f) == WAV_CHUNK_LEN) {
        uint32_t sz = ch[WAV_TAG_LEN] | (ch[WAV_TAG_LEN+1] << 8) | (ch[WAV_TAG_LEN+2] << 16) | ((uint32_t)ch[WAV_TAG_LEN+3] << 24);
        if (!memcmp(ch, WAV_FMT, WAV_TAG_LEN)) {
            unsigned char fmt[WAV_FMT_LEN];
            uint32_t toread = sz < WAV_FMT_LEN ? sz : WAV_FMT_LEN;
            if (fread(fmt, 1, toread, f) != toread) break;
            channels = fmt[WAV_FMT_CHANNELS] | (fmt[WAV_FMT_CHANNELS+1] << 8);
            rate = fmt[WAV_FMT_RATE] | (fmt[WAV_FMT_RATE+1] << 8) | (fmt[WAV_FMT_RATE+2] << 16) | ((uint32_t)fmt[WAV_FMT_RATE+3] << 24);
            bits = fmt[WAV_FMT_BITS] | (fmt[WAV_FMT_BITS+1] << 8);
            got_fmt = 1;
            if (sz > toread) fseek(f, sz - toread, SEEK_CUR);
            if (sz & 1) fseek(f, 1, SEEK_CUR);
        } else if (!memcmp(ch, WAV_DATA, WAV_TAG_LEN)) {
            uint32_t nsamp = sz / SAMPLE_BYTES;
            if (nsamp > (uint32_t)maxn) nsamp = (uint32_t)maxn;
            unsigned char *raw = (unsigned char *)dst;       /* little-endian samples, converted in place */
            n = (int)(fread(raw, SAMPLE_BYTES, nsamp, f));
            for (int k = 0; k < n; k++) { unsigned lo = raw[2*k], hi = raw[2*k+1]; dst[k] = (int16_t)(lo | hi << 8); }
            break;
        } else {
            fseek(f, sz + (sz & 1), SEEK_CUR);
        }
    }
    fclose(f);
    if (!got_fmt) { fprintf(stderr, "no fmt chunk\n"); return -1; }
    if (channels != 1 || bits != SAMPLE_BITS) { fprintf(stderr, "need mono 16-bit PCM\n"); return -1; }
    if (rate_out) *rate_out = rate;
    return n;
}

extern int  import_hash_table(void *ctx, const char *path);
extern int  export_hash_table(void *ctx, const char *path);

/* All options: optionally import a callsign hash-table sidecar before
 * decoding and export the (accumulated) table afterward, so hashed callsigns
 * <...> heard in earlier windows resolve to real calls in later ones. Pass
 * NULL for hin/hout to disable. refine_fix, extra_deep: see decodeParamsFT8. */
int ft8_decode_buffer_opt(int16_t *samples, int nsamples, int depth, decodeArray *out,
                          const char *hin, const char *hout, bool refine_fix, bool extra_deep) {
    (void)nsamples;
    void *ctx = NULL;
    float dummy = 0.0f;
    new_decode_context(&ctx, &dummy);
    if (hin) import_hash_table(ctx, hin);
    decode_context_set_for_thread(ctx);

    decodeParamsFT8 p;
    set_default_decode_ft8_params(&p);
    p.apriori = false;
    p.nqsoprogress = 0;
    p.nfqso = QSO_FREQ;
    p.nfa = BAND_LOW;
    p.nfb = BAND_HIGH;
    p.emedelay = 0.0f;
    p.ndepth = depth;
    p.audio_samples = samples;
    p.refine_fix = refine_fix;
    p.extra_deep = extra_deep;

    out->cnt = 0;
    int rc = decode_ft8(&p, out);
    if (hout && export_hash_table(ctx, hout) != 0)
        fprintf(stderr, "cannot write %s, callsigns not saved\n", hout);
    destroy_decode_context(&ctx);
    return rc;
}

/* The reusable decode entry point.
 * samples: 12000 Hz mono int16 (up to 180000). Fills 'out' with results. */
int ft8_decode_buffer(int16_t *samples, int nsamples, int depth, decodeArray *out) {
    return ft8_decode_buffer_opt(samples, nsamples, depth, out, NULL, NULL, false, false);
}

static void usage(const char *prog) {
    fprintf(stderr, "usage: %s <wav> [depth] [hashtable_file] [" OPT_PNG "[=FILE]] [" OPT_EXTRA_DEEP "] [" OPT_JSON "] [" OPT_CTY "[=FILE]]\n", prog);
}

int main(int argc, char **argv) {
    const double t_wall0 = wall_now(), t_cpu0 = cpu_now();
    /* Pull the options out of argv before the positional parse, so the
     * existing <wav> [depth] [hashtable] contract (and regress.sh) is unchanged.
     * --refine-fix adds one more stage at depth 2, for command lines made for
     * earlier versions. With no =FILE, the name is derived from the WAV. */
    const char *pngfile = NULL;
    char pngauto[PATH_LEN];
    int wantpng = 0;
    bool refine_fix = false, extra_deep = false, json = false, wantcty = false;
    const char *ctyfile = NULL;
    { int w = 1;
      for (int i = 1; i < argc; i++) {
          if (!strcmp(argv[i], OPT_PNG)) { wantpng = 1; continue; }
          if (!strcmp(argv[i], OPT_REFINE_FIX)) { refine_fix = true; continue; }
          if (!strcmp(argv[i], OPT_EXTRA_DEEP)) { extra_deep = true; continue; }
          if (!strcmp(argv[i], OPT_JSON)) { json = true; continue; }
          if (!strcmp(argv[i], OPT_CTY)) { wantcty = true; continue; }
          if (!strncmp(argv[i], OPT_CTY_FILE, STR_LEN(OPT_CTY_FILE))) { wantcty = true; ctyfile = argv[i] + STR_LEN(OPT_CTY_FILE); continue; }
          if (!strncmp(argv[i], OPT_PNG_FILE, STR_LEN(OPT_PNG_FILE))) { wantpng = 1; pngfile = argv[i] + STR_LEN(OPT_PNG_FILE); continue; }
          if (argv[i][0] == '-' && argv[i][1]) {
              fprintf(stderr, "unknown option %s\n", argv[i]);
              usage(argv[0]);
              return EXIT_USAGE;
          }
          argv[w++] = argv[i];
      }
      argc = w;
    }
    if (getenv(ENV_SPECTROGRAM)) { wantpng = 1; pngfile = getenv(ENV_SPECTROGRAM); }

    if (argc < 2) { usage(argv[0]); return EXIT_USAGE; }
    int depth = extra_deep ? DEPTH_NORMAL : DEPTH_DEFAULT;
    if (argc >= 3) {
        const char *d = argv[2];
        if (d[0] < '0'+DEPTH_FAST || d[0] > '0'+DEPTH_DEEP || d[1]) {
            fprintf(stderr, "depth must be 1, 2 or 3, not %s\n", d);
            usage(argv[0]);
            return EXIT_USAGE;
        }
        depth = d[0] - '0';
        if (extra_deep && depth < DEPTH_NORMAL) {
            fprintf(stderr, OPT_EXTRA_DEEP " needs depth 2 or 3\n");
            usage(argv[0]);
            return EXIT_USAGE;
        }
    }
    const char *hashfile = (argc >= 4) ? argv[3] : NULL;  /* import+export sidecar */

    cty *countries = wantcty ? cty_load(ctyfile) : NULL;
    if (wantcty && !countries) { fprintf(stderr, "cannot read %s\n", ctyfile ? ctyfile : CTY_FILE); return EXIT_BAD_INPUT; }

    static int16_t samples[NMAX];
    memset(samples, 0, sizeof(samples));
    uint32_t rate = 0;
    int n = read_wav12k(argv[1], samples, NMAX, &rate);
    if (n < 0) return EXIT_BAD_INPUT;
    if (rate != FT8_FS) { fprintf(stderr, "expected " TO_STR(FT8_FS) " Hz, got %u\n", rate); return EXIT_BAD_INPUT; }

    decodeArray arr;
    arr.cnt = 0; arr.len = MAX_RESULTS;
    arr.results = malloc(sizeof(decodeResult) * arr.len);

    if (!json) puts(countries ? CSV_HEADER CSV_COUNTRY_HEADER : CSV_HEADER);
    /* the sync curve is only captured when we are going to draw it */
    ft8_sync_capture_enable(wantpng);
    ft8_decode_buffer_opt(samples, n, depth, &arr, hashfile, hashfile, refine_fix, extra_deep);
    for (size_t i = 0; i < arr.cnt; i++) {
        decodeResult *r = &arr.results[i];
        if (json) {
            fputs("{\"file\": ", stdout);
            json_string(stdout, argv[1]);
            printf(JSON_FILE_ROW, i);
            json_message(stdout, r, countries);
            puts("}");
        } else {
            printf(CSV_ROW, argv[1], i, r->decoded, r->sync, r->snr, r->extra_deep ? EXTRA_DEEP_MARK : "",
                   r->dr, r->freq, r->nap, r->qual);
            if (countries) printf(CSV_COUNTRY, sender_country(countries, r->decoded));
            putchar('\n');
        }
    }

    if (wantpng) {
        if (!pngfile) {                       /* <wav> -> <wav minus .wav>.png */
            const char *base = argv[1];
            size_t L = strlen(base);
            if (L > STR_LEN(EXT_WAV) && !strcasecmp(base + L - STR_LEN(EXT_WAV), EXT_WAV)) L -= STR_LEN(EXT_WAV);
            if (L > sizeof(pngauto) - sizeof EXT_PNG) L = sizeof(pngauto) - sizeof EXT_PNG;
            memcpy(pngauto, base, L); memcpy(pngauto + L, EXT_PNG, sizeof EXT_PNG);
            pngfile = pngauto;
        }
        specMark *marks = (specMark *)malloc(sizeof(specMark) * (arr.cnt ? arr.cnt : 1));
        for (size_t i = 0; i < arr.cnt; i++) {
            /* dr is the decoder's xdt (offset from the nominal 0.5 s lead-in) */
            marks[i].freq = arr.results[i].freq;
            marks[i].dt   = arr.results[i].dr + NOMINAL_START;
            /* prefix the CSV index so a box can be tied back to a printed line */
            snprintf(marks[i].text, sizeof(marks[i].text), "%zu %s", i, arr.results[i].decoded);
        }
        if (write_spectrogram_png(pngfile, samples, n, marks, (int)arr.cnt) == 0)
            fprintf(stderr, "spectrogram: wrote %s (%zu decode%s marked)\n",
                    pngfile, arr.cnt, arr.cnt == 1 ? "" : "s");
        free(marks);
    }

    free(arr.results);
    cty_free(countries);
    ft8_pool_stop();

    /* stderr, not stdout: regress.sh diffs stdout against the goldens */
    { double w = wall_now() - t_wall0, c = cpu_now() - t_cpu0;
      if (w > 0.0 && c > 0.0)
          fprintf(stderr, "elapsed %.3f s wall, %.3f s cpu (%.2fx)\n", w, c, c / w);
      else
          fprintf(stderr, "elapsed %.3f s\n", w); }
    return EXIT_OK;
}
