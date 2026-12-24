/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
#include <stdint.h>
#include "../ft8_constants.h"
/* 14-bit CRC over the len bits of mc; port of WSJT-X get_crc14.
 * The generator polynomial has CRC_POLYLEN coefficients. */
#define CRCREG  (CRCBITS+2)     /* 16: 1-based shift register [1..CRC_POLYLEN] */
void get_crc14(int8_t *mc, int *lenp, int *ncrc) {
    int len = *lenp;
    static const int8_t pv[CRC_POLYLEN] = CRC_POLY;
    int8_t p[CRCREG], r[CRCREG];               /* 1-based [1..CRC_POLYLEN] */
    for (int i = 1; i <= CRC_POLYLEN; i++) p[i] = pv[i-1];
    for (int i = 1; i <= CRC_POLYLEN; i++) r[i] = mc[i-1];   /* r = mc(1:CRC_POLYLEN) */
    for (int i = 0; i <= len - CRC_POLYLEN; i++) {
        r[CRC_POLYLEN] = mc[i + CRC_POLYLEN - 1];               /* r(15) = mc(i+15) */
        int8_t r1 = r[1];
        for (int k = 1; k <= CRC_POLYLEN; k++) {            /* r = mod(r + r(1)*p, 2) */
            int v = r[k] + r1 * p[k];
            r[k] = (int8_t)(((v % 2) + 2) % 2);
        }
        int8_t t = r[1];                                /* rotate by one */
        for (int k = 1; k <= CRCBITS; k++) r[k] = r[k+1];
        r[CRC_POLYLEN] = t;
    }
    int v = 0;                                          /* r(1) is MSB */
    for (int i = 1; i <= CRCBITS; i++) v = (v << 1) | r[i];
    *ncrc = v;
}
