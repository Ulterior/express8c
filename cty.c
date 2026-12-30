/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* cty.c -- country, zones and position of a callsign, from the file cty.dat.
 *
 * The search is that of WSJT-X and of https://github.com/Ulterior/Callsign-lookup: a callsign that the file lists
 * by itself, or else the longest prefix that fits. */
#include "cty.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ft8_constants.h"
#include "program_path.h"

/* a prefix or, with = in front, a callsign; the marks behind it change some values of its country:
 * (CQ zone) [ITU zone] <latitude/longitude> {continent} ~UTC offset~ */
typedef struct { const char *text; int length, country, order; } entry;
struct cty { char *file; cty_info *countries; entry *entries; int ncountries, nentries; };

static int compare(const void *x, const void *y) {
    const entry *a = x, *b = y;
    int d = memcmp(a->text, b->text, (size_t)(a->length < b->length ? a->length : b->length));
    if (!d) d = a->length - b->length;
    return d ? d : a->order - b->order;
}

/* the text up to the next c, without spaces around it; *at goes on behind it */
static char *field(char **at, char c) {
    char *start = *at, *end = strchr(start, c);
    if (!end) return NULL;
    *at = end + 1;
    while (start < end && strchr(CTY_SPACE, *start)) start++;
    while (end > start && strchr(CTY_SPACE, end[-1])) end--;
    *end = '\0';
    return start;
}

static char *read_file(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    char *text = NULL; long size = fseek(f, 0, SEEK_END) ? -1 : ftell(f);
    if (size > 0 && !fseek(f, 0, SEEK_SET) && (text = malloc((size_t)size + 1))) text[fread(text, 1, (size_t)size, f)] = '\0';
    fclose(f);
    return text;
}

/* one country: 8 fields that end with a colon, then its prefixes and callsigns */
static bool read_country(cty *T, char *text) {
    char *value[CTY_FIELDS];
    for (int i = 0; i < CTY_FIELDS; i++) if (!(value[i] = field(&text, ':'))) return false;
    cty_info *c = &T->countries[T->ncountries];
    const char *prefix = value[7];
    *c = (cty_info){.country = value[0], .cq_zone = atoi(value[1]), .itu_zone = atoi(value[2]), .latitude = atof(value[4]),
                    .longitude = 0.0 - atof(value[5]), .utc_offset = 0.0 - atof(value[6]), .wae_only = *prefix == '*'};
    c->prefix = prefix + c->wae_only;
    snprintf(c->continent, sizeof c->continent, "%s", value[3]);
    for (char *e; (e = field(&text, ',')); ) {
        T->entries[T->nentries] = (entry){e, (int)strcspn(e, CTY_MARKS), T->ncountries, T->nentries};
        T->nentries++;
    }
    T->ncountries++;
    return true;
}

static cty *load(const char *path) {
    char *text = read_file(path);
    if (!text) return NULL;
    int countries = 1, entries = 1;
    for (const char *c = text; *c; c++) { countries += *c == ';'; entries += *c == ',' || *c == ';'; }
    cty *T = calloc(1, sizeof *T);
    if (T) { T->file = text; T->countries = calloc((size_t)countries, sizeof *T->countries); T->entries = calloc((size_t)entries, sizeof *T->entries); }
    if (!T || !T->countries || !T->entries) { if (T) cty_free(T); else free(text); return NULL; }
    for (char *end; (end = strchr(text, ';')); text = end + 1) {
        *end = ',';                                            /* so that the last prefix ends like the others */
        char after = end[1]; end[1] = '\0';
        const bool ok = read_country(T, text);
        end[1] = after;
        if (!ok) break;
    }
    if (!T->nentries) { cty_free(T); return NULL; }
    qsort(T->entries, (size_t)T->nentries, sizeof *T->entries, compare);
    return T;
}

cty *cty_load(const char *path) {
    if (path) return load(path);
    static const char *const place[] = {CTY_FILE, CTY_SOURCE};
    cty *T = NULL;
    for (size_t i = 0; !T && i < sizeof place/sizeof *place; i++) {
        char beside[PATH_LEN];
        if (path_beside_program(place[i], beside)) T = load(beside);
    }
    return T;
}

void cty_free(cty *T) {
    if (!T) return;
    free(T->file); free(T->countries); free(T->entries); free(T);
}

/* the entry with this text, the last one if there are several */
static const entry *find(const cty *T, const char *text, int length) {
    const entry wanted = {text, length, 0, T->nentries};
    int low = 0, high = T->nentries;                           /* the first entry after the wanted ones is in low ... high */
    while (low < high) { int middle = (low + high)/2; if (compare(&T->entries[middle], &wanted) < 0) low = middle + 1; else high = middle; }
    const entry *e = low ? &T->entries[low-1] : NULL;
    return e && e->length == length && !memcmp(e->text, text, (size_t)length) ? e : NULL;
}

static bool ends_with(const char *text, const char *end) {
    size_t n = strlen(text), m = strlen(end);
    return n >= m && !strcmp(text + n - m, end);
}

