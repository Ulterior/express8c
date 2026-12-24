/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* Add the 14-bit CRC, then the LDPC parity; port of WSJT-X encode174_91. */
#include <stdint.h>
#include "../ft8_constants.h"
extern void get_crc14(int8_t *mc, int *len, int *ncrc);   /* boost-free CRC-14 (poly 0x2757) */
extern void *ctx_enc_gen(void *);
void encode174_91(signed char *message77, signed char *codeword, void *ctx) {
    const signed char *gen = (const signed char *)ctx_enc_gen(ctx);
    char tmp[LDPC_K+1];                                     /* tmp[1..K] */
    for (int i=1;i<=MSGBITS;i++) tmp[i] = message77[i-1] ? '1' : '0';
    for (int i=1;i<=CRC_MSG_PAD;i++) tmp[MSGBITS+i]='0';
    /* CRC over the 96-bit message = tmp[1..MSGBITS+3] then zero bits. This is
     * identical to the old crc14(bytes,12); get_crc14 is bit-for-bit equal to
     * boost's crc14 (verified 200k inputs), so we drop the boost dependency. */
    int8_t mc[CRC_INPUT_BITS]; for (int i=0;i<CRC_INPUT_BITS;i++) mc[i]=0;
    for (int i=1;i<=MSGBITS+CRC_MSG_PAD;i++) mc[i-1] = (tmp[i]=='1') ? 1 : 0;
    int len96=CRC_INPUT_BITS, ncrc; get_crc14(mc,&len96,&ncrc); short ncrc14 = (short)ncrc;
    for (int bit=0;bit<CRCBITS;bit++){ int sh=CRCBITS-1-bit; tmp[MSGBITS+1+bit] = ((ncrc14>>sh)&1) ? '1':'0'; }
    signed char message[LDPC_K];
    for (int i=1;i<=LDPC_K;i++) message[i-1] = (tmp[i]=='1') ? 1:0;
    for (int i=1;i<=LDPC_M;i++){ int nsum=0;
        for (int j=1;j<=LDPC_K;j++) nsum += message[j-1]*gen[(i-1)+(j-1)*LDPC_M];
        codeword[LDPC_K+i-1] = (signed char)(nsum%2);
    }
    for (int i=0;i<LDPC_K;i++) codeword[i]=message[i];
}
