/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
#include <string.h>
#include "../ft8_constants.h"
/* From a message to its 79 tones; port of WSJT-X genft8. */
extern void pack77_w(char *msg, int *i3, int *n3, char *c77, void *ctx);
extern void unpack77_w(char *c77, int nrx, char *msg, int *success, void *ctx);
extern void encode174_91(signed char *message77, signed char *codeword, void *ctx);

void get_ft8_tones_from_77bits(signed char *msgbits, int *itone, void *ctx) {
    signed char codeword[LDPC_N];
    encode174_91(msgbits, codeword, ctx);
    const int icos7[NCOSTAS]=COSTAS_ARRAY, graymap[NTONES]=GRAY_MAP;
    /* three Costas arrays at symbol offsets 0, ICOS2, ICOS3 within the NSYMBOLS symbols */
    for (int i=0;i<NCOSTAS;i++){ itone[i]=icos7[i]; itone[ICOS2+i]=icos7[i]; itone[ICOS3+i]=icos7[i]; }
    int k=NCOSTAS;
    for (int j=1;j<=NDATA;j++){ int i=NBITSYM*j-2; k++; if(j==NDATA/2+1) k+=NCOSTAS;
        int indx=codeword[i-1]*4 + codeword[i]*2 + codeword[i+1]; itone[k-1]=graymap[indx]; }
}
void genft8(char *msg, int *i3, int *n3, char *msgsent, signed char *msgbits, int *itone,
             void *ctx, size_t msglen, size_t mslen) {
    (void)msglen; (void)mslen;
    char c77[MSGBITS]; for (int i=0;i<MSGBITS;i++) c77[i]=' ';
    *i3=-1; *n3=-1;
    pack77_w(msg,i3,n3,c77,ctx);
    int success; unpack77_w(c77,0,msgsent,&success,ctx);
    int readok=1;
    for (int i=0;i<MSGBITS;i++){ char ch=c77[i]; if(ch=='0'||ch=='1') msgbits[i]=(ch=='1')?1:0; else { readok=0; break; } }
    if (!readok || !success){
        for (int i=0;i<MSGBITS;i++) msgbits[i]=0;
        for (int i=0;i<NSYMBOLS;i++) itone[i]=0;
        memcpy(msgsent,TEXT_BAD_MESSAGE,MSGLEN);
        return;
    }
    get_ft8_tones_from_77bits(msgbits, itone, ctx);
}
