/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
#include <string.h>
#include "../ft8_constants.h"
/* Set up the a-priori symbols for AP decoding; port of WSJT-X ft8apset. */
extern void pack77_w(char *msg, int *i3, int *n3, char *c77, void *ctx);
extern void unpack77_w(char *c77, int nrx, char *msg, int *success, void *ctx);
extern void save_hash_call_w(char *c13, int *n10, int *n12, int *n22, void *ctx);
extern void stdcall(char *callsign, int *std, size_t len);

static int len_trim(const char *s, int n){ int i=n; while(i>0 && s[i-1]==' ') i--; return i; }
/* copy trimmed src into dst (no pad); returns length copied */
static int put_trim(char *dst, const char *src, int n){ int L=len_trim(src,n); for(int i=0;i<L;i++) dst[i]=src[i]; return L; }

void ft8apset(char *mycall12, char *hiscall12, int *ncontestp, int *apsym, int *aph10,
               void *ctx, size_t mlen, size_t hlen) {
    (void)mlen; (void)hlen;
    int ncontest = *ncontestp;
    for (int i=0;i<NDATA;i++) apsym[i]=0; apsym[0]=AP_UNKNOWN; apsym[AP_CALL_BITS]=AP_UNKNOWN;
    for (int i=0;i<HASH10_BITS;i++) aph10[i]=0; aph10[0]=AP_UNKNOWN;
    if (len_trim(mycall12,CALLLEN) < MIN_CALL_LEN) return;

    int nohiscall = 0;
    char hiscall[CALLLEN];
    for (int i=0;i<CALLLEN;i++) hiscall[i]=hiscall12[i];               /* hiscall = hiscall12 */
    if (len_trim(hiscall,CALLLEN) < MIN_CALL_LEN) {
        memcpy(hiscall,AP_DUMMY_CALL,STR_LEN(AP_DUMMY_CALL)); for(int i=STR_LEN(AP_DUMMY_CALL);i<CALLLEN;i++) hiscall[i]=' ';
        nohiscall = 1;
    } else {
        char hc13[CALL13LEN];
        for (int i=0;i<CALLLEN;i++) hc13[i]=hiscall[i]; hc13[CALLLEN]=' ';   /* hc13 = hiscall (CALL13LEN-wide) */
        int n10,n12,n22; save_hash_call_w(hc13,&n10,&n12,&n22,ctx);
        int val = n10 & (HASH10_SIZE-1);
        for (int i=1;i<=HASH10_BITS;i++) aph10[i-1] = (val >> (HASH10_BITS-i)) & 1;  /* highest bit first */
        for (int i=0;i<HASH10_BITS;i++) aph10[i] = 2*aph10[i]-1;
    }
    /* msg = trim(mycall12)//' '//trim(hiscall)//' RRR'  (MSGLEN-wide, blank padded) */
    char msg[MSGLEN]; for (int i=0;i<MSGLEN;i++) msg[i]=' ';
    int std; stdcall(mycall12,&std,CALLLEN);
    int p=0;
    if (std) {
        p += put_trim(msg+p, mycall12, CALLLEN); msg[p++]=' ';
        p += put_trim(msg+p, hiscall, CALLLEN); msg[p++]=' '; msg[p++]='R'; msg[p++]='R'; msg[p++]='R';
    } else {                                                       /* '<'//call//'> '//his//' RRR' */
        msg[p++]='<'; p += put_trim(msg+p, mycall12, CALLLEN); msg[p++]='>'; msg[p++]=' ';
        p += put_trim(msg+p, hiscall, CALLLEN); msg[p++]=' '; msg[p++]='R'; msg[p++]='R'; msg[p++]='R';
    }
    int i3=0, n3=0; char c77[MSGBITS];
    pack77_w(msg,&i3,&n3,c77,ctx);
    char msgchk[MSGLEN]; int success; unpack77_w(c77,1,msgchk,&success,ctx);
    if (ncontest==CONTEST_HOUND && (i3!=I3_STANDARD || !success)) return;
    if (ncontest<=CONTEST_WW_DIGI && (i3!=I3_STANDARD || memcmp(msg,msgchk,MSGLEN)!=0 || !success)) return;
    for (int i=1;i<=NDATA;i++) apsym[i-1] = (c77[i-1]=='1') ? 1 : 0; /* read '(58i1)' */
    for (int i=0;i<NDATA;i++) apsym[i] = 2*apsym[i]-1;
    if (nohiscall) { apsym[AP_CALL_BITS]=AP_UNKNOWN; aph10[0]=AP_UNKNOWN; }
}
