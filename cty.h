/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* cty.h -- country, zones and position of a callsign, from the file cty.dat (https://www.country-files.com). */
#ifndef EXPRESS8C_CTY_H
#define EXPRESS8C_CTY_H
#include <stdbool.h>

typedef struct cty cty;
typedef struct {
    const char *country, *prefix;      /* as in cty.dat */
    char continent[3];                 /* AF, AN, AS, EU, NA, OC, SA */
    int cq_zone, itu_zone;
    double latitude, longitude;        /* degrees north and east */
    double utc_offset;                 /* hours ahead of UTC */
    bool wae_only;                     /* a country of its own only for the DARC WAE awards, not for DXCC */
} cty_info;

/* path: the file; NULL: the one that comes with the program. NULL if it cannot be read */
cty *cty_load(const char *path);
void cty_free(cty *table);
/* false if the callsign is in no country, or in none that the file knows */
bool cty_find(const cty *table, const char *callsign, cty_info *info);
/* The station that sends a message: the second callsign, or the first after CQ. false if there is none, or it is unknown */
bool message_sender(const char *message, char *callsign, int size);
/* The country of that station; empty if it is unknown */
const char *sender_country(const cty *table, const char *message);
#endif
