/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* packjt77.c -- pack and unpack messages, and hash callsigns; port of WSJT-X
 * packjt77. The other files call the *_w functions at the end. The callsign tables
 * are in the decode context (ctx_* functions). */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "../ft8_constants.h"

extern void chkcall(char *w, char *bc, int *cok, size_t, size_t);

/* ---- context accessors (mutable state) ---- */
extern void *ctx_pj_calls10(void*),*ctx_pj_calls12(void*),*ctx_pj_calls22(void*),*ctx_pj_ihash22(void*),
            *ctx_pj_nzhash(void*),*ctx_pj_recent_calls(void*),*ctx_pj_dxbase(void*),*ctx_pj_n28a(void*),*ctx_pj_n28b(void*);
extern void *ctx_pjt_mycall13(void*),*ctx_pjt_dxcall13(void*);
extern void *ctx_up_mycall13_0(void*),*ctx_up_dxcall13_0(void*),*ctx_up_mycall13_set(void*),*ctx_up_dxcall13_set(void*),
            *ctx_up_hashmy10(void*),*ctx_up_hashmy12(void*),*ctx_up_hashmy22(void*),
            *ctx_up_hashdx10(void*),*ctx_up_hashdx12(void*),*ctx_up_hashdx22(void*);

static const char *HC=HASH_CHARS;
static const char *A1=CALL_CHARS_1;
static const char *A2=CALL_CHARS_2;
static const char *A3=CALL_CHARS_3;
static const char *A4=CALL_CHARS_4;
static const char *PT=FREE_TEXT_CHARS;
static const char CSEC[FD_SECTIONS][AREA_LEN+1]=FD_SECTIONS_NAMES;
static const char CMULT[RTTY_STATES][AREA_LEN+1]=RTTY_STATES_NAMES;

/* ---- string helpers (fixed width, padded with spaces) ---- */
static int idx(const char*a,char ch){const char*p=strchr(a,ch);return p?(int)(p-a):-1;}
static int lentrim(const char*s,int n){int i=n;while(i>0&&s[i-1]==' ')i--;return i;}
static int fidx(const char*hay,int hn,const char*ndl,int ln){for(int i=0;i+ln<=hn;i++){int m=1;for(int j=0;j<ln;j++)if(hay[i+j]!=ndl[j]){m=0;break;}if(m)return i+1;}return 0;}
static void blank(char*s,int n){for(int i=0;i<n;i++)s[i]=' ';}
static void adjustl(char*s,int n){int i=0;while(i<n&&s[i]==' ')i++;if(i==0||i>=n)return;int k=0;for(;i<n;i++)s[k++]=s[i];while(k<n)s[k++]=' ';}
static void adjustr(char*s,int n){int L=lentrim(s,n);if(L==0||L>=n)return;for(int i=L-1;i>=0;i--)s[n-L+i]=s[i];for(int i=0;i<n-L;i++)s[i]=' ';}
/* parse leading integer from blank-padded word; returns 1 on success */
static int rdint(const char*w,int n,int*out){int i=0;while(i<n&&w[i]==' ')i++;int sg=1;if(i<n&&(w[i]=='+'||w[i]=='-')){if(w[i]=='-')sg=-1;i++;}int got=0;long v=0;while(i<n&&w[i]>='0'&&w[i]<='9'){v=v*DIGIT_BASE+(w[i]-'0');i++;got=1;}if(!got)return 0;*out=(int)(sg*v);return 1;}
/* a serial number as 4 digits */
static void digits4(char*s,int v){for(int i=RTTY_SERIAL_LEN-1;i>=0;i--){s[i]='0'+v%DIGIT_BASE;v/=DIGIT_BASE;}}
/* write value as nbits binary MSB-first into c77[*pos..], advance pos */
static void wb(char*c77,int*pos,int nbits,uint64_t val){for(int b=nbits-1;b>=0;b--)c77[(*pos)++]=((val>>b)&1)?'1':'0';}
static uint64_t rb(const char*c77,int*pos,int nbits){uint64_t v=0;for(int b=0;b<nbits;b++)v=(v<<1)|(c77[(*pos)++]=='1'?1:0);return v;}

/* ---- hashing ---- */
static int ihashcall(const char*c0,int m){uint64_t n8=0;for(int i=0;i<CALL11LEN;i++){int j=idx(HC,c0[i]);n8=(uint64_t)HASH_BASE*n8+(uint64_t)(int64_t)j;}return (int)((HASH_MULTIPLIER*n8)>>(HASH_PRODUCT_BITS-m));}
static void hash10(void*ctx,int n10,char*c13){char*calls10=ctx_pj_calls10(ctx);blank(c13,CALL13LEN);memcpy(c13,UNKNOWN_CALL,STR_LEN(UNKNOWN_CALL));
  if(n10<0||n10>HASH10_SIZE-1)return;char*e=&calls10[n10*CALL13LEN];if(lentrim(e,CALL13LEN)>0){char t[CALL13LEN];int L=lentrim(e,CALL13LEN);blank(c13,CALL13LEN);c13[0]='<';for(int i=0;i<L;i++)c13[1+i]=e[i];c13[1+L]='>';(void)t;}}
static void hash12(void*ctx,int n12,char*c13){char*calls12=ctx_pj_calls12(ctx);blank(c13,CALL13LEN);memcpy(c13,UNKNOWN_CALL,STR_LEN(UNKNOWN_CALL));
  if(n12<0||n12>HASH12_SIZE-1)return;char*e=&calls12[n12*CALL13LEN];if(lentrim(e,CALL13LEN)>0){int L=lentrim(e,CALL13LEN);blank(c13,CALL13LEN);c13[0]='<';for(int i=0;i<L;i++)c13[1+i]=e[i];c13[1+L]='>';}}
static void hash22(void*ctx,int n22,char*c13){int*ihash22=ctx_pj_ihash22(ctx);char*calls22=ctx_pj_calls22(ctx);int nz=*(int*)ctx_pj_nzhash(ctx);
  blank(c13,CALL13LEN);memcpy(c13,UNKNOWN_CALL,STR_LEN(UNKNOWN_CALL));for(int i=1;i<=nz;i++)if(ihash22[i-1]==n22){char*e=&calls22[(i-1)*CALL13LEN];int L=lentrim(e,CALL13LEN);blank(c13,CALL13LEN);c13[0]='<';for(int k=0;k<L;k++)c13[1+k]=e[k];c13[1+L]='>';return;}}
/* Set while a decoder thread only checks whether a message is valid: the callsign
 * tables are then read but never written, so threads need no lock and cannot
 * influence each other. The decoder unpacks accepted messages once more, in
 * candidate order, and that pass updates the tables. */
static _Thread_local int check_only=0;
static void save_hash_call(void*ctx,const char*c13in,int*n10,int*n12,int*n22){
  char cw[CALL13LEN];memcpy(cw,c13in,CALL13LEN);
  if(cw[0]==' '||!strncmp(cw,UNKNOWN_CALL,STR_LEN(UNKNOWN_CALL)))return;
  if(cw[0]=='<'){for(int i=0;i<CALL13LEN-1;i++)cw[i]=cw[i+1];cw[CALL13LEN-1]=' ';}
  int gi=fidx(cw,CALL13LEN,">",1);if(gi>0){for(int i=gi-1;i<CALL13LEN;i++)cw[i]=' ';}
  if(lentrim(cw,CALL13LEN)<MIN_CALL_LEN||check_only)return;
  char*calls10=ctx_pj_calls10(ctx),*calls12=ctx_pj_calls12(ctx),*calls22=ctx_pj_calls22(ctx),*mycall13=ctx_pjt_mycall13(ctx);
  int*ihash22=ctx_pj_ihash22(ctx),*nzp=ctx_pj_nzhash(ctx);
  int a=ihashcall(cw,HASH10_BITS);*n10=a; if(a>=0&&a<=HASH10_SIZE-1&&memcmp(cw,mycall13,CALL13LEN)!=0)memcpy(&calls10[a*CALL13LEN],cw,CALL13LEN);
  int b=ihashcall(cw,HASH12_BITS);*n12=b; if(b>=0&&b<=HASH12_SIZE-1&&memcmp(cw,mycall13,CALL13LEN)!=0)memcpy(&calls12[b*CALL13LEN],cw,CALL13LEN);
  int c=ihashcall(cw,HASH22_BITS);*n22=c;
  for(int i=0;i<MAXHASH;i++)if(ihash22[i]==c){for(int k=0;k<MAXHASH;k++)if(ihash22[k]==c)memcpy(&calls22[k*CALL13LEN],cw,CALL13LEN);return;}
  for(int i=MAXHASH;i>=2;i--){ihash22[i-1]=ihash22[i-2];memcpy(&calls22[(i-1)*CALL13LEN],&calls22[(i-2)*CALL13LEN],CALL13LEN);}
  ihash22[0]=c;memcpy(&calls22[0],cw,CALL13LEN); if(*nzp<MAXHASH)(*nzp)++;
}
static void add_call_to_recent(void*ctx,const char*callsign){
  if(check_only)return;
  char*rc=ctx_pj_recent_calls(ctx);int ladd=1;
  for(int i=1;i<=MAXRECENT-1;i++)if(memcmp(&rc[(i-1)*CALL13LEN],callsign,CALL13LEN)==0)ladd=0;
  if(ladd){for(int i=MAXRECENT;i>=2;i--)memcpy(&rc[(i-1)*CALL13LEN],&rc[(i-2)*CALL13LEN],CALL13LEN);memcpy(&rc[0],callsign,CALL13LEN);}
  int a,b,c;save_hash_call(ctx,callsign,&a,&b,&c);
}