/* after a slash: does it say nothing about the country? */
static bool is_no_prefix(const char *text) {
    static const char *const known[] = CTY_NO_PREFIX;
    if (text[0] && !text[1] && strchr(CTY_NO_PREFIX_LETTERS, text[0])) return true;
    if (!strncmp(text, "QRP", 3) && !text[3 + strspn(text + 3, "P")]) return true;
    for (size_t i = 0; i < sizeof known/sizeof *known; i++) if (!strcmp(text, known[i])) return true;
    return false;
}

/* the part of a callsign that tells the country: LY1H/P -> LY1H, KH6/LY1H -> KH6. other: the rest of it, for the case that the first
 * one is no prefix after all: W1MA/1MA -> 1MA, other W1MA. Empty if it says nothing about the country. */
static void country_part(const char *callsign, char *part, char *other) {
    snprintf(part, CTY_CALL_LEN, "%s", callsign);
    other[0] = '\0';
    char *slash = strchr(part, '/');
    if (!slash) return;
    *slash = '\0';
    if (is_no_prefix(slash + 1)) return;
    snprintf(other, CTY_CALL_LEN, "%s", slash + 1);
    if (strlen(other) < strlen(part)) { char right[CTY_CALL_LEN]; strcpy(right, other); strcpy(other, part); strcpy(part, right); }
}

/* the number behind a mark, if the entry has it */
static bool marked(const entry *e, char mark, double *number) {
    const char *at = strchr(e->text + e->length, mark);
    if (at) *number = atof(at + 1);
    return at != NULL;
}

static bool give(const cty *T, const entry *e, cty_info *info) {
    double v; const char *at;
    *info = T->countries[e->country];
    if (marked(e, '(', &v)) info->cq_zone = (int)v;
    if (marked(e, '[', &v)) info->itu_zone = (int)v;
    if (marked(e, '<', &v)) info->latitude = v;
    if (marked(e, '/', &v)) info->longitude = 0.0 - v;
    if (marked(e, '~', &v)) info->utc_offset = 0.0 - v;
    if ((at = strchr(e->text + e->length, '{'))) snprintf(info->continent, sizeof info->continent, "%.2s", at + 1);
    return true;
}

static bool find_prefix(const cty *T, const char *part, cty_info *info) {
    const entry *e; int length = (int)strlen(part);
    /* KG4 and two letters is Guantanamo Bay; other KG4 callsigns are in the USA */
    if (!strncmp(part, "KG4", 3) && length != 3 && length != 5 && (e = find(T, "K", 1))) return give(T, e, info);
    for (; length > 0; length--) if ((e = find(T, part, length))) return give(T, e, info);
    return false;
}

bool cty_find(const cty *T, const char *callsign, cty_info *info) {
    char listed[CTY_CALL_LEN+1], part[CTY_CALL_LEN], other[CTY_CALL_LEN];
    const entry *e;
    if (!*callsign || strlen(callsign) >= CTY_CALL_LEN || ends_with(callsign, "/MM") || ends_with(callsign, "/AM")) return false;       /* on the sea or in the air */
    snprintf(listed, sizeof listed, "=%s", callsign);
    if ((e = find(T, listed, (int)strlen(listed)))) return give(T, e, info);
    country_part(callsign, part, other);
    return find_prefix(T, part, info) || find_prefix(T, other, info);
}

static bool is_callsign(const char *word) {
    size_t n = strlen(word);
    return n >= 3 && n < CTY_CALL_LEN && strspn(word, CTY_DIGITS CTY_LETTERS "/") == n && strpbrk(word, CTY_DIGITS) && strpbrk(word, CTY_LETTERS);
}

bool message_sender(const char *message, char *callsign, int size) {
    char text[MSG_LENGTH+1], *word[CTY_WORDS] = {"", "", "", "", "", ""}; int n = 0;
    snprintf(text, sizeof text, "%s", message);
    char *to = text; for (const char *c = text; *c; c++) if (*c != '<' && *c != '>') *to++ = *c;
    *to = '\0';
    for (char *c = text; n < CTY_WORDS; ) {
        c += strspn(c, " ");
        if (!*c) break;
        word[n++] = c; c += strcspn(c, " ");
        if (*c) *c++ = '\0';
    }
    const char *sender = "";
    char **w = word;
    if (!strcmp(w[1], "RR73;")) sender = w[3];                 /* K1ABC RR73; W9XYZ <KH1/KH7Z> -08: one station answers two */
    else {
        if (!strcmp(w[0], "TU;")) w++;
        if (!strcmp(w[0], "CQ")) sender = !strcmp(w[1], "...") || is_callsign(w[1]) ? w[1] : w[2];
        else if (!strcmp(w[0], "DE") || !strcmp(w[0], "QRZ") || !strcmp(w[0], "...") || is_callsign(w[0])) sender = w[1];
    }
    if (!is_callsign(sender)) return false;
    snprintf(callsign, (size_t)size, "%s", sender);
    return true;
}

const char *sender_country(const cty *table, const char *message) {
    char callsign[CTY_CALL_LEN]; cty_info info;
    return message_sender(message, callsign, sizeof callsign) && cty_find(table, callsign, &info) ? info.country : "";
}
