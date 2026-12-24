/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* spectrogram.c — WSJT-X-style waterfall PNG of the analysed WAV.
 *
 * Driver-level diagnostic, deliberately OUTSIDE csrc/: it must not perturb the
 * byte-exact decode path. It only reads the int16 sample buffer after decoding
 * and (optionally) annotates the decodes the run produced.
 *
 * Zero new dependencies. The PNG is written by hand:
 *   - colour type 3 (8-bit palette) so the raster is 1 byte/pixel,
 *   - a valid zlib stream built from DEFLATE *stored* blocks (BTYPE=00), which
 *     needs no compressor at all — just adler32 over the raw data and crc32
 *     over each chunk. Larger than a compressed PNG, but provably correct and
 *     ~60 lines instead of linking zlib.
 *
 * Layout matches the WSJT-X wide graph: frequency across, time downward.
 * It uses the decoder's FFT (csrc/fft.h) and window.
 *
 * Tunables (all optional):
 *   FT8_SPEC_FMIN / FT8_SPEC_FMAX   Hz, default 0 / 4000
 *   FT8_SPEC_MIN  / FT8_SPEC_MAX    dB relative to the per-bin noise MEAN mapped
 *                                   to the bottom/top of the palette, default -8/24
 *   FT8_SPEC_ROWPX                  pixel rows per spectrum, default 2
 *   FT8_SPEC_FLATTIME=1             also subtract each row's median level, which
 *                                   removes AGC pumping / noise bursts so weak
 *                                   signals stay visible through them (off by
 *                                   default: it discards real level information)
 *   FT8_SPEC_DEBUG=FILE             dump per-bin "col Hz floor mean max"
 *   FT8_SPEC_MARKS=0                suppress the decode markers
 *   FT8_SPEC_LABELS=0               keep the boxes, drop the message text
 *   FT8_SPEC_BOX=0                  keep the labels, drop the bounding boxes
 *   FT8_SPEC_SYNC=0                 drop the sync curve
 *   FT8_SPEC_RULER=0                drop the frequency ruler strip entirely, so
 *                                   the raster is exactly the waterfall.
 *   FT8_SPEC_SYNCMAX=f              full-scale value for it, default 6.0
 *   FT8_SPEC_SYNCH=n                its height in pixels, default 90
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>

#include "ft8_constants.h"
#include "spectrogram.h"
#include "csrc/ft8_sync_capture.h"

#include "csrc/fft.h"
extern void nuttal_window(float *win, int *np);
extern void new_decode_context(void **out, float *nsps);
extern void destroy_decode_context(void **in);


/* ------------------------------------------------------------------ PNG ---- */

static uint32_t crc_tab[256];
static int crc_ready = 0;
static void crc_init(void) {
    for (uint32_t n = 0; n < 256; n++) {
        uint32_t c = n;
        for (int k = 0; k < 8; k++) c = (c & 1) ? CRC32_POLY ^ (c >> 1) : c >> 1;
        crc_tab[n] = c;
    }
    crc_ready = 1;
}
static uint32_t crc32_buf(const unsigned char *b, size_t n, uint32_t c) {
    if (!crc_ready) crc_init();
    for (size_t i = 0; i < n; i++) c = crc_tab[(c ^ b[i]) & 0xff] ^ (c >> 8);
    return c;
}
static void be32(unsigned char *p, uint32_t v) {
    p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v;
}
static void put_chunk(FILE *f, const char *tag, const unsigned char *data, size_t len) {
    unsigned char hdr[PNG_CHUNK_LEN];
    be32(hdr, (uint32_t)len);
    memcpy(hdr + PNG_CHUNK_LEN - PNG_TAG_LEN, tag, PNG_TAG_LEN);
    fwrite(hdr, 1, PNG_CHUNK_LEN, f);
    if (len) fwrite(data, 1, len, f);
    uint32_t c = crc32_buf((const unsigned char *)tag, PNG_TAG_LEN, CRC32_START);
    if (len) c = crc32_buf(data, len, c);
    unsigned char cb[4]; be32(cb, c ^ CRC32_START);
    fwrite(cb, 1, 4, f);
}

