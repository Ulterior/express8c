/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* json_line.c -- a decoded message as members of a JSON object. */
#include "json_line.h"

void json_string(FILE *f, const char *text) {
    putc('"', f);
    for (const unsigned char *c = (const unsigned char *)text; *c; c++) {
        if (*c == '"' || *c == '\\') fprintf(f, "\\%c", *c);
        else if (*c < ' ') fprintf(f, "\\u%04x", *c);
        else putc(*c, f);
    }
    putc('"', f);
}

static void json_caller(FILE *f, const char *message, const cty *table) {
    char callsign[CTY_CALL_LEN]; cty_info c;
    if (!message_sender(message, callsign, sizeof callsign)) return;
    fputs(JSON_CALLER_ROW, f);
    json_string(f, callsign);
    if (cty_find(table, callsign, &c)) {
        fputs(", \"country\": ", f);
        json_string(f, c.country);
        fprintf(f, JSON_COUNTRY_ROW, c.prefix, c.continent, c.cq_zone, c.itu_zone, c.latitude, c.longitude, c.utc_offset, c.wae_only ? "true" : "false");
    }
    putc('}', f);
}

void json_message(FILE *f, const decodeResult *r, const cty *table) {
    fputs("\"message\": ", f);
    json_string(f, r->decoded);
    fprintf(f, JSON_ROW, r->snr, r->dr, r->freq, r->sync, r->qual, r->extra_deep ? "true" : "false", r->expected ? "true" : "false");
    if (table) json_caller(f, r->decoded, table);
}