/* ---- grids ---- */
static int to_grid4(int n,char*g){
  int j1=n/(GRID_LETTER_1);if(j1<0||j1>GRID_FIELDS-1)return 0;
  n-=j1*GRID_LETTER_1;int j2=n/GRID_DIGITS_2;if(j2<0||j2>GRID_FIELDS-1)return 0;
  n-=j2*GRID_DIGITS_2;int j3=n/DIGIT_BASE;if(j3<0||j3>DIGIT_BASE-1)return 0;int j4=n-j3*DIGIT_BASE;if(j4<0||j4>DIGIT_BASE-1)return 0;g[0]=j1+'A';g[1]=j2+'A';g[2]=j3+'0';g[3]=j4+'0';
  return 1;
}
static int to_grid6(int n,char*g){
  int j1=n/(GRID_LETTER_1*SUBSQUARES_2);if(j1<0||j1>GRID_FIELDS-1)return 0;
  n-=j1*GRID_LETTER_1*SUBSQUARES_2;int j2=n/(GRID_DIGITS_2*SUBSQUARES_2);if(j2<0||j2>GRID_FIELDS-1)return 0;
  n-=j2*GRID_DIGITS_2*SUBSQUARES_2;int j3=n/(DIGIT_BASE*SUBSQUARES_2);if(j3<0||j3>DIGIT_BASE-1)return 0;
  n-=j3*DIGIT_BASE*SUBSQUARES_2;int j4=n/(SUBSQUARES_2);if(j4<0||j4>DIGIT_BASE-1)return 0;
  n-=j4*SUBSQUARES_2;int j5=n/GRID_SUBSQUARES;if(j5<0||j5>GRID_SUBSQUARES-1)return 0;int j6=n-j5*GRID_SUBSQUARES;if(j6<0||j6>GRID_SUBSQUARES-1)return 0;g[0]=j1+'A';g[1]=j2+'A';g[2]=j3+'0';g[3]=j4+'0';g[4]=j5+'A';g[5]=j6+'A';
  return 1;
}
static int to_grid(int n,char*g){
  int j1=n/(GRID_LETTER_1*SUBSQ_OPT_2);if(j1<0||j1>GRID_FIELDS-1)return 0;
  n-=j1*GRID_LETTER_1*SUBSQ_OPT_2;int j2=n/(GRID_DIGITS_2*SUBSQ_OPT_2);if(j2<0||j2>GRID_FIELDS-1)return 0;
  n-=j2*GRID_DIGITS_2*SUBSQ_OPT_2;int j3=n/(DIGIT_BASE*SUBSQ_OPT_2);if(j3<0||j3>DIGIT_BASE-1)return 0;
  n-=j3*DIGIT_BASE*SUBSQ_OPT_2;int j4=n/(SUBSQ_OPT_2);if(j4<0||j4>DIGIT_BASE-1)return 0;
  n-=j4*SUBSQ_OPT_2;int j5=n/GRID_SUBSQ_OPT;if(j5<0||j5>GRID_SUBSQ_OPT-1)return 0;int j6=n-j5*GRID_SUBSQ_OPT;if(j6<0||j6>GRID_SUBSQ_OPT-1)return 0;
  blank(g,GRID6LEN);g[0]=j1+'A';g[1]=j2+'A';g[2]=j3+'0';g[3]=j4+'0';if(j5!=GRID_SUBSQ_OPT-1||j6!=GRID_SUBSQ_OPT-1){g[4]=j5+'A';g[5]=j6+'A';}
  return 1;
}

/* ---- text codec ---- */
static void packtext77(void*ctx,const char*c13,char*c71){(void)ctx;char w[FREE_TEXT_LEN];int L=lentrim(c13,FREE_TEXT_LEN);blank(w,FREE_TEXT_LEN);for(int i=0;i<L;i++)w[FREE_TEXT_LEN-L+i]=c13[i];
  unsigned char qa[FREE_TEXT_BYTES]={0};for(int i=0;i<FREE_TEXT_LEN;i++){int j=idx(PT,w[i]);if(j<0)j=0;int carry=j;for(int k=FREE_TEXT_BYTES-1;k>=0;k--){int t=qa[k]*FREE_TEXT_BASE+carry;qa[k]=t&BYTE_MASK;carry=t>>BYTE_BITS;}}
  int bit=0;for(int b=FREE_TEXT_FIRST_BITS-1;b>=0;b--)c71[bit++]=((qa[0]>>b)&1)?'1':'0';for(int k=1;k<FREE_TEXT_BYTES;k++)for(int b=BYTE_BITS-1;b>=0;b--)c71[bit++]=((qa[k]>>b)&1)?'1':'0';}
static void unpacktext77(const char*c71,char*c13){unsigned char q[FREE_TEXT_BYTES];int bit=0,v=0;for(int b=0;b<FREE_TEXT_FIRST_BITS;b++)v=(v<<1)|(c71[bit++]=='1');q[0]=v;for(int k=1;k<FREE_TEXT_BYTES;k++){v=0;for(int b=0;b<BYTE_BITS;b++)v=(v<<1)|(c71[bit++]=='1');q[k]=v;}for(int i=FREE_TEXT_LEN;i>=1;i--){int ir=0;for(int j=0;j<FREE_TEXT_BYTES;j++){int t=BYTE_VALUES*ir+q[j];q[j]=t/FREE_TEXT_BASE;ir=t%FREE_TEXT_BASE;}c13[i-1]=PT[ir];}}

/* ---- callsign codec ---- */
static void pack28(void*ctx,const char*c13in,int*n28){
  char c13[CALL13LEN];memcpy(c13,c13in,CALL13LEN);
  int nn=-1;char cs[BASECALL_LEN];blank(cs,BASECALL_LEN);
  if(!strncmp(c13,WORD_DE_SP,STR_LEN(WORD_DE_SP))){nn=TOKEN_DE;goto done;}
  if(!strncmp(c13,WORD_QRZ_SP,STR_LEN(WORD_QRZ_SP))){nn=TOKEN_QRZ;goto done;}
  if(!strncmp(c13,WORD_CQ_SP,STR_LEN(WORD_CQ_SP))){nn=TOKEN_CQ;goto done;}
  if(!strncmp(c13,WORD_CQ_MOD,STR_LEN(WORD_CQ_MOD))){int n=lentrim(c13,CALL13LEN);if(n>STR_LEN(WORD_CQ_MOD)&&n<=STR_LEN(WORD_CQ_MOD)+CQ_ABC_LEN){int nlet=0,nnum=0;for(int i=STR_LEN(WORD_CQ_MOD)+1;i<=n;i++){char c=c13[i-1];if(c>='A'&&c<='Z')nlet++;if(c>='0'&&c<='9')nnum++;}
      if(nnum==CQ_NUM_DIGITS&&nlet==0){int q;if(rdint(&c13[STR_LEN(WORD_CQ_MOD)],n-STR_LEN(WORD_CQ_MOD),&q)){nn=TOKEN_CQ_NUM+q;goto done;}}
      if(nlet>=1&&nlet<=CQ_ABC_LEN&&nnum==0){char c4[CQ_ABC_LEN];blank(c4,CQ_ABC_LEN);int len=n-STR_LEN(WORD_CQ_MOD);for(int i=0;i<len&&i<CQ_ABC_LEN;i++)c4[i]=c13[STR_LEN(WORD_CQ_MOD)+i];adjustr(c4,CQ_ABC_LEN);int m=0;for(int i=0;i<CQ_ABC_LEN;i++){int j=0;char c=c4[i];if(c>='A'&&c<='Z')j=c-'A'+1;m=LETTER_BASE*m+j;}nn=TOKEN_CQ_ABC+m;goto done;}}}
  if(c13[0]=='<'){int a,b,c;save_hash_call(ctx,c13,&a,&b,&c);int i2=fidx(c13,CALL13LEN,">",1);char inner[CALL13LEN];blank(inner,CALL13LEN);for(int i=0;i<i2-2;i++)inner[i]=c13[1+i];int n22=ihashcall(inner,HASH22_BITS);nn=NTOKENS+n22;goto done;}
  {int n=lentrim(c13,CALL13LEN),iarea=1;for(int i=n;i>=2;i--){if(c13[i-1]>='0'&&c13[i-1]<='9'){iarea=i;break;}}
   int npdig=0,nplet=0;for(int i=1;i<=iarea-1;i++){char c=c13[i-1];if(c>='0'&&c<='9')npdig++;if(c>='A'&&c<='Z')nplet++;}
   int nslet=0;for(int i=iarea+1;i<=n;i++){char c=c13[i-1];if(c>='A'&&c<='Z')nslet++;}
   if(iarea<CALL_AREA_MIN||iarea>CALL_AREA_MAX||nplet==0||npdig>=iarea-1||nslet>CALL_SUFFIX_MAX){int a,b,c;save_hash_call(ctx,c13,&a,&b,&c);int n22=ihashcall(c13,HASH22_BITS);nn=NTOKENS+n22;goto done;}
   {int a,b,c;save_hash_call(ctx,c13,&a,&b,&c);}
   if(iarea==CALL_AREA_MIN){cs[0]=' ';for(int i=0;i<BASECALL_LEN-1;i++)cs[i+1]=c13[i];}else for(int i=0;i<BASECALL_LEN;i++)cs[i]=c13[i];
   int i1=idx(A1,cs[0]),i2=idx(A2,cs[1]),i3=idx(A3,cs[2]),i4=idx(A4,cs[3]),i5=idx(A4,cs[4]),i6=idx(A4,cs[5]);
   nn=ALNUM_BASE*DIGIT_BASE*LETTERS_3*i1+DIGIT_BASE*LETTERS_3*i2+LETTERS_3*i3+LETTERS_2*i4+LETTER_BASE*i5+i6; nn=nn+NTOKENS+MAX22;}
done: *n28=nn & ((1<<CALL_BITS)-1);
}
static int unpack28(void*ctx,int n28_0,char*c13){
  int success=1,n28=n28_0;blank(c13,CALL13LEN);
  if(n28<NTOKENS){
    if(n28==TOKEN_DE)memcpy(c13,WORD_DE,STR_LEN(WORD_DE));
    if(n28==TOKEN_QRZ)memcpy(c13,WORD_QRZ,STR_LEN(WORD_QRZ));
    if(n28==TOKEN_CQ)memcpy(c13,WORD_CQ,STR_LEN(WORD_CQ));
    if(n28<=TOKEN_CQ)goto tail;
    if(n28<=TOKEN_CQ_NUM_LAST){int v=n28-TOKEN_CQ_NUM;char b[CQ_NUM_DIGITS];b[0]='0'+(v/(DIGIT_BASE*DIGIT_BASE))%DIGIT_BASE;b[1]='0'+(v/DIGIT_BASE)%DIGIT_BASE;b[2]='0'+v%DIGIT_BASE;memcpy(c13,WORD_CQ_MOD,STR_LEN(WORD_CQ_MOD));memcpy(c13+STR_LEN(WORD_CQ_MOD),b,CQ_NUM_DIGITS);goto tail;}
    if(n28<=TOKEN_CQ_ABC_LAST){int n=n28-TOKEN_CQ_ABC;int i1=n/(LETTERS_3);n-=LETTERS_3*i1;int i2=n/(LETTERS_2);n-=LETTERS_2*i2;int i3=n/LETTER_BASE;int i4=n-LETTER_BASE*i3;
      char t[CALL13LEN];blank(t,CALL13LEN);t[0]=A4[i1];t[1]=A4[i2];t[2]=A4[i3];t[3]=A4[i4];adjustl(t,CALL13LEN);blank(c13,CALL13LEN);memcpy(c13,WORD_CQ_MOD,STR_LEN(WORD_CQ_MOD));for(int i=0;i<CALL13LEN-STR_LEN(WORD_CQ_MOD);i++)c13[STR_LEN(WORD_CQ_MOD)+i]=t[i];goto tail;}
  }
  n28=n28-NTOKENS;
  if(n28<MAX22){hash22(ctx,n28,c13);goto tail;}
  {int n=n28-MAX22;int i1=n/(ALNUM_BASE*DIGIT_BASE*LETTERS_3);n-=ALNUM_BASE*DIGIT_BASE*LETTERS_3*i1;int i2=n/(DIGIT_BASE*LETTERS_3);n-=DIGIT_BASE*LETTERS_3*i2;int i3=n/(LETTERS_3);n-=LETTERS_3*i3;int i4=n/(LETTERS_2);n-=LETTERS_2*i4;int i5=n/LETTER_BASE;int i6=n-LETTER_BASE*i5;
   blank(c13,CALL13LEN);c13[0]=A1[i1];c13[1]=A2[i2];c13[2]=A3[i3];c13[3]=A4[i4];c13[4]=A4[i5];c13[5]=A4[i6];adjustl(c13,CALL13LEN);}
tail:{int i0=fidx(c13,CALL13LEN," ",1);if(i0!=0&&i0<lentrim(c13,CALL13LEN)){blank(c13,CALL13LEN);memcpy(c13,PLACEHOLDER_CALL,STR_LEN(PLACEHOLDER_CALL));success=0;}}
  return success;
}