/* zlib stream of DEFLATE stored blocks over `raw` */
static unsigned char *zlib_stored(const unsigned char *raw, size_t n, size_t *out_len) {
    size_t nblk = (n + DEFLATE_MAX-1) / DEFLATE_MAX; if (!nblk) nblk = 1;
    size_t cap = ZLIB_HEADER_LEN + nblk * DEFLATE_HEADER_LEN + n + ADLER_LEN;
    unsigned char *z = (unsigned char *)malloc(cap);
    if (!z) return NULL;
    size_t o = 0;
    z[o++] = ZLIB_CMF; z[o++] = ZLIB_FLG;                    /* CMF/FLG, (0x7801 % 31)==0 */
    size_t off = 0;
    do {
        size_t len = n - off; if (len > DEFLATE_MAX) len = DEFLATE_MAX;
        int final = (off + len >= n);
        z[o++] = (unsigned char)(final ? 1 : 0);     /* BFINAL, BTYPE=00 (stored) */
        z[o++] = (unsigned char)(len & 0xff);
        z[o++] = (unsigned char)(len >> 8);
        z[o++] = (unsigned char)(~len & 0xff);
        z[o++] = (unsigned char)((~len >> 8) & 0xff);
        if (len) memcpy(z + o, raw + off, len);
        o += len; off += len;
    } while (off < n);
    uint32_t a = 1, b = 0;                            /* adler32 */
    for (size_t i = 0; i < n; i++) { a = (a + raw[i]) % ADLER_MOD; b = (b + a) % ADLER_MOD; }
    be32(z + o, (b << 16) | a); o += ADLER_LEN;
    *out_len = o;
    return z;
}

/* px: height rows of `width` palette indices (top row first) */
static int write_png8(const char *path, const unsigned char *px, int width, int height,
                      const unsigned char pal[PALETTE_SIZE][RGB]) {
    FILE *f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "spectrogram: cannot write %s\n", path); return -1; }
    static const unsigned char sig[PNG_SIGNATURE_LEN] = PNG_SIGNATURE;
    fwrite(sig, 1, PNG_SIGNATURE_LEN, f);

    unsigned char ihdr[PNG_IHDR_LEN];
    be32(ihdr, (uint32_t)width); be32(ihdr + 4, (uint32_t)height);
    ihdr[8] = PNG_BIT_DEPTH; ihdr[9] = PNG_COLOR_PALETTE; ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;
    put_chunk(f, PNG_IHDR, ihdr, PNG_IHDR_LEN);
    put_chunk(f, PNG_PLTE, (const unsigned char *)pal, PALETTE_SIZE * RGB);

    size_t rawn = (size_t)height * (1 + (size_t)width);
    unsigned char *raw = (unsigned char *)malloc(rawn);
    if (!raw) { fclose(f); return -1; }
    for (int y = 0; y < height; y++) {
        raw[(size_t)y * (1 + width)] = 0;             /* filter: none */
        memcpy(raw + (size_t)y * (1 + width) + 1, px + (size_t)y * width, width);
    }
    size_t zn = 0;
    unsigned char *z = zlib_stored(raw, rawn, &zn);
    free(raw);
    if (!z) { fclose(f); return -1; }
    put_chunk(f, PNG_IDAT, z, zn);
    free(z);
    put_chunk(f, PNG_IEND, NULL, 0);
    fclose(f);
    return 0;
}

static void build_palette(unsigned char pal[PALETTE_SIZE][RGB]);
/* --------------------------------------------------------------- palette --- */
/* WSJT-X wide-graph feel: navy -> blue noise floor -> grey -> yellow -> red.
 * The gradient first, then the fixed colours (COL_*). */
void spectrogram_palette(unsigned char pal[PALETTE_SIZE][RGB]) { build_palette(pal); }
static void build_palette(unsigned char pal[PALETTE_SIZE][RGB]) {
    static const struct { float t; int r, g, b; } cp[] = {
        { 0.00f,   0,   0,  36 }, { 0.18f,   8,  16, 150 }, { 0.38f,  22,  36, 210 },
        { 0.55f,  70, 110, 205 }, { 0.66f, 170, 185, 190 }, { 0.76f, 236, 232, 120 },
        { 0.86f, 255, 224,  40 }, { 0.94f, 255, 150,  10 }, { 1.00f, 214,  26,  20 },
    };
    const int NCP = (int)(sizeof cp / sizeof cp[0]);
    for (int i = 0; i < GRADIENT_SIZE; i++) {
        float t = i / (float)(GRADIENT_SIZE-1);
        int k = 0; while (k < NCP - 2 && t > cp[k + 1].t) k++;
        float u = (t - cp[k].t) / (cp[k + 1].t - cp[k].t);
        if (u < 0) u = 0;
        if (u > 1) u = 1;
        pal[i][0] = (unsigned char)(cp[k].r + u * (cp[k + 1].r - cp[k].r) + 0.5f);
        pal[i][1] = (unsigned char)(cp[k].g + u * (cp[k + 1].g - cp[k].g) + 0.5f);
        pal[i][2] = (unsigned char)(cp[k].b + u * (cp[k + 1].b - cp[k].b) + 0.5f);
    }
    pal[COL_RULER][0]=0;   pal[COL_RULER][1]=0;   pal[COL_RULER][2]=0;    /* ruler background */
    pal[COL_TICK][0]=190; pal[COL_TICK][1]=190; pal[COL_TICK][2]=190;  /* ruler ticks/text */
    pal[COL_TEXT][0]=255; pal[COL_TEXT][1]=255; pal[COL_TEXT][2]=255;  /* decode marker     */
    pal[COL_TEXT_HOT][0]=255; pal[COL_TEXT_HOT][1]=60;  pal[COL_TEXT_HOT][2]=60;   /* decode marker hot */
    pal[COL_TEXT_BACK][0]=12;  pal[COL_TEXT_BACK][1]=12;  pal[COL_TEXT_BACK][2]=28;   /* label backdrop     */
    pal[COL_BOX][0]=255; pal[COL_BOX][1]=0;   pal[COL_BOX][2]=255;  /* signal bounding box */
    pal[COL_SYNC][0]=255; pal[COL_SYNC][1]=255; pal[COL_SYNC][2]=255;  /* sync curve          */
    pal[COL_THRESHOLD][0]=140; pal[COL_THRESHOLD][1]=140; pal[COL_THRESHOLD][2]=150;  /* syncmin threshold   */
}

/* 6x9 glyph cell -- cap height 9 px, i.e. about 10 pt at 96 dpi.
 * ASCII 32..95, one uint16 per column, bit0 = top row. At this size the
 * digit zero carries a real slash, so 0/O need no workaround; 5/S, 1/I,
 * 2/Z and 8/B are distinct by shape. Unmapped codepoints draw a lozenge. */
static const unsigned short font6x9[GLYPH_COUNT][GLYPH_W] = {
    {0x000,0x000,0x000,0x000,0x000,0x000}, /* sp */
    {0x01C,0x002,0x1A2,0x192,0x00A,0x00C}, /* ! */
    {0x01C,0x002,0x1A2,0x192,0x00A,0x00C}, /* " */
    {0x01C,0x002,0x1A2,0x192,0x00A,0x00C}, /* # */
    {0x01C,0x002,0x1A2,0x192,0x00A,0x00C}, /* $ */
    {0x01C,0x002,0x1A2,0x192,0x00A,0x00C}, /* % */
    {0x01C,0x002,0x1A2,0x192,0x00A,0x00C}, /* & */
    {0x000,0x000,0x007,0x007,0x000,0x000}, /* ' */
    {0x01C,0x002,0x1A2,0x192,0x00A,0x00C}, /* ( */
    {0x01C,0x002,0x1A2,0x192,0x00A,0x00C}, /* ) */
    {0x092,0x054,0x038,0x038,0x054,0x092}, /* * */
    {0x010,0x010,0x07E,0x07E,0x010,0x010}, /* + */
    {0x000,0x100,0x1C0,0x0C0,0x000,0x000}, /* , */
    {0x010,0x010,0x010,0x010,0x010,0x010}, /* - */
    {0x000,0x000,0x0C0,0x0C0,0x000,0x000}, /* . */
    {0x180,0x040,0x020,0x010,0x00C,0x003}, /* / */
    {0x0FE,0x141,0x121,0x119,0x105,0x0FE}, /* 0 */
    {0x100,0x102,0x1FF,0x1FF,0x100,0x100}, /* 1 */
    {0x182,0x141,0x121,0x111,0x109,0x106}, /* 2 */
    {0x082,0x101,0x111,0x111,0x111,0x0EE}, /* 3 */
    {0x030,0x028,0x024,0x022,0x1FF,0x020}, /* 4 */
    {0x08F,0x109,0x109,0x109,0x109,0x0F1}, /* 5 */
    {0x0FE,0x109,0x109,0x109,0x109,0x0F2}, /* 6 */
    {0x001,0x001,0x1C1,0x031,0x00D,0x003}, /* 7 */
    {0x0EE,0x111,0x111,0x111,0x111,0x0EE}, /* 8 */
    {0x08E,0x111,0x111,0x111,0x111,0x0FE}, /* 9 */
    {0x000,0x000,0x0C6,0x0C6,0x000,0x000}, /* : */
    {0x01C,0x002,0x1A2,0x192,0x00A,0x00C}, /* ; */
    {0x010,0x028,0x044,0x082,0x101,0x000}, /* < */
    {0x044,0x044,0x044,0x044,0x044,0x044}, /* = */
    {0x000,0x101,0x082,0x044,0x028,0x010}, /* > */
    {0x002,0x001,0x1A1,0x1B1,0x009,0x006}, /* ? */
    {0x01C,0x002,0x1A2,0x192,0x00A,0x00C}, /* @ */
    {0x1FC,0x022,0x021,0x021,0x022,0x1FC}, /* A */
    {0x1FF,0x111,0x111,0x111,0x111,0x0EE}, /* B */
    {0x0FE,0x101,0x101,0x101,0x101,0x082}, /* C */
    {0x1FF,0x101,0x101,0x101,0x101,0x0FE}, /* D */
    {0x1FF,0x111,0x111,0x111,0x111,0x101}, /* E */
    {0x1FF,0x011,0x011,0x011,0x011,0x001}, /* F */
    {0x0FE,0x101,0x101,0x111,0x111,0x0F2}, /* G */
    {0x1FF,0x010,0x010,0x010,0x010,0x1FF}, /* H */
    {0x000,0x101,0x1FF,0x1FF,0x101,0x000}, /* I */
    {0x0C0,0x100,0x100,0x101,0x1FF,0x0FF}, /* J */
    {0x1FF,0x010,0x028,0x044,0x082,0x101}, /* K */
    {0x1FF,0x100,0x100,0x100,0x100,0x100}, /* L */
    {0x1FF,0x006,0x00C,0x00C,0x006,0x1FF}, /* M */
    {0x1FF,0x006,0x00C,0x010,0x020,0x1FF}, /* N */
    {0x0FE,0x101,0x101,0x101,0x101,0x0FE}, /* O */
    {0x1FF,0x011,0x011,0x011,0x011,0x00E}, /* P */
    {0x0FE,0x101,0x101,0x141,0x081,0x17E}, /* Q */
    {0x1FF,0x011,0x011,0x031,0x051,0x18E}, /* R */
    {0x08E,0x111,0x111,0x111,0x111,0x0E2}, /* S */
    {0x001,0x001,0x1FF,0x1FF,0x001,0x001}, /* T */
    {0x0FF,0x100,0x100,0x100,0x100,0x0FF}, /* U */
    {0x03F,0x0C0,0x100,0x100,0x0C0,0x03F}, /* V */
    {0x1FF,0x060,0x030,0x030,0x060,0x1FF}, /* W */
    {0x183,0x06C,0x010,0x010,0x06C,0x183}, /* X */
    {0x003,0x00C,0x1F0,0x1F0,0x00C,0x003}, /* Y */
    {0x1C1,0x121,0x111,0x109,0x105,0x103}, /* Z */
    {0x01C,0x002,0x1A2,0x192,0x00A,0x00C}, /* [ */
    {0x01C,0x002,0x1A2,0x192,0x00A,0x00C}, /* bslash */
    {0x01C,0x002,0x1A2,0x192,0x00A,0x00C}, /* ] */
    {0x01C,0x002,0x1A2,0x192,0x00A,0x00C}, /* ^ */
    {0x100,0x100,0x100,0x100,0x100,0x100}, /* _ */
};