/* ---- split77 (needs chkcall) ---- */
static void split77(char*msg,int*nwords,int*nw,char*w){ /* msg[MSGLEN], w[MAXWORDS*CALL13LEN] */
  int iz=lentrim(msg,MSGLEN),j=0,k=0,n=0;char c0=' ';for(int i=0;i<MAXWORDS*CALL13LEN;i++)w[i]=' ';
  for(int i=0;i<iz;i++){char c=msg[i];if(c==0)c=' ';if(c==' '&&c0==' ')continue;if(c!=' '&&c0==' '){k++;n=0;}j++;n++;if(c>='a'&&c<='z')c-='a'-'A';msg[j-1]=c;if(n<=CALL13LEN)w[(k-1)*CALL13LEN+(n-1)]=c;c0=c;}
  iz=j;*nwords=k;if(k<=0)return;for(int i=1;i<=k;i++)nw[i-1]=lentrim(&w[(i-1)*CALL13LEN],CALL13LEN);for(int t=j;t<MSGLEN;t++)msg[t]=' ';
  if(k<3)return;char bc[BASECALL_LEN];int ok1;chkcall(&w[2*CALL13LEN],bc,&ok1,CALL13LEN,BASECALL_LEN);
  if(ok1&&!strncmp(&w[0],WORD_CQ_SP,STR_LEN(WORD_CQ_SP))){char nw1[CALL13LEN];blank(nw1,CALL13LEN);memcpy(nw1,WORD_CQ_MOD,STR_LEN(WORD_CQ_MOD));for(int t=0;t<CALL13LEN-STR_LEN(WORD_CQ_MOD);t++)nw1[STR_LEN(WORD_CQ_MOD)+t]=w[1*CALL13LEN+t];
    char tmp[MAXWORDS*CALL13LEN];memcpy(tmp,w,MAXWORDS*CALL13LEN);memcpy(&w[0],nw1,CALL13LEN);for(int i=2;i<=CQ_SHIFT_WORDS;i++)memcpy(&w[(i-1)*CALL13LEN],&tmp[i*CALL13LEN],CALL13LEN);*nwords=k-1;}
}

/* ---- Type packers (return via *i3/*n3; i3<0 means no match) ---- */
#define W(i) (&w[((i)-1)*CALL13LEN])
static int is_grid4(const char*g){return lentrim(g,GRID4LEN)==GRID4LEN&&g[0]>='A'&&g[0]<=GRID_FIELD_LAST&&g[1]>='A'&&g[1]<=GRID_FIELD_LAST&&g[2]>='0'&&g[2]<='9'&&g[3]>='0'&&g[3]<='9';}