static void draw_char(unsigned char *px, int W, int H, int x, int y, char ch, unsigned char c) {
    int cp = (unsigned char)ch;
    if (cp >= 'a' && cp <= 'z') cp -= 'a' - 'A';          /* fold to the uppercase table */
    if (cp < GLYPH_FIRST || cp > GLYPH_LAST) cp = '?';
    const unsigned short *g = font6x9[cp - GLYPH_FIRST];
    for (int cx = 0; cx < GLYPH_W; cx++)
        for (int cy = 0; cy < GLYPH_H; cy++)
            if (g[cx] & (1 << cy)) {
                int X = x + cx, Y = y + cy;
                if (X >= 0 && X < W && Y >= 0 && Y < H) px[(size_t)Y * W + X] = c;
            }
}
static void draw_int(unsigned char *px, int W, int H, int x, int y, int v, unsigned char c) {
    char b[12]; int n = snprintf(b, sizeof b, "%d", v);
    for (int i = 0; i < n; i++) draw_char(px, W, H, x + i * GLYPH_ADV, y, b[i], c);
}

/* Decoded message drawn HORIZONTALLY, anchored to the right of the decode's box.
 *
 * Stacked vertical text was compact -- only GLYPH_W wide, so it occluded almost
 * nothing -- but reading a callsign one letter at a time down the page is slow,
 * and legibility is the entire point of the label. Horizontal costs width and
 * will overlap neighbouring signals on a busy band; that is the trade.
 *
 * A dark backdrop is painted first because white on blue speckle is otherwise
 * unreadable. The caller staggers the y positions, so this only clips. */
static void draw_label_horizontal(unsigned char *px, int W, int H, int x, int y,
                                  const char *text, int ymax) {
    int n = 0;
    while (text[n] && n < SPEC_LABEL_CHARS) n++;
    while (n > 0 && text[n - 1] == ' ') n--;                  /* trim padding */
    if (n <= 0) return;
    if (y < 1 || y + GLYPH_H >= ymax) return;                 /* no room vertically */

    int wpx = n * GLYPH_ADV;
    if (x + wpx + 1 >= W) x = W - wpx - 2;                    /* keep it on canvas */
    if (x < 1) {
        x = 1;
        if (wpx > W - 3) n = (W - 3) / GLYPH_ADV;             /* truncate, never overflow */
    }

    for (int Y = y - 1; Y <= y + GLYPH_H; Y++)                /* backdrop */
        for (int X = x - 1; X <= x + n * GLYPH_ADV; X++)
            if (X >= 0 && X < W && Y >= 0 && Y < ymax) px[(size_t)Y * W + X] = COL_TEXT_BACK;
    for (int i = 0; i < n; i++)
        draw_char(px, W, H, x + i * GLYPH_ADV, y, text[i], COL_TEXT);
}

/* --------------------------------------------------------------- render ---- */

static float envf(const char *k, float dflt) {
    const char *v = getenv(k); return v ? (float)atof(v) : dflt;
}

/* Compute the palette-indexed raster. Split out of write_spectrogram_png so a
 * program that embeds the decoder can draw the picture itself. Passing
 * marks=NULL/nmarks=0 gives the clean waterfall + sync curve + ruler.
 *
 * Returns 0 on success. *out_px is heap-allocated and owned by the caller;
 * geometry is reported through the out-params so a JS renderer can place
 * overlays with the same b0/s0 the raster was built with. */
int spectrogram_render(const int16_t *samples, int nsamples,
                       const specMark *marks, int nmarks,
                       unsigned char **out_px, int *out_w, int *out_h,
                       int *out_ruler_y, float *out_bin_hz, float *out_row_sec,
                       int *out_first_bin, int *out_first_sample) {
    const float fmin = envf(ENV_SPEC_FMIN, SPEC_FMIN_HZ);
    const float fmax = envf(ENV_SPEC_FMAX, SPEC_FMAX_HZ);
    const float dbmin = envf(ENV_SPEC_MIN, SPEC_MIN_DB);
    const float dbmax = envf(ENV_SPEC_MAX, SPEC_MAX_DB);
    const int flattime = (int)envf(ENV_SPEC_FLATTIME, SPEC_OFF);
    int rowpx = (int)envf(ENV_SPEC_ROWPX, SPEC_ROWPX);
    if (rowpx < 1) rowpx = 1;
    if (rowpx > SPEC_ROWPX_MAX) rowpx = SPEC_ROWPX_MAX;
    const int   domarks  = (int)envf(ENV_SPEC_MARKS, SPEC_ON);
    const int   dolabels = (int)envf(ENV_SPEC_LABELS, SPEC_ON);
    const int   dobox    = (int)envf(ENV_SPEC_BOX, SPEC_ON);
    const int   dosync   = (int)envf(ENV_SPEC_SYNC, SPEC_ON);
    const int   doruler  = (int)envf(ENV_SPEC_RULER, SPEC_ON);
    const float syncmax  = envf(ENV_SPEC_SYNCMAX, SPEC_SYNCMAX);
    int         synch    = (int)envf(ENV_SPEC_SYNCH, SPEC_SYNCH);

    const float df = (float)FT8_FS / NFFT_SPEC;                 /* 3.125 Hz */
    int b0 = (int)(fmin / df + 0.5f), b1 = (int)(fmax / df + 0.5f);
    if (b0 < 0) b0 = 0;
    if (b1 > NH_SPEC) b1 = NH_SPEC;
    if (b1 <= b0) return -1;

    /* Trim leading/trailing digital silence. A window straddling the hard cut at
     * the end of a recording sees a step discontinuity, which splatters across
     * the whole band and saturates the last rows — an artefact of the window,
     * not of the signal. */
    int s0 = 0, s1 = nsamples - 1;
    while (s0 < nsamples && samples[s0] == 0) s0++;
    while (s1 > s0 && samples[s1] == 0) s1--;
    if (s1 - s0 + 1 < NFFT_SPEC * 4) { s0 = 0; s1 = nsamples - 1; }   /* nothing usable */
    else { s0 += NH_SPEC; s1 -= NH_SPEC; }   /* half-window guard at both ends */
    const int span_n = s1 - s0 + 1;

    const int W = b1 - b0;
    const int rows = (span_n - NFFT_SPEC) / NSTEP + 1;
    if (rows < 2) return -1;
    const int H = rows * rowpx + (doruler ? SPEC_MARGIN : 0);

    float *win = (float *)malloc(sizeof(float) * NFFT_SPEC);
    float *buf = (float *)ft8_alloc(sizeof(float) * NFFT_SPEC), *z = (float *)ft8_alloc(sizeof(float) * (NFFT_SPEC + 2));
    float *pw  = (float *)malloc(sizeof(float) * (size_t)rows * W);
    unsigned char *px = (unsigned char *)calloc((size_t)W * H, 1);
    if (!win || !buf || !pw || !px) { free(win); ft8_free(buf); ft8_free(z); free(pw); free(px); return -1; }

    int np = NFFT_SPEC; nuttal_window(win, &np);
    { void *ctx = NULL; float none = 0.0f;                   /* the first context sets up the shared tables */
      new_decode_context(&ctx, &none); destroy_decode_context(&ctx); }

    /* ---- STFT ---- */
    for (int r = 0; r < rows; r++) {
        const int ia = s0 + r * NSTEP;
        float bins[NH_SPEC + 1];
        for (int t = 0; t < NFFT_SPEC; t++) buf[t] = (float)samples[ia + t] * win[t];
        ft8_power_spectrum(buf, z, bins + 1, NH_SPEC, 1.0f);
        bins[0] = (z[0] + z[1]) * (z[0] + z[1]);
        memcpy(pw + (size_t)r * W, bins + b0, sizeof(float) * (size_t)W);
    }

    /* ---- per-bin noise reference ----
     * An FT8 frame occupies ~12.6 of 15 s, so the lowest decile of each bin
     * lands in the inter-transmission gap: a signal-free floor estimate that
     * tracks the receiver passband and band noise per frequency.
     *
     * |X|^2 of Gaussian noise is exponential, whose 10th percentile is
     * -ln(0.9)*mu = 0.10536*mu. Scaling the order statistic back up to mu puts
     * the *mean* noise power at 0 dB, so the palette range is anchored to a
     * physically meaningful level instead of ~9.8 dB below one. ---- */
    float *col  = (float *)malloc(sizeof(float) * rows);
    float *flo  = (float *)malloc(sizeof(float) * W);
    float *rowp = (float *)malloc(sizeof(float) * rows);
    int   *keep = (int *)malloc(sizeof(int) * rows);
    if (!col || !flo || !rowp || !keep) {
        free(win); ft8_free(buf); ft8_free(z); free(pw); free(px); free(col); free(flo); free(rowp); free(keep);
        return -1;
    }

    /* Reject digitally-silent rows before taking the percentile. Recordings
     * often contain exact-zero runs (this corpus has runs up to 0.6 s), and the
     * FT8 inter-transmission gap is 2.36 s = 15.7% of the frame — comfortably
     * more than the 10% quantile — so zeros can otherwise capture the estimate
     * and drive the whole column to saturation. */
    for (int r = 0; r < rows; r++) {
        double t = 0.0;
        for (int c = 0; c < W; c++) t += pw[(size_t)r * W + c];
        rowp[r] = (float)t;
    }
    { float *tmp = (float *)malloc(sizeof(float) * rows);
      memcpy(tmp, rowp, sizeof(float) * rows);
      for (int i = 0; i <= rows / 2; i++) {                 /* partial sort to median */
          int m = i; for (int j = i + 1; j < rows; j++) if (tmp[j] < tmp[m]) m = j;
          float t = tmp[i]; tmp[i] = tmp[m]; tmp[m] = t;
      }
      float thresh = tmp[rows / 2] * SPEC_SILENT;
      free(tmp);
      int nk = 0;
      for (int r = 0; r < rows; r++) if (rowp[r] > thresh) keep[nk++] = r;
      if (nk < SPEC_MIN_ROWS) { nk = 0; for (int r = 0; r < rows; r++) keep[nk++] = r; }  /* give up gracefully */
      const int kq = nk / SPEC_QUANTILE > 0 ? nk / SPEC_QUANTILE : 1;
      for (int c = 0; c < W; c++) {
          for (int i = 0; i < nk; i++) col[i] = pw[(size_t)keep[i] * W + c];
          for (int i = 0; i <= kq; i++) {                    /* partial sort up to kq */
              int m = i; for (int j = i + 1; j < nk; j++) if (col[j] < col[m]) m = j;
              float t = col[i]; col[i] = col[m]; col[m] = t;
          }
          flo[c] = (col[kq] > SPEC_TINY ? col[kq] : SPEC_TINY) * SPEC_P10_TO_MEAN;
      }
    }
    free(col); free(rowp); free(keep);

    if (getenv(ENV_SPEC_DEBUG)) {
        FILE *dbg = fopen(getenv(ENV_SPEC_DEBUG), "w");
        if (dbg) {
            for (int c = 0; c < W; c++) {
                double mean = 0.0, mx = 0.0;
                for (int r = 0; r < rows; r++) {
                    double v = pw[(size_t)r * W + c];
                    mean += v; if (v > mx) mx = v;
                }
                mean /= rows;
                fprintf(dbg, "%d %.2f %10.4g %10.4g %10.4g\n", c, (c + b0) * df,
                        (double)flo[c], mean, mx);
            }
            fclose(dbg);
        }
    }

    /* ---- map to palette ---- */
    const float sig_hz_g = (float)NTONES * FT8_BAUD;      /* signal width, for label placement */
    const float span = (dbmax - dbmin) > SPEC_MIN_SPAN ? (dbmax - dbmin) : 1.0f;
    /* power -> dB above the per-bin noise mean, in place */
    for (int r = 0; r < rows; r++)
        for (int c = 0; c < W; c++) {
            float p = pw[(size_t)r * W + c];
            pw[(size_t)r * W + c] = 10.0f * log10f((p > SPEC_TINY ? p : SPEC_TINY) / flo[c]);
        }

    /* Optional second whitening pass, across frequency this time. The per-bin
     * floor tracks the passband shape but is static, so a noise burst or AGC
     * step lifts every bin together and washes out the whole time slice.
     * Subtracting each row's median removes that common-mode level. */
    if (flattime) {
        float *tmp = (float *)malloc(sizeof(float) * W);
        if (tmp) {
            for (int r = 0; r < rows; r++) {
                memcpy(tmp, pw + (size_t)r * W, sizeof(float) * W);
                for (int i = 0; i <= W / 2; i++) {
                    int m = i; for (int j = i + 1; j < W; j++) if (tmp[j] < tmp[m]) m = j;
                    float t = tmp[i]; tmp[i] = tmp[m]; tmp[m] = t;
                }
                /* median of noise-only dB sits ~1.6 dB below the mean (exponential) */
                float off = tmp[W / 2] + SPEC_MEDIAN_DB;
                for (int c = 0; c < W; c++) pw[(size_t)r * W + c] -= off;
            }
            free(tmp);
        }
    }

    for (int r = 0; r < rows; r++)
        for (int c = 0; c < W; c++) {
            float db = pw[(size_t)r * W + c];
            float u = (db - dbmin) / span;
            if (u < 0.0f) u = 0.0f;
            if (u > 1.0f) u = 1.0f;
            unsigned char v = (unsigned char)(u * (float)(GRADIENT_SIZE-1) + 0.5f);
            for (int k = 0; k < rowpx; k++) px[((size_t)r * rowpx + k) * W + c] = v;
        }
    free(flo);

    /* ---- frequency ruler ---- */
    const int yruler = rows * rowpx;
    if (doruler) {
        for (int y = yruler; y < H; y++)
            for (int c = 0; c < W; c++) px[(size_t)y * W + c] = COL_RULER;
        for (int f = 0; f <= SPEC_RULER_END; f += SPEC_TICK) {
            int c = (int)(f / df + 0.5f) - b0;
            if (c < 0 || c >= W) continue;
            int len = (f % SPEC_TICK_LABEL == 0) ? SPEC_TICK_LEN_LABEL : SPEC_TICK_LEN;
            for (int y = yruler; y < yruler + len && y < H; y++) px[(size_t)y * W + c] = COL_TICK;
            if (f % SPEC_TICK_LABEL == 0) {
                char b[8]; int n = snprintf(b, sizeof b, "%d", f);
                int tx = c - (n * GLYPH_ADV - 1) / 2;
                if (tx < 0) tx = 0;
                if (tx + n * GLYPH_ADV > W) tx = W - n * GLYPH_ADV;
                draw_int(px, W, H, tx, yruler + SPEC_RULER_TEXT_Y, f, COL_TICK);
            }
        }
    }

    /* ---- decode overlay: a magenta box per signal, plus its numbered label ---- */
    if (domarks && marks) {
        /* Two passes: every box first, then every label. In a single pass a
         * later decode's box is drawn over an earlier decode's label and cuts a
         * magenta line straight through the text. */
        if (dobox) {
            for (int m = 0; m < nmarks; m++) {
                int c = (int)(marks[m].freq / df + 0.5f) - b0;
                int r = (int)(((marks[m].dt * FT8_FS) - s0) / NSTEP + 0.5f) * rowpx;
                if (c < 0 || c >= W) continue;
                if (r < 0) r = 0;
                if (r > yruler - 1) r = yruler - 1;
                /* Magenta box around the signal's actual time-frequency extent.
                 * Frequency: the decoder reports the BASE tone and 8-FSK tones
                 * run upward at FT8_BAUD spacing, so the signal spans
                 * f0 .. f0 + NTONES*FT8_BAUD = 50 Hz, i.e. 16 columns at 3.125 Hz
                 * bins. Time: one transmission is NSYMBOLS*NSPS/FT8_FS = 12.64 s. */
                const float sig_sec = ((float)NSYMBOLS * (float)NSPS) / (float)FT8_FS;
                int x0 = c - 1;
                int x1 = c + (int)(sig_hz_g / df + 0.5f);
                int y0 = r - 1;
                int y1 = r + (int)((sig_sec * FT8_FS) / NSTEP + 0.5f) * rowpx;
                if (x0 < 0) x0 = 0;
                if (x1 > W-1) x1 = W-1;
                if (y0 < 0) y0 = 0;
                if (y1 > yruler-1) y1 = yruler-1;
                for (int x = x0; x <= x1; x++) { px[(size_t)y0*W+x] = COL_BOX; px[(size_t)y1*W+x] = COL_BOX; }
                for (int y = y0; y <= y1; y++) { px[(size_t)y*W+x0] = COL_BOX; px[(size_t)y*W+x1] = COL_BOX; }
            }
        }

        /* Horizontal labels cannot dodge sideways the way the narrow vertical
         * ones could, so they are staggered down the image instead: each sits at
         * its own decode's start row, but never closer than SPEC_LABEL_STEP to the
         * previous. A cluster of decodes at similar times becomes a readable
         * ladder rather than a pile. */
        int prev_label_y = -SPEC_LABEL_STEP;
        if (dolabels) {
            for (int m = 0; m < nmarks; m++) {
                int c = (int)(marks[m].freq / df + 0.5f) - b0;
                int r = (int)(((marks[m].dt * FT8_FS) - s0) / NSTEP + 0.5f) * rowpx;
                if (c < 0 || c >= W || !marks[m].text[0]) continue;
                if (r < 0) r = 0;
                if (r > yruler - 1) r = yruler - 1;
                int ly = r;
                if (ly < prev_label_y + SPEC_LABEL_STEP) ly = prev_label_y + SPEC_LABEL_STEP;
                int lx = c + (int)(sig_hz_g / df + 0.5f) + SPEC_LABEL_GAP;   /* right of the box */
                draw_label_horizontal(px, W, H, lx, ly, marks[m].text, yruler);
                prev_label_y = ly;
            }
        }
    }

    /* ---- sync curve: why each candidate was or was not picked up ----------
     * sync8's red[] is normalised sync power per frequency bin, and a candidate
     * is taken wherever red[n] >= syncmin. Drawing it under the waterfall on the
     * same frequency axis lines each peak up with the trace that produced it,
     * and the dashed threshold line shows how close the near-misses came.
     *
     * Clamped rather than auto-scaled: a strong signal can reach red ~85 while
     * syncmin is 1.6, so autoscaling would flatten everything of interest into
     * the bottom two pixels. */
    if (dosync) {
        const float *red = NULL; int sia = 0, sib = 0; float sdf = 0.0f, smin = 0.0f;
        int nbin = ft8_sync_get(&red, &sia, &sib, &sdf, &smin);
        if (nbin > 0 && synch > SPEC_SYNCH_MIN) {
            if (synch > yruler / 2) synch = yruler / 2;
            const int ybot = yruler - 1, ytop = ybot - synch;
            const float sc = (syncmax > SPEC_SYNCMAX_MIN) ? syncmax : SPEC_SYNCMAX;

            for (int x = 0; x < W; x++)                       /* dim the strip */
                for (int y = ytop; y <= ybot; y++) {
                    unsigned char v = px[(size_t)y * W + x];
                    px[(size_t)y * W + x] = (unsigned char)(v / SPEC_DIM);
                }

            /* The threshold line is clipped to sia..sib, the range sync8 actually
             * searched. It used to run the full width, which put dashes below
             * 200 Hz (nfa) where the CURVE correctly stops -- so the strip looked
             * like a curve that failed to start rather than a region with no data
             * in it. */
            int ythr = ybot - (int)((smin / sc) * synch + 0.5f);   /* threshold */
            if (ythr >= ytop && ythr <= ybot)
                for (int x = 0; x < W; x += SPEC_DASH) {
                    int n = x + b0;
                    if (n < sia || n > sib) continue;
                    px[(size_t)ythr * W + x] = COL_THRESHOLD;
                }

            int prev = -1;
            for (int x = 0; x < W; x++) {
                int n = x + b0;                        /* red[] is indexed by bin */
                if (n < sia || n > sib || n >= nbin) { prev = -1; continue; }
                float v = red[n];
                if (!(v == v)) { prev = -1; continue; }          /* NaN guard */
                if (v < 0.0f) v = 0.0f;
                if (v > sc)   v = sc;
                int y = ybot - (int)((v / sc) * synch + 0.5f);
                if (y < ytop) y = ytop;
                if (prev >= 0) {                                  /* join to previous */
                    int lo = y < prev ? y : prev, hi = y < prev ? prev : y;
                    for (int yy = lo; yy <= hi; yy++) px[(size_t)yy * W + x] = COL_SYNC;
                } else {
                    px[(size_t)y * W + x] = COL_SYNC;
                }
                prev = y;
            }
        }
    }

    free(win); ft8_free(buf); ft8_free(z); free(pw);
    *out_px = px;
    *out_w = W; *out_h = H; *out_ruler_y = yruler;
    *out_bin_hz = df; *out_row_sec = (float)NSTEP / (float)FT8_FS;
    *out_first_bin = b0; *out_first_sample = s0;
    return 0;
}

/* The native path: render, then write the PNG. Unchanged behaviour. */
int write_spectrogram_png(const char *path, const int16_t *samples, int nsamples,
                          const specMark *marks, int nmarks) {
    unsigned char *px = NULL;
    int W, H, ruler_y, b0, s0;
    float bin_hz, row_sec;
    if (spectrogram_render(samples, nsamples, marks, nmarks, &px, &W, &H,
                           &ruler_y, &bin_hz, &row_sec, &b0, &s0) != 0) return -1;
    unsigned char pal[PALETTE_SIZE][RGB];
    build_palette(pal);
    int rc = write_png8(path, px, W, H, (const unsigned char (*)[RGB])pal);
    free(px);
    return rc;
}