static void pack77_01(void*ctx,int nwords,char*w,int*i3,int*n3,char*c77){
  if(nwords!=DXP_WORDS)return; if(lentrim(W(2),CALL13LEN)!=STR_LEN(WORD_RR73_NEXT)||memcmp(W(2),WORD_RR73_NEXT,STR_LEN(WORD_RR73_NEXT)))return;
  if(W(4)[0]!='<'||fidx(W(4),CALL13LEN,">",1)<1)return; int n;if(!rdint(W(5),CALL13LEN,&n))return;
  int n5=(n+DXP_REPORT_OFFSET)/2;if(n5<0)n5=0;if(n5>DXP_REPORT_MAX)n5=DXP_REPORT_MAX;
  char bc[BASECALL_LEN];int ok1,ok2;chkcall(W(1),bc,&ok1,CALL13LEN,BASECALL_LEN);if(!ok1)return;chkcall(W(3),bc,&ok2,CALL13LEN,BASECALL_LEN);if(!ok2)return;
  int*n28a=ctx_pj_n28a(ctx),*n28b=ctx_pj_n28b(ctx);*i3=I3_N3;*n3=N3_DXPEDITION;
  pack28(ctx,W(1),n28a);pack28(ctx,W(3),n28b);int a,b,c;save_hash_call(ctx,W(4),&a,&b,&c);
  int i2=fidx(W(4),CALL13LEN,">",1);char inner[CALL13LEN];blank(inner,CALL13LEN);for(int i=0;i<i2-2;i++)inner[i]=W(4)[1+i];int n10=ihashcall(inner,HASH10_BITS);
  int p=0;wb(c77,&p,CALL_BITS,*n28a);wb(c77,&p,CALL_BITS,*n28b);wb(c77,&p,HASH10_BITS,n10);wb(c77,&p,DXP_REPORT_BITS,n5);wb(c77,&p,TYPE_BITS,*n3);wb(c77,&p,TYPE_BITS,*i3);
}
static void pack77_03(void*ctx,int nwords,char*w,int*i3,int*n3,char*c77){
  if(nwords<FD_WORDS_MIN||nwords>FD_WORDS_MAX)return;char bc[BASECALL_LEN];int ok1,ok2;chkcall(W(1),bc,&ok1,CALL13LEN,BASECALL_LEN);chkcall(W(2),bc,&ok2,CALL13LEN,BASECALL_LEN);if(!ok1||!ok2)return;
  int isec=-1;for(int i=0;i<FD_SECTIONS;i++)if(!memcmp(CSEC[i],W(nwords),AREA_LEN)){isec=i+1;break;}if(isec==-1)return;
  if(nwords==FD_WORDS_MAX&&(lentrim(W(3),CALL13LEN)!=1||W(3)[0]!='R'))return;
  int jw=lentrim(W(nwords-1),CALL13LEN)-1;int ntx;if(!rdint(W(nwords-1),jw,&ntx))return;if(ntx<1||ntx>FD_TX_MAX)return;
  int nclass=W(nwords-1)[jw]-'A';int m=lentrim(W(nwords),CALL13LEN);if(m<FD_SECTION_MIN||m>AREA_LEN)return;
  *i3=I3_N3;*n3=N3_FIELD_DAY;int intx=ntx-1;if(intx>=FD_TX_PER_TYPE){*n3=N3_FIELD_DAY_2;intx=ntx-FD_TX_PER_TYPE-1;}int*n28a=ctx_pj_n28a(ctx),*n28b=ctx_pj_n28b(ctx);
  pack28(ctx,W(1),n28a);pack28(ctx,W(2),n28b);int ir=0;if(!memcmp(W(3),WORD_R_SP,STR_LEN(WORD_R_SP)))ir=1;
  int p=0;wb(c77,&p,CALL_BITS,*n28a);wb(c77,&p,CALL_BITS,*n28b);wb(c77,&p,1,ir);wb(c77,&p,FD_TX_BITS,intx);wb(c77,&p,FD_CLASS_BITS,nclass);wb(c77,&p,FD_SECTION_BITS,isec);wb(c77,&p,TYPE_BITS,*n3);wb(c77,&p,TYPE_BITS,*i3);
}
static int is_digit(char c){return c>='0'&&c<='9';}
static void pack77_06(void*ctx,int nwords,char*w,int*i3,int*n3,char*c77,int i3h,int n3h){
  int nzzz=WSPR_PREFIXES;int m1=lentrim(W(1),CALL13LEN),m2=lentrim(W(2),CALL13LEN),m3=lentrim(W(3),CALL13LEN);
  if(nwords==WSPR_WORDS_GRID&&m1>=MIN_CALL_LEN&&m1<=BASECALL_LEN&&m2==GRID4LEN&&m3<=WSPR_DBM_LEN){
    if(!is_grid4(W(2)))return;if(!is_digit(W(3)[0]))return;if(m3==WSPR_DBM_LEN&&!is_digit(W(3)[1]))return;
    *i3=I3_N3;*n3=N3_WSPR;int n28;pack28(ctx,W(1),&n28);char*g=W(2);int ig=(g[0]-'A')*GRID_LETTER_1+(g[1]-'A')*GRID_DIGITS_2+(g[2]-'0')*DIGIT_BASE+(g[3]-'0');
    int idbm;rdint(W(3),CALL13LEN,&idbm);if(idbm<0)idbm=0;if(idbm>WSPR_DBM_MAX)idbm=WSPR_DBM_MAX;idbm=(int)(WSPR_DBM_SCALE*idbm+0.5);
    int p=0;wb(c77,&p,CALL_BITS,n28);wb(c77,&p,GRID4_BITS,ig);wb(c77,&p,WSPR_DBM_BITS,idbm);wb(c77,&p,1,0);wb(c77,&p,1,0);wb(c77,&p,WSPR_FILL_BITS,0);wb(c77,&p,TYPE_BITS,*n3);wb(c77,&p,TYPE_BITS,*i3);return;}
  if(nwords==WSPR_WORDS&&m1>=WSPR_CALL_MIN&&m1<=WSPR_CALL_MAX&&m2<=WSPR_DBM_LEN){
    int i1=fidx(W(1),CALL13LEN,"/",1);if(i1<2||i1==m1)return;if(!is_digit(W(2)[0]))return;
    if(i1==(m1-WSPR_AFFIX_LEN)&&!is_digit(W(1)[m1-1]))return;if(m2==WSPR_DBM_LEN&&!is_digit(W(2)[1]))return;
    char bc[BASECALL_LEN];int ok;chkcall(W(1),bc,&ok,CALL13LEN,BASECALL_LEN);if(!ok)return;int npfx=0;
    if(i1<=WSPR_AFFIX_LEN+1){npfx=idx(A2,W(1)[0]);if(i1>=WSPR_AFFIX_LEN)npfx=ALNUM_BASE*npfx+idx(A2,W(1)[1]);if(i1==WSPR_AFFIX_LEN+1)npfx=ALNUM_BASE*npfx+idx(A2,W(1)[2]);}
    else{int ml=m1-i1;if(ml==1)npfx=idx(A2,W(1)[i1]);if(ml==2)npfx=ALNUM_BASE*idx(A2,W(1)[i1])+idx(A2,W(1)[i1+1]);
      if(ml==WSPR_AFFIX_LEN){if(!is_digit(W(1)[i1+2]))return;npfx=ALNUM_BASE*DIGIT_BASE*idx(A2,W(1)[i1])+DIGIT_BASE*idx(A2,W(1)[i1+1])+idx(A2,W(1)[i1+2]);}npfx+=nzzz;}
    *i3=I3_N3;*n3=N3_WSPR;char bc13[CALL13LEN];blank(bc13,CALL13LEN);memcpy(bc13,bc,BASECALL_LEN);int n28;pack28(ctx,bc13,&n28);
    int idbm;rdint(W(2),CALL13LEN,&idbm);if(idbm<0)idbm=0;if(idbm>WSPR_DBM_MAX)idbm=WSPR_DBM_MAX;idbm=(int)(WSPR_DBM_SCALE*idbm+0.5);
    int p=0;wb(c77,&p,CALL_BITS,n28);wb(c77,&p,WSPR_PREFIX_BITS,npfx);wb(c77,&p,WSPR_DBM_BITS,idbm);wb(c77,&p,1,1);wb(c77,&p,WSPR_FILL_BITS,0);wb(c77,&p,TYPE_BITS,*n3);wb(c77,&p,TYPE_BITS,*i3);return;}
  if(i3h==I3_N3&&n3h==N3_WSPR&&nwords==WSPR_WORDS&&m1>=HASHED_MIN_LEN&&m1<=WSPR_HASHED_MAX&&m2<=GRID6LEN){
    if(fidx(W(1),CALL13LEN,"<",1)<1||fidx(W(1),CALL13LEN,">",1)<1)return;char g[GRID6LEN];memcpy(g,W(2),GRID6LEN);
    int okg=lentrim(g,GRID6LEN);(void)okg; if(!(g[0]>='A'&&g[0]<=GRID_FIELD_LAST&&g[1]>='A'&&g[1]<=GRID_FIELD_LAST&&g[2]>='0'&&g[2]<='9'&&g[3]>='0'&&g[3]<='9'))return;
    *i3=I3_N3;*n3=N3_WSPR;int n28;pack28(ctx,W(1),&n28);int n22=n28-NTOKENS;
    int k1=(g[0]-'A')*GRID_LETTER_1*SUBSQ_OPT_2,k2=(g[1]-'A')*GRID_DIGITS_2*SUBSQ_OPT_2,k3=(g[2]-'0')*DIGIT_BASE*SUBSQ_OPT_2,k4=(g[3]-'0')*SUBSQ_OPT_2,ig;
    if(g[4]==' '&&g[5]==' ')ig=k1+k2+k3+k4+(GRID_SUBSQ_OPT-1)*GRID_SUBSQ_OPT+GRID_SUBSQ_OPT-1;else ig=k1+k2+k3+k4+(g[4]-'A')*GRID_SUBSQ_OPT+(g[5]-'A');
    int p=0;wb(c77,&p,HASH22_BITS,n22);wb(c77,&p,GRID6_BITS,ig);wb(c77,&p,WSPR_HASHED_BITS,WSPR_HASHED_CODE);wb(c77,&p,WSPR_FILL_BITS,0);wb(c77,&p,TYPE_BITS,*n3);wb(c77,&p,TYPE_BITS,*i3);}
}
static void pack77_1(void*ctx,int nwords,char*w,int*i3,int*n3,char*c77){
  if(nwords<STD_WORDS_MIN||nwords>STD_WORDS_MAX)return;char bc1[BASECALL_LEN],bc2[BASECALL_LEN];int ok1,ok2;chkcall(W(1),bc1,&ok1,CALL13LEN,BASECALL_LEN);chkcall(W(2),bc2,&ok2,CALL13LEN,BASECALL_LEN);
  if(!memcmp(W(1),WORD_DE_SP,STR_LEN(WORD_DE_SP))||!memcmp(W(1),WORD_CQ_MOD,STR_LEN(WORD_CQ_MOD))||!memcmp(W(1),WORD_CQ_SP,STR_LEN(WORD_CQ_SP))||!memcmp(W(1),WORD_QRZ_SP,STR_LEN(WORD_QRZ_SP)))ok1=1;
  if(W(1)[0]=='<'&&fidx(W(1),CALL13LEN,">",1)>=HASHED_MIN_LEN)ok1=1; if(W(2)[0]=='<'&&fidx(W(2),CALL13LEN,">",1)>=HASHED_MIN_LEN)ok2=1;
  if(!ok1||!ok2)return; if(W(1)[0]=='<'&&fidx(W(2),CALL13LEN,"/",1)>0)return; if(W(2)[0]=='<'&&fidx(W(1),CALL13LEN,"/",1)>0)return;
  if(nwords==STD_WORDS_MIN&&(!ok2||fidx(W(2),CALL13LEN,"/",1)>=2))return;
  int ir=0,irpt=0;
  if(nwords!=STD_WORDS_MIN){
    char c1=W(nwords)[0],cc2a=W(nwords)[0],cc2b=W(nwords)[1];char*wn=W(nwords);
    int isg=is_grid4(wn);
    int isRRR=(lentrim(wn,CALL13LEN)==STR_LEN(WORD_RRR)&&!memcmp(wn,WORD_RRR,STR_LEN(WORD_RRR))),isRR73=(lentrim(wn,CALL13LEN)==STR_LEN(WORD_RR73)&&!memcmp(wn,WORD_RR73,STR_LEN(WORD_RR73))),is73=(lentrim(wn,CALL13LEN)==STR_LEN(WORD_73)&&!memcmp(wn,WORD_73,STR_LEN(WORD_73)));
    if(!isg&&c1!='+'&&c1!='-'&&!(cc2a=='R'&&cc2b=='+')&&!(cc2a=='R'&&cc2b=='-')&&!isRRR&&!isRR73&&!is73)return;
    if(c1=='+'||c1=='-'){ir=0;if(!rdint(wn,CALL13LEN,&irpt))return;if(irpt>=REPORT_WRAP_MIN&&irpt<=REPORT_WRAP_MAX)irpt+=REPORT_WRAP;irpt+=REPORT_OFFSET;}
    else if(cc2a=='R'&&(cc2b=='+'||cc2b=='-')){ir=1;if(!rdint(&wn[1],CALL13LEN-1,&irpt))return;if(irpt>=REPORT_WRAP_MIN&&irpt<=REPORT_WRAP_MAX)irpt+=REPORT_WRAP;irpt+=REPORT_OFFSET;}
    else if(isRRR){ir=0;irpt=REPORT_RRR;}else if(isRR73){ir=0;irpt=REPORT_RR73;}else if(is73){ir=0;irpt=REPORT_73;}
  }
  int i1ps=fidx(W(1),CALL13LEN,SUFFIX_P,STR_LEN(SUFFIX_P)),i2ps=fidx(W(2),CALL13LEN,SUFFIX_P,STR_LEN(SUFFIX_P));
  if(nwords==STD_WORDS_MIN||nwords==STD_WORDS_MIN+1||(nwords==STD_WORDS_MAX&&!memcmp(W(3),WORD_R_SP,STR_LEN(WORD_R_SP)))){*n3=0;*i3=I3_STANDARD;if(i1ps>MIN_CALL_LEN||i2ps>MIN_CALL_LEN)*i3=I3_STANDARD_P;}else{*i3=-1;return;}
  char c13[CALL13LEN];blank(c13,CALL13LEN);memcpy(c13,bc1,BASECALL_LEN);if(!memcmp(c13,WORD_CQ_MOD,STR_LEN(WORD_CQ_MOD))||W(1)[0]=='<')memcpy(c13,W(1),CALL13LEN);
  int*n28a=ctx_pj_n28a(ctx),*n28b=ctx_pj_n28b(ctx);pack28(ctx,c13,n28a);
  blank(c13,CALL13LEN);memcpy(c13,bc2,BASECALL_LEN);if(W(2)[0]=='<')memcpy(c13,W(2),CALL13LEN);pack28(ctx,c13,n28b);
  int ipa=0,ipb=0;if(i1ps>MIN_CALL_LEN||fidx(W(1),CALL13LEN,SUFFIX_R,STR_LEN(SUFFIX_R))>MIN_CALL_LEN)ipa=1;if(i2ps>MIN_CALL_LEN||fidx(W(2),CALL13LEN,SUFFIX_R,STR_LEN(SUFFIX_R))>MIN_CALL_LEN)ipb=1;
  int igrid4;char g[GRID4LEN];memcpy(g,W(nwords),GRID4LEN);
  if(is_grid4(g)){ir=0;if(nwords>STD_WORDS_MIN&&!memcmp(W(3),WORD_R_SP,STR_LEN(WORD_R_SP)))ir=1;igrid4=(g[0]-'A')*GRID_LETTER_1+(g[1]-'A')*GRID_DIGITS_2+(g[2]-'0')*DIGIT_BASE+(g[3]-'0');}
  else igrid4=MAXGRID4+irpt;
  if(nwords==STD_WORDS_MIN){ir=0;irpt=REPORT_BLANK;igrid4=MAXGRID4+REPORT_BLANK;}
  int p=0;wb(c77,&p,CALL_BITS,*n28a);wb(c77,&p,1,ipa);wb(c77,&p,CALL_BITS,*n28b);wb(c77,&p,1,ipb);wb(c77,&p,1,ir);wb(c77,&p,GRID4_BITS,igrid4);wb(c77,&p,TYPE_BITS,*i3);
}
static void pack77_3(void*ctx,int nwords,char*w,int*i3,int*n3,char*c77){
  if(W(1)[0]=='<'&&W(2)[0]=='<')return; if(!(nwords>=RTTY_WORDS_MIN&&nwords<=RTTY_WORDS_MAX))return;
  int i1=1;if(lentrim(W(1),CALL13LEN)==STR_LEN(WORD_TU)&&!memcmp(W(1),WORD_TU,STR_LEN(WORD_TU)))i1=2;char bc[BASECALL_LEN];int ok1,ok2;chkcall(W(i1),bc,&ok1,CALL13LEN,BASECALL_LEN);chkcall(W(i1+1),bc,&ok2,CALL13LEN,BASECALL_LEN);if(!ok1||!ok2)return;
  char*crpt=W(nwords-1);if(fidx(crpt,RTTY_REPORT_LEN,"-",1)>=1||fidx(crpt,RTTY_REPORT_LEN,"+",1)>=1)return;int nserial=0;
  if(crpt[0]=='5'&&crpt[1]>='2'&&crpt[1]<='9'&&crpt[2]=='9'){rdint(W(nwords),CALL13LEN,&nserial);}
  int imult=-1;char mult[AREA_LEN]={' ',' ',' '};for(int i=0;i<RTTY_STATES;i++)if(!memcmp(CMULT[i],W(nwords),AREA_LEN)){imult=i+1;memcpy(mult,CMULT[i],AREA_LEN);break;}
  int nexch=0;if(nserial>0)nexch=nserial;if(imult>0)nexch=RTTY_STATE_BASE+imult;
  if(memcmp(mult,"   ",AREA_LEN)!=0||nserial>0){*i3=I3_RTTY;*n3=0;int itu=0;if(lentrim(W(1),CALL13LEN)==STR_LEN(WORD_TU)&&!memcmp(W(1),WORD_TU,STR_LEN(WORD_TU)))itu=1;
    int*n28a=ctx_pj_n28a(ctx),*n28b=ctx_pj_n28b(ctx);pack28(ctx,W(1+itu),n28a);pack28(ctx,W(2+itu),n28b);
    int ir=0;if(!memcmp(W(3+itu),WORD_R_SP,STR_LEN(WORD_R_SP)))ir=1;int irpt;if(!rdint(W(3+itu+ir),CALL13LEN,&irpt))return;irpt=(irpt-RTTY_REPORT_BASE)/DIGIT_BASE-RTTY_REPORT_FIRST;if(irpt<0)irpt=0;if(irpt>RTTY_REPORT_MAX)irpt=RTTY_REPORT_MAX;
    int p=0;wb(c77,&p,1,itu);wb(c77,&p,CALL_BITS,*n28a);wb(c77,&p,CALL_BITS,*n28b);wb(c77,&p,1,ir);wb(c77,&p,RTTY_REPORT_BITS,irpt);wb(c77,&p,RTTY_EXCH_BITS,nexch);wb(c77,&p,TYPE_BITS,*i3);}
}
static void pack77_4(void*ctx,int nwords,char*w,int*i3,int*n3,char*c77){
  char c11[CALL11LEN];blank(c11,CALL11LEN);int iflip=0;*i3=-1;int n12=0;
  if(nwords<NONSTD_WORDS_MIN||nwords>NONSTD_WORDS_MAX)return;
  char call_1[CALL13LEN],call_2[CALL13LEN];memcpy(call_1,W(1),CALL13LEN);if(call_1[0]=='<'){int L=lentrim(W(1),CALL13LEN);blank(call_1,CALL13LEN);for(int i=0;i<L-2;i++)call_1[i]=W(1)[1+i];}
  memcpy(call_2,W(2),CALL13LEN);if(call_2[0]=='<'){int L=lentrim(W(2),CALL13LEN);blank(call_2,CALL13LEN);for(int i=0;i<L-2;i++)call_2[i]=W(2)[1+i];}
  char bc1[BASECALL_LEN],bc2[BASECALL_LEN];int ok1,ok2;chkcall(call_1,bc1,&ok1,CALL13LEN,BASECALL_LEN);chkcall(call_2,bc2,&ok2,CALL13LEN,BASECALL_LEN);
  int eq1=lentrim(call_1,CALL13LEN)==lentrim(bc1,BASECALL_LEN)&&!memcmp(call_1,bc1,BASECALL_LEN);
  int eq2=lentrim(call_2,CALL13LEN)==lentrim(bc2,BASECALL_LEN)&&!memcmp(call_2,bc2,BASECALL_LEN);
  if(eq1&&eq2&&ok1&&ok2)return;                                  /* two standard callsigns have a better form */
  int icq=0;int isCQ=(lentrim(W(1),CALL13LEN)==STR_LEN(WORD_CQ)&&!memcmp(W(1),WORD_CQ,STR_LEN(WORD_CQ)));
  if(isCQ){if(lentrim(W(2),CALL13LEN)<NONSTD_CQ_MIN)return;icq=1;}
  else if(W(1)[0]!='<'&&W(2)[0]!='<')return;                     /* one callsign is sent in full, the other as a hash */
  *i3=I3_NONSTANDARD;*n3=0;
  int a,b,c;
  if(icq==1){iflip=0;n12=0;char t[CALL11LEN];for(int i=0;i<CALL11LEN;i++)t[i]=call_2[i];blank(c11,CALL11LEN);{char tmp[CALL11LEN];memcpy(tmp,t,CALL11LEN);memcpy(c11,tmp,CALL11LEN);adjustr(c11,CALL11LEN);}save_hash_call(ctx,W(2),&a,&b,&c);}
  else if(W(1)[0]=='<'){iflip=0;save_hash_call(ctx,W(1),&a,&n12,&c);memcpy(c11,call_2,CALL11LEN);adjustr(c11,CALL11LEN);}
  else{iflip=1;save_hash_call(ctx,W(2),&a,&n12,&c);memcpy(c11,call_1,CALL11LEN);adjustr(c11,CALL11LEN);}
  uint64_t n58=0;for(int i=0;i<CALL11LEN;i++)n58=n58*HASH_BASE+idx(HC,c11[i]);
  int nrpt=0;if(lentrim(W(3),CALL13LEN)==STR_LEN(WORD_RRR)&&!memcmp(W(3),WORD_RRR,STR_LEN(WORD_RRR)))nrpt=NONSTD_RRR;if(lentrim(W(3),CALL13LEN)==STR_LEN(WORD_RR73)&&!memcmp(W(3),WORD_RR73,STR_LEN(WORD_RR73)))nrpt=NONSTD_RR73;if(lentrim(W(3),CALL13LEN)==STR_LEN(WORD_73)&&!memcmp(W(3),WORD_73,STR_LEN(WORD_73)))nrpt=NONSTD_73;
  if(icq==1){iflip=0;nrpt=0;}
  int p=0;wb(c77,&p,HASH12_BITS,n12);wb(c77,&p,CALL58_BITS,n58);wb(c77,&p,1,iflip);wb(c77,&p,NONSTD_REPORT_BITS,nrpt);wb(c77,&p,1,icq);wb(c77,&p,TYPE_BITS,*i3);
}
static void pack77_5(void*ctx,int nwords,char*w,int*i3,int*n3,char*c77){
  if(nwords<VHF_WORDS_MIN||nwords>VHF_WORDS_MAX)return;if(W(1)[0]!='<'||W(2)[0]!='<')return;int nx;if(!rdint(W(nwords-1),CALL13LEN,&nx))return;if(nx<VHF_EXCH_MIN||nx>VHF_EXCH_MAX)return;
  char*g=W(nwords);if(!(lentrim(g,GRID6LEN)==GRID6LEN&&g[0]>='A'&&g[0]<=GRID_FIELD_LAST&&g[1]>='A'&&g[1]<=GRID_FIELD_LAST&&g[2]>='0'&&g[2]<='9'&&g[3]>='0'&&g[3]<='9'&&g[4]>='A'&&g[4]<=GRID_SUBSQUARE_LAST&&g[5]>='A'&&g[5]<=GRID_SUBSQUARE_LAST))return;
  *i3=I3_EU_VHF;*n3=0;int a,b,c;save_hash_call(ctx,W(1),&a,&b,&c);int i2=fidx(W(1),CALL13LEN,">",1);char inner[CALL13LEN];blank(inner,CALL13LEN);for(int i=0;i<i2-2;i++)inner[i]=W(1)[1+i];int n12=ihashcall(inner,HASH12_BITS);
  save_hash_call(ctx,W(2),&a,&b,&c);i2=fidx(W(2),CALL13LEN,">",1);blank(inner,CALL13LEN);for(int i=0;i<i2-2;i++)inner[i]=W(2)[1+i];int n22=ihashcall(inner,HASH22_BITS);
  int ir=0;if(!memcmp(W(3),WORD_R_SP,STR_LEN(WORD_R_SP)))ir=1;int irpt=nx/VHF_EXCH_DIV-VHF_REPORT_BASE;int iserial=nx%VHF_EXCH_DIV;if(iserial>VHF_SERIAL_MAX)iserial=VHF_SERIAL_MAX;
  int ig=(g[0]-'A')*GRID_LETTER_1*SUBSQUARES_2+(g[1]-'A')*GRID_DIGITS_2*SUBSQUARES_2+(g[2]-'0')*DIGIT_BASE*SUBSQUARES_2+(g[3]-'0')*SUBSQUARES_2+(g[4]-'A')*GRID_SUBSQUARES+(g[5]-'A');
  int p=0;wb(c77,&p,HASH12_BITS,n12);wb(c77,&p,HASH22_BITS,n22);wb(c77,&p,1,ir);wb(c77,&p,VHF_REPORT_BITS,irpt);wb(c77,&p,VHF_SERIAL_BITS,iserial);wb(c77,&p,GRID6_BITS,ig);wb(c77,&p,TYPE_BITS,*i3);
}

/* ---- pack77 dispatch ---- */
static void pack77(void*ctx,const char*msg0,int*i3,int*n3,char*c77){
  char msg[MSGLEN];memcpy(msg,msg0,MSGLEN);char*dxbase=ctx_pj_dxbase(ctx);
  if(!memcmp(msg,WORD_DXBASE,STR_LEN(WORD_DXBASE))){int i1=fidx(msg,MSGLEN," ",1);char t[MSGLEN];blank(t,MSGLEN);int L=lentrim(dxbase,BASECALL_LEN);for(int i=0;i<L;i++)t[i]=dxbase[i];t[L]=' ';int k=L+1;for(int i=i1;i<MSGLEN&&k<MSGLEN;i++)t[k++]=msg[i];memcpy(msg,t,MSGLEN);}
  int i3h=*i3,n3h=*n3;*i3=-1;*n3=-1;int nwords,nw[MAXWORDS];char w[MAXWORDS*CALL13LEN];
  if(i3h==I3_N3&&n3h==N3_TELEMETRY)goto tel;
  split77(msg,&nwords,nw,w);
  if(!memcmp(msg,WORD_CQ_SP,STR_LEN(WORD_CQ_SP))||!memcmp(msg,WORD_DE_SP,STR_LEN(WORD_DE_SP))||!memcmp(msg,WORD_QRZ_SP,STR_LEN(WORD_QRZ_SP)))goto p100;
  pack77_01(ctx,nwords,w,i3,n3,c77);if(*i3>=0||*n3>=N3_DXPEDITION)return;
  pack77_03(ctx,nwords,w,i3,n3,c77);if(*i3>=0)return;
  if(nwords>=2)goto p100;
 tel:{int i0=fidx(msg,MSGLEN," ",1);char c18[TELEMETRY_DIGITS];blank(c18,TELEMETRY_DIGITS);int L=(i0>0?i0-1:lentrim(msg,MSGLEN));for(int i=0;i<L&&i<TELEMETRY_DIGITS;i++)c18[i]=msg[i];adjustr(c18,TELEMETRY_DIGITS);
   int ntel[TELEMETRY_GROUPS]={TELEMETRY_NONE,TELEMETRY_NONE,TELEMETRY_NONE};int ok=1;
   for(int f=0;f<TELEMETRY_GROUPS;f++){long v=0;int any=0;for(int cix=0;cix<TELEMETRY_GROUP;cix++){char ch=c18[f*TELEMETRY_GROUP+cix];if(ch==' ')continue;int d;if(ch>='0'&&ch<='9')d=ch-'0';else if(ch>='A'&&ch<='F')d=ch-'A'+DIGIT_BASE;else if(ch>='a'&&ch<='f')d=ch-'a'+DIGIT_BASE;else{ok=0;break;}v=v*HEX_BASE+d;any++;}if(!ok)break;ntel[f]=any?(int)v:0;}
   if(ok&&ntel[0]>=(1<<TELEMETRY_BITS_1))goto free;
   if(ntel[0]>=0&&ntel[1]>=0&&ntel[2]>=0){*i3=I3_N3;*n3=N3_TELEMETRY;int p=0;wb(c77,&p,TELEMETRY_BITS_1,ntel[0]);wb(c77,&p,TELEMETRY_BITS,ntel[1]);wb(c77,&p,TELEMETRY_BITS,ntel[2]);wb(c77,&p,TYPE_BITS,*n3);wb(c77,&p,TYPE_BITS,*i3);return;}}
 p100:
  pack77_06(ctx,nwords,w,i3,n3,c77,i3h,n3h);if(*i3>=0)return;
  pack77_1(ctx,nwords,w,i3,n3,c77);if(*i3>=0)return;
  pack77_3(ctx,nwords,w,i3,n3,c77);if(*i3>=0)return;
  pack77_4(ctx,nwords,w,i3,n3,c77);if(*i3>=0)return;
  pack77_5(ctx,nwords,w,i3,n3,c77);if(*i3>=0)return;
 free:{*i3=I3_N3;*n3=N3_FREE_TEXT;char m13[FREE_TEXT_LEN];for(int i=0;i<FREE_TEXT_LEN;i++)m13[i]=msg[i];packtext77(ctx,m13,c77);int p=N3_BIT;wb(c77,&p,TYPE_BITS,*n3);wb(c77,&p,TYPE_BITS,*i3);}
}

/* ---- unpack77 dispatch ---- */
static void unpack77(void*ctx,const char*c77,int nrx,char*msg,int*success){
  char*mycall13=ctx_pjt_mycall13(ctx),*dxcall13=ctx_pjt_dxcall13(ctx);
  char*my0=ctx_up_mycall13_0(ctx),*dx0=ctx_up_dxcall13_0(ctx);
  int*myset=ctx_up_mycall13_set(ctx),*dxset=ctx_up_dxcall13_set(ctx);
  int*hmy10=ctx_up_hashmy10(ctx),*hmy12=ctx_up_hashmy12(ctx),*hmy22=ctx_up_hashmy22(ctx);
  int*hdx10=ctx_up_hashdx10(ctx),*hdx12=ctx_up_hashdx12(ctx),*hdx22=ctx_up_hashdx22(ctx);
  if(!check_only&&memcmp(mycall13,my0,CALL13LEN)!=0){if(lentrim(mycall13,CALL13LEN)>MIN_CALL_LEN-1){*myset=1;memcpy(my0,mycall13,CALL13LEN);save_hash_call(ctx,mycall13,hmy10,hmy12,hmy22);}else *myset=0;}
  if(!check_only&&memcmp(dxcall13,dx0,CALL13LEN)!=0){if(lentrim(dxcall13,CALL13LEN)>MIN_CALL_LEN-1){*dxset=1;memcpy(dx0,dxcall13,CALL13LEN);*hdx10=ihashcall(dxcall13,HASH10_BITS);*hdx12=ihashcall(dxcall13,HASH12_BITS);*hdx22=ihashcall(dxcall13,HASH22_BITS);}else *dxset=0;}
  *success=1;
  for(int i=0;i<MSGBITS;i++)if(c77[i]!='0'&&c77[i]!='1'){blank(msg,MSGLEN);memcpy(msg,TEXT_BAD_UNPACK,STR_LEN(TEXT_BAD_UNPACK));*success=0;return;}
  int pp=N3_BIT;int n3=(int)rb(c77,&pp,TYPE_BITS);int i3=(int)rb(c77,&pp,TYPE_BITS);blank(msg,MSGLEN);
  char call_1[CALL13LEN],call_2[CALL13LEN],call_3[CALL13LEN],crpt[REPORT_LEN],grid4[GRID4LEN],grid6[GRID6LEN];int u;
  if(i3==I3_N3&&n3==N3_FREE_TEXT){unpacktext77(c77,msg);blank(msg+FREE_TEXT_LEN,MSGLEN-FREE_TEXT_LEN);adjustl(msg,MSGLEN);if(msg[0]==' '){*success=0;return;}}
  else if(i3==I3_N3&&n3==N3_DXPEDITION){int p=0;int n28a=(int)rb(c77,&p,CALL_BITS),n28b=(int)rb(c77,&p,CALL_BITS),n10=(int)rb(c77,&p,HASH10_BITS),n5=(int)rb(c77,&p,DXP_REPORT_BITS);
    int irpt=2*n5-DXP_REPORT_OFFSET;crpt[0]=irpt<0?'-':(irpt>=0?' ':' ');{int a=irpt<0?-irpt:irpt;crpt[0]=irpt<0?'-':' ';crpt[1]='0'+(a/DIGIT_BASE)%DIGIT_BASE;crpt[2]='0'+a%DIGIT_BASE;}if(irpt>=0)crpt[0]='+';
    u=unpack28(ctx,n28a,call_1);if(!u||n28a<=TOKEN_CQ)*success=0;u=unpack28(ctx,n28b,call_2);if(!u||n28b<=TOKEN_CQ)*success=0;hash10(ctx,n10,call_3);
    if(nrx==1&&*dxset&&*hdx10==n10){blank(call_3,CALL13LEN);int L=lentrim(dxcall13,CALL13LEN);call_3[0]='<';for(int i=0;i<L;i++)call_3[1+i]=dxcall13[i];call_3[1+L]='>';}
    if(nrx==0&&*myset&&n10==*hmy10){blank(call_3,CALL13LEN);int L=lentrim(mycall13,CALL13LEN);call_3[0]='<';for(int i=0;i<L;i++)call_3[1+i]=mycall13[i];call_3[1+L]='>';}
    int k=0;blank(msg,MSGLEN);int L=lentrim(call_1,CALL13LEN);for(int i=0;i<L;i++)msg[k++]=call_1[i];memcpy(&msg[k]," " WORD_RR73_NEXT " ",STR_LEN(" " WORD_RR73_NEXT " "));k+=STR_LEN(" " WORD_RR73_NEXT " ");L=lentrim(call_2,CALL13LEN);for(int i=0;i<L;i++)msg[k++]=call_2[i];msg[k++]=' ';L=lentrim(call_3,CALL13LEN);for(int i=0;i<L;i++)msg[k++]=call_3[i];msg[k++]=' ';for(int i=0;i<REPORT_LEN;i++)msg[k++]=crpt[i];}
  else if(i3==I3_N3&&n3==N3_UNUSED){*success=0;}
  else if(i3==I3_N3&&(n3==N3_FIELD_DAY||n3==N3_FIELD_DAY_2)){int p=0;int n28a=(int)rb(c77,&p,CALL_BITS),n28b=(int)rb(c77,&p,CALL_BITS),ir=(int)rb(c77,&p,1),intx=(int)rb(c77,&p,FD_TX_BITS),nclass=(int)rb(c77,&p,FD_CLASS_BITS),isec=(int)rb(c77,&p,FD_SECTION_BITS);
    if(isec>FD_SECTIONS||isec<1){*success=0;isec=1;}u=unpack28(ctx,n28a,call_1);if(!u||n28a<=TOKEN_CQ)*success=0;u=unpack28(ctx,n28b,call_2);if(!u||n28b<=TOKEN_CQ)*success=0;
    int ntx=intx+1;if(n3==N3_FIELD_DAY_2)ntx+=FD_TX_PER_TYPE;char cntx[FD_ENTRY_LEN];cntx[0]='0'+(ntx/DIGIT_BASE)%DIGIT_BASE;cntx[1]='0'+ntx%DIGIT_BASE;if(ntx<DIGIT_BASE)cntx[0]=' ';cntx[2]='A'+nclass;
    int k=0;blank(msg,MSGLEN);int L=lentrim(call_1,CALL13LEN);for(int i=0;i<L;i++)msg[k++]=call_1[i];msg[k++]=' ';L=lentrim(call_2,CALL13LEN);for(int i=0;i<L;i++)msg[k++]=call_2[i];
    if(ir==1)msg[k++]=' ',msg[k++]='R';
    msg[k++]=' ';
    if(ntx<DIGIT_BASE){msg[k++]=cntx[1];}else{msg[k++]=cntx[0];msg[k++]=cntx[1];}msg[k++]=cntx[2];msg[k++]=' ';for(int i=0;i<AREA_LEN&&CSEC[isec-1][i]!=' ';i++)msg[k++]=CSEC[isec-1][i];}
  else if(i3==I3_N3&&n3==N3_TELEMETRY){int p=0;int t0=(int)rb(c77,&p,TELEMETRY_BITS_1),t1=(int)rb(c77,&p,TELEMETRY_BITS),t2=(int)rb(c77,&p,TELEMETRY_BITS);char hex[TELEMETRY_DIGITS];
    const char*H=HEX_CHARS;for(int i=TELEMETRY_GROUP-1;i>=0;i--){hex[i]=H[t0&(HEX_BASE-1)];t0>>=HEX_BITS;}for(int i=2*TELEMETRY_GROUP-1;i>=TELEMETRY_GROUP;i--){hex[i]=H[t1&(HEX_BASE-1)];t1>>=HEX_BITS;}for(int i=3*TELEMETRY_GROUP-1;i>=2*TELEMETRY_GROUP;i--){hex[i]=H[t2&(HEX_BASE-1)];t2>>=HEX_BITS;}
    blank(msg,MSGLEN);for(int i=0;i<TELEMETRY_DIGITS;i++)msg[i]=hex[i];for(int i=0;i<TELEMETRY_DIGITS;i++){if(msg[i]!='0')break;msg[i]=' ';}adjustl(msg,MSGLEN);}
  else if(i3==I3_N3&&n3==N3_WSPR){int j2a=c77[WSPR_KIND_BIT]=='1',j2b=c77[WSPR_KIND_BIT+1]=='1';int itype=WSPR_KIND_AFFIX;if(!j2b&&!j2a)itype=WSPR_KIND_GRID;if(!j2b&&j2a)itype=WSPR_KIND_HASHED;
    if(itype==WSPR_KIND_GRID){int p=0;int n28=(int)rb(c77,&p,CALL_BITS),ig=(int)rb(c77,&p,GRID4_BITS),idbm=(int)rb(c77,&p,WSPR_DBM_BITS);idbm=(int)(idbm*WSPR_DBM_NUM/WSPR_DBM_DEN+0.5);
      u=unpack28(ctx,n28,call_1);if(!u)*success=0;if(!to_grid4(ig,grid4))*success=0;char cr[WSPR_DBM_LEN+2];snprintf(cr,sizeof cr,"%d",idbm);
      int k=0;blank(msg,MSGLEN);int L=lentrim(call_1,CALL13LEN);for(int i=0;i<L;i++)msg[k++]=call_1[i];msg[k++]=' ';for(int i=0;i<GRID4LEN;i++)msg[k++]=grid4[i];msg[k++]=' ';for(int i=0;cr[i];i++)msg[k++]=cr[i];
      if(*success){int a,b,c;save_hash_call(ctx,call_1,&a,&b,&c);}}
    else if(itype==WSPR_KIND_AFFIX){int p=0;int n28=(int)rb(c77,&p,CALL_BITS),npfx=(int)rb(c77,&p,WSPR_PREFIX_BITS),idbm=(int)rb(c77,&p,WSPR_DBM_BITS);idbm=(int)(idbm*WSPR_DBM_NUM/WSPR_DBM_DEN+0.5);
      u=unpack28(ctx,n28,call_1);if(!u)*success=0;char cr[WSPR_DBM_LEN+2];snprintf(cr,sizeof cr,"%d",idbm);char cpfx[WSPR_AFFIX_LEN]={' ',' ',' '};int nzzz=WSPR_PREFIXES;char c1a[CALL13LEN];blank(c1a,CALL13LEN);
      if(npfx<nzzz){for(int i=WSPR_AFFIX_LEN;i>=1;i--){int jj=npfx%ALNUM_BASE;cpfx[i-1]=A2[jj];npfx/=ALNUM_BASE;if(npfx==0)break;}char pf[WSPR_AFFIX_LEN];int L=0;for(int i=0;i<WSPR_AFFIX_LEN;i++)if(cpfx[i]!=' ')pf[L++]=cpfx[i];
        int k=0;blank(msg,MSGLEN);for(int i=0;i<L;i++)msg[k++]=pf[i];msg[k++]='/';int Lc=lentrim(call_1,CALL13LEN);for(int i=0;i<Lc;i++)msg[k++]=call_1[i];msg[k++]=' ';for(int i=0;cr[i];i++)msg[k++]=cr[i];
        int kk=0;for(int i=0;i<L;i++)c1a[kk++]=pf[i];c1a[kk++]='/';for(int i=0;i<Lc;i++)c1a[kk++]=call_1[i];int a,b,c;save_hash_call(ctx,c1a,&a,&b,&c);}
      else{npfx-=nzzz;int L=0;char pf[WSPR_AFFIX_LEN];if(npfx<=ALNUM_BASE-1){pf[L++]=A2[npfx];}else if(npfx<=ALNUM_BASE*ALNUM_BASE-1){pf[L++]=A2[npfx/ALNUM_BASE];pf[L++]=A2[npfx%ALNUM_BASE];}else if(npfx<=ALNUM_BASE*ALNUM_BASE*DIGIT_BASE-1){pf[L++]=A2[npfx/(ALNUM_BASE*DIGIT_BASE)];pf[L++]=A2[(npfx/DIGIT_BASE)%ALNUM_BASE];pf[L++]=A2[npfx%DIGIT_BASE];}else{*success=0;return;}
        int Lc=lentrim(call_1,CALL13LEN);int k=0;blank(msg,MSGLEN);for(int i=0;i<Lc;i++)msg[k++]=call_1[i];msg[k++]='/';for(int i=0;i<L;i++)msg[k++]=pf[i];msg[k++]=' ';for(int i=0;cr[i];i++)msg[k++]=cr[i];
        int kk=0;for(int i=0;i<Lc;i++)c1a[kk++]=call_1[i];c1a[kk++]='/';for(int i=0;i<L;i++)c1a[kk++]=pf[i];int a,b,c;save_hash_call(ctx,c1a,&a,&b,&c);}}
    else{int p=0;int n22=(int)rb(c77,&p,HASH22_BITS),ig=(int)rb(c77,&p,GRID6_BITS);int n28=n22+NTOKENS;u=unpack28(ctx,n28,call_1);if(!u)*success=0;if(!to_grid(ig,grid6))*success=0;
      int k=0;blank(msg,MSGLEN);int L=lentrim(call_1,CALL13LEN);for(int i=0;i<L;i++)msg[k++]=call_1[i];msg[k++]=' ';for(int i=0;i<lentrim(grid6,GRID6LEN);i++)msg[k++]=grid6[i];}}
  else if(i3==I3_N3&&n3>N3_LAST){*success=0;}
  else if(i3==I3_STANDARD||i3==I3_STANDARD_P){int p=0;int n28a=(int)rb(c77,&p,CALL_BITS),ipa=(int)rb(c77,&p,1),n28b=(int)rb(c77,&p,CALL_BITS),ipb=(int)rb(c77,&p,1),ir=(int)rb(c77,&p,1),igrid4=(int)rb(c77,&p,GRID4_BITS);int i3r=(int)rb(c77,&p,TYPE_BITS);(void)i3r;
    u=unpack28(ctx,n28a,call_1);
    if(nrx==1&&*myset&&*hmy22==(n28a-NTOKENS)){blank(call_1,CALL13LEN);int L=lentrim(mycall13,CALL13LEN);call_1[0]='<';for(int i=0;i<L;i++)call_1[1+i]=mycall13[i];call_1[1+L]='>';u=1;}
    if(!u)*success=0;u=unpack28(ctx,n28b,call_2);if(!u)*success=0;
    if(nrx==1&&n28b<NTOKENS)*success=0;                       /* CQ, DE or QRZ where the sender should be */
    if(!memcmp(call_1,WORD_CQ_MOD,STR_LEN(WORD_CQ_MOD)))call_1[2]=' ';
    if(fidx(call_1,CALL13LEN,"<",1)<=0){int i=fidx(call_1,CALL13LEN," ",1);if(i>MIN_CALL_LEN&&ipa==1&&i3==I3_STANDARD){call_1[i-1]='/';call_1[i]='R';}if(i>MIN_CALL_LEN&&ipa==1&&i3==I3_STANDARD_P){call_1[i-1]='/';call_1[i]='P';}if(i>MIN_CALL_LEN)add_call_to_recent(ctx,call_1);}
    if(fidx(call_2,CALL13LEN,"<",1)<=0){int i=fidx(call_2,CALL13LEN," ",1);if(i>MIN_CALL_LEN&&ipb==1&&i3==I3_STANDARD){call_2[i-1]='/';call_2[i]='R';}if(i>MIN_CALL_LEN&&ipb==1&&i3==I3_STANDARD_P){call_2[i-1]='/';call_2[i]='P';}if(i>MIN_CALL_LEN)add_call_to_recent(ctx,call_2);}
    int L1=lentrim(call_1,CALL13LEN),L2=lentrim(call_2,CALL13LEN);
    if(igrid4<=MAXGRID4){if(!to_grid4(igrid4,grid4))*success=0;int k=0;blank(msg,MSGLEN);for(int i=0;i<L1;i++)msg[k++]=call_1[i];msg[k++]=' ';for(int i=0;i<L2;i++)msg[k++]=call_2[i];msg[k++]=' ';if(ir==1){msg[k++]='R';msg[k++]=' ';}for(int i=0;i<GRID4LEN;i++)msg[k++]=grid4[i];if(!memcmp(msg,WORD_CQ_SP,STR_LEN(WORD_CQ_SP))&&ir==1)*success=0;}
    else{int irpt=igrid4-MAXGRID4;int k=0;blank(msg,MSGLEN);for(int i=0;i<L1;i++)msg[k++]=call_1[i];msg[k++]=' ';for(int i=0;i<L2;i++)msg[k++]=call_2[i];
      if(irpt==REPORT_RRR){memcpy(&msg[k]," " WORD_RRR,STR_LEN(" " WORD_RRR));k+=STR_LEN(" " WORD_RRR);}else if(irpt==REPORT_RR73){memcpy(&msg[k]," " WORD_RR73,STR_LEN(" " WORD_RR73));k+=STR_LEN(" " WORD_RR73);}else if(irpt==REPORT_73){memcpy(&msg[k]," " WORD_73,STR_LEN(" " WORD_73));k+=STR_LEN(" " WORD_73);}
      else if(irpt>=REPORT_FIRST){int isnr=irpt-REPORT_OFFSET;if(isnr>REPORT_MAX)isnr-=REPORT_WRAP;char cr[REPORT_LEN];int a=isnr<0?-isnr:isnr;cr[0]=isnr<0?'-':' ';cr[1]='0'+(a/DIGIT_BASE)%DIGIT_BASE;cr[2]='0'+a%DIGIT_BASE;if(cr[0]==' ')cr[0]='+';msg[k++]=' ';if(ir==1)msg[k++]='R';for(int i=0;i<REPORT_LEN;i++)msg[k++]=cr[i];}
      if(!memcmp(msg,WORD_CQ_SP,STR_LEN(WORD_CQ_SP))&&irpt>=REPORT_RRR)*success=0;}}
  else if(i3==I3_RTTY){int p=0;int itu=(int)rb(c77,&p,1),n28a=(int)rb(c77,&p,CALL_BITS),n28b=(int)rb(c77,&p,CALL_BITS),ir=(int)rb(c77,&p,1),irpt=(int)rb(c77,&p,RTTY_REPORT_BITS),nexch=(int)rb(c77,&p,RTTY_EXCH_BITS);
    char cr3[RTTY_REPORT_LEN];cr3[0]='5';cr3[1]='0'+(irpt+RTTY_REPORT_FIRST);cr3[2]='9';int imult=0,nserial=0;if(nexch>RTTY_STATE_BASE)imult=nexch-RTTY_STATE_BASE;if(nexch<RTTY_STATE_BASE)nserial=nexch;
    u=unpack28(ctx,n28a,call_1);if(!u)*success=0;u=unpack28(ctx,n28b,call_2);if(!u||(nrx==1&&n28b<NTOKENS))*success=0;int L1=lentrim(call_1,CALL13LEN),L2=lentrim(call_2,CALL13LEN);int k=0;blank(msg,MSGLEN);
    if(itu==1){memcpy(&msg[k],WORD_TU " ",STR_LEN(WORD_TU " "));k+=STR_LEN(WORD_TU " ");}for(int i=0;i<L1;i++)msg[k++]=call_1[i];msg[k++]=' ';for(int i=0;i<L2;i++)msg[k++]=call_2[i];msg[k++]=' ';if(ir==1){msg[k++]='R';msg[k++]=' ';}
    if(imult>=1&&imult<=RTTY_STATES){for(int i=0;i<RTTY_REPORT_LEN;i++)msg[k++]=cr3[i];msg[k++]=' ';for(int i=0;i<AREA_LEN&&CMULT[imult-1][i]!=' ';i++)msg[k++]=CMULT[imult-1][i];}
    else if(nserial>=1&&nserial<=RTTY_STATE_BASE-1){for(int i=0;i<RTTY_REPORT_LEN;i++)msg[k++]=cr3[i];msg[k++]=' ';char cs[RTTY_SERIAL_LEN];digits4(cs,nserial);for(int i=0;i<RTTY_SERIAL_LEN;i++)msg[k++]=cs[i];}}
  else if(i3==I3_NONSTANDARD){int p=0;int n12=(int)rb(c77,&p,HASH12_BITS);uint64_t n58=rb(c77,&p,CALL58_BITS);int iflip=(int)rb(c77,&p,1),nrpt=(int)rb(c77,&p,NONSTD_REPORT_BITS),icq=(int)rb(c77,&p,1);
    char c11[CALL11LEN];for(int i=CALL11LEN;i>=1;i--){int j=(int)(n58%HASH_BASE);c11[i-1]=HC[j];n58/=HASH_BASE;}hash12(ctx,n12,call_3);
    if(iflip==0){memcpy(call_1,call_3,CALL13LEN);blank(call_2,CALL13LEN);{char t[CALL11LEN];memcpy(t,c11,CALL11LEN);adjustl(t,CALL11LEN);for(int i=0;i<CALL11LEN;i++)call_2[i]=t[i];}add_call_to_recent(ctx,call_2);
      if(nrx==1&&*dxset&&*myset&&memcmp(call_2,dxcall13,CALL13LEN)==0&&n12==*hmy12){blank(call_1,CALL13LEN);int L=lentrim(mycall13,CALL13LEN);call_1[0]='<';for(int i=0;i<L;i++)call_1[1+i]=mycall13[i];call_1[1+L]='>';}
      if(nrx==1&&*myset&&fidx(call_1,CALL13LEN,UNKNOWN_CALL,STR_LEN(UNKNOWN_CALL))>0&&n12==*hmy12){blank(call_1,CALL13LEN);int L=lentrim(mycall13,CALL13LEN);call_1[0]='<';for(int i=0;i<L;i++)call_1[1+i]=mycall13[i];call_1[1+L]='>';}}
    else{blank(call_1,CALL13LEN);{char t[CALL11LEN];memcpy(t,c11,CALL11LEN);adjustl(t,CALL11LEN);for(int i=0;i<CALL11LEN;i++)call_1[i]=t[i];}memcpy(call_2,call_3,CALL13LEN);add_call_to_recent(ctx,call_1);
      if(nrx==0&&*myset&&n12==*hmy12){blank(call_2,CALL13LEN);int L=lentrim(mycall13,CALL13LEN);call_2[0]='<';for(int i=0;i<L;i++)call_2[1+i]=mycall13[i];call_2[1+L]='>';}}
    int L1=lentrim(call_1,CALL13LEN),L2=lentrim(call_2,CALL13LEN);int k=0;blank(msg,MSGLEN);
    if(icq==0){for(int i=0;i<L1;i++)msg[k++]=call_1[i];msg[k++]=' ';for(int i=0;i<L2;i++)msg[k++]=call_2[i];if(nrpt==NONSTD_RRR){memcpy(&msg[k]," " WORD_RRR,STR_LEN(" " WORD_RRR));k+=STR_LEN(" " WORD_RRR);}else if(nrpt==NONSTD_RR73){memcpy(&msg[k]," " WORD_RR73,STR_LEN(" " WORD_RR73));k+=STR_LEN(" " WORD_RR73);}else if(nrpt==NONSTD_73){memcpy(&msg[k]," " WORD_73,STR_LEN(" " WORD_73));k+=STR_LEN(" " WORD_73);} k-=0;/* note: leading space already added between */}
    else{memcpy(msg,WORD_CQ_SP,STR_LEN(WORD_CQ_SP));k=STR_LEN(WORD_CQ_SP);for(int i=0;i<L2;i++)msg[k++]=call_2[i];}
    /* fix: for icq==0 the join needs a space between calls (added above) */}
  else if(i3==I3_EU_VHF){int p=0;int n12=(int)rb(c77,&p,HASH12_BITS),n22=(int)rb(c77,&p,HASH22_BITS),ir=(int)rb(c77,&p,1),irpt=(int)rb(c77,&p,VHF_REPORT_BITS),iserial=(int)rb(c77,&p,VHF_SERIAL_BITS),ig=(int)rb(c77,&p,GRID6_BITS);
    if(ig<0||ig>MAXGRID6-1){*success=0;return;}hash12(ctx,n12,call_1);if(*myset&&n12==*hmy12){blank(call_1,CALL13LEN);int L=lentrim(mycall13,CALL13LEN);call_1[0]='<';for(int i=0;i<L;i++)call_1[1+i]=mycall13[i];call_1[1+L]='>';}
    hash22(ctx,n22,call_2);int nrs=VHF_REPORT_BASE+irpt;char cex[VHF_EXCH_LEN];cex[0]='0'+(nrs/DIGIT_BASE)%DIGIT_BASE;cex[1]='0'+nrs%DIGIT_BASE;digits4(&cex[2],iserial);
    if(!to_grid6(ig,grid6))*success=0;int L1=lentrim(call_1,CALL13LEN),L2=lentrim(call_2,CALL13LEN);int k=0;blank(msg,MSGLEN);for(int i=0;i<L1;i++)msg[k++]=call_1[i];msg[k++]=' ';for(int i=0;i<L2;i++)msg[k++]=call_2[i];msg[k++]=' ';if(ir==1){msg[k++]='R';msg[k++]=' ';}for(int i=0;i<VHF_EXCH_LEN;i++)msg[k++]=cex[i];msg[k++]=' ';for(int i=0;i<GRID6LEN;i++)msg[k++]=grid6[i];}
  else if(i3>I3_LAST){*success=0;}
  if(!memcmp(msg,BAD_CQ,STR_LEN(BAD_CQ)))*success=0;
}

/* ---- entry points used by the C callers ---- */
void save_hash_call_w(char*c13,int*n10,int*n12,int*n22,void*ctx){ char b[CALL13LEN];memcpy(b,c13,CALL13LEN);save_hash_call(ctx,b,n10,n12,n22); }
void split77_w(char*msg,int*nwords,int*nw,char*w){ split77(msg,nwords,nw,w); }
void pack77_w(char*msg,int*i3,int*n3,char*c77,void*ctx){ char m[MSGLEN];memcpy(m,msg,MSGLEN);pack77(ctx,m,i3,n3,c77); }
/* nrx: 1 = unpacking a received message, 0 = one about to be sent */
void unpack77_w(char*c77,int nrx,char*msg,int*success,void*ctx){ unpack77(ctx,c77,nrx,msg,success); }
/* is this a valid received message? Safe to call from several threads. */
int unpack77_check(char*c77,void*ctx){
  char msg[MSGLEN];int ok=0;check_only=1;unpack77(ctx,c77,1,msg,&ok);check_only=0;return ok;}
