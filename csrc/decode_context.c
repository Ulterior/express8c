/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* decode_context.c -- the state of one decoder or encoder: working memory, the
 * messages found so far and the callsign tables. The ctx_* functions return
 * pointers into it. Constant tables are in tables.c.
 *
 * Text has a fixed width, is padded with spaces and does not end with a NUL. */
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <pthread.h>
#include "../ft8_constants.h"

#include "state.h"
#include "fft.h"

extern float gfsk_pulse(float *b, float *t);

typedef struct decode_context {
    int nsps;

    signed char *enc_gen;        /* 83 x 91, column-major */
    float       *genwave_ctab;   /* 65536 complex, made when first used */
    float       *genwave_pulse;  /* 3*nsps floats, the same */
    ft8_state   *state;          /* the same; the encoder never needs it */

    /* ft8b helper */
    int mcq[AP_CALL_BITS],mcqru[AP_CALL_BITS],mcqfd[AP_CALL_BITS],mcqtest[AP_CALL_BITS],mcqww[AP_CALL_BITS], mrrr[AP_END_BITS],m73[AP_END_BITS],mrr73[AP_END_BITS],mrr73r[AP_END_BITS];

    /* ft8_decode helper */
    signed char itone_save[NSYMBOLS*MAXDECODES];
    float f1_save[MAXDECODES], xdt_save[MAXDECODES];
    int   lsubtracted[MAXDECODES];
    char  allmessages[MAXDECODES*MSGLEN];
    int   ndec_early;

    /* packjt77 common */
    char *calls10, *calls12, *calls22, *recent_calls; /* CALL13LEN characters each */
    int  *ihash22;               /* MAXHASH hashes */
    char  mycall13[CALL13LEN], dxcall13[CALL13LEN], dxbase[BASECALL_LEN];
    int   nzhash, n28a, n28b;

    /* unpack77 common */
    char  mycall13_0[CALL13LEN], dxcall13_0[CALL13LEN];
    int   mycall13_set, dxcall13_set;
    int   hashmy10, hashmy12, hashmy22, hashdx10, hashdx12, hashdx22;

} decode_context;

/* ======================= accessors ======================= */
#define ACC(name, expr) void *name(void *p){ decode_context *c=(decode_context*)p; return (void*)(expr); }
ACC(ctx_enc_gen,             c->enc_gen)
ACC(ctx_ft8b_mcq,            c->mcq)
ACC(ctx_ft8b_mcqru,          c->mcqru)
ACC(ctx_ft8b_mcqfd,          c->mcqfd)
ACC(ctx_ft8b_mcqtest,        c->mcqtest)
ACC(ctx_ft8b_mcqww,          c->mcqww)
ACC(ctx_ft8b_mrrr,           c->mrrr)
ACC(ctx_ft8b_m73,            c->m73)
ACC(ctx_ft8b_mrr73,          c->mrr73)
ACC(ctx_ft8b_mrr73r,         c->mrr73r)
ACC(ctx_pjt_mycall13,        c->mycall13)
ACC(ctx_pjt_dxcall13,        c->dxcall13)
ACC(ctx_fd_itone_save,       c->itone_save)
ACC(ctx_fd_f1_save,          c->f1_save)
ACC(ctx_fd_lsubtracted,      c->lsubtracted)
ACC(ctx_fd_allmessages,      c->allmessages)
ACC(ctx_fd_xdt_save,         c->xdt_save)
ACC(ctx_fd_ndec_early,       &c->ndec_early)
ACC(ctx_pj_calls10,          c->calls10)
ACC(ctx_pj_calls12,          c->calls12)
ACC(ctx_pj_calls22,          c->calls22)
ACC(ctx_pj_ihash22,          c->ihash22)
ACC(ctx_pj_nzhash,           &c->nzhash)
ACC(ctx_pj_recent_calls,     c->recent_calls)
ACC(ctx_pj_dxbase,           c->dxbase)
ACC(ctx_pj_n28a,             &c->n28a)
ACC(ctx_pj_n28b,             &c->n28b)
ACC(ctx_up_mycall13_0,       c->mycall13_0)
ACC(ctx_up_dxcall13_0,       c->dxcall13_0)
ACC(ctx_up_mycall13_set,     &c->mycall13_set)
ACC(ctx_up_dxcall13_set,     &c->dxcall13_set)
ACC(ctx_up_hashmy10,         &c->hashmy10)
ACC(ctx_up_hashmy12,         &c->hashmy12)
ACC(ctx_up_hashmy22,         &c->hashmy22)
ACC(ctx_up_hashdx10,         &c->hashdx10)
ACC(ctx_up_hashdx12,         &c->hashdx12)
ACC(ctx_up_hashdx22,         &c->hashdx22)
#undef ACC

/* returns the value itself, not a pointer */
int ctx_nsps(void *p){ return ((decode_context*)p)->nsps; }

/* ======================= table initializers ======================= */

static const char *G_TAB[LDPC_M] = {   /* the parity rows of the generator */
"8329ce11bf31eaf509f27fc","761c264e25c259335493132","dc265902fb277c6410a1bdc",
"1b3f417858cd2dd33ec7f62","09fda4fee04195fd034783a","077cccc11b8873ed5c3d48a",
"29b62afe3ca036f4fe1a9da","6054faf5f35d96d3b0c8c3e","e20798e4310eed27884ae90",
"775c9c08e80e26ddae56318","b0b811028c2bf997213487c","18a0c9231fc60adf5c5ea32",
"76471e8302a0721e01b12b8","ffbccb80ca8341fafb47b2e","66a72a158f9325a2bf67170",
"c4243689fe85b1c51363a18","0dff739414d1a1b34b1c270","15b48830636c8b99894972e",
"29a89c0d3de81d665489b0e","4f126f37fa51cbe61bd6b94","99c47239d0d97d3c84e0940",
"1919b75119765621bb4f1e8","09db12d731faee0b86df6b8","488fc33df43fbdeea4eafb4",
"827423ee40b675f756eb5fe","abe197c484cb74757144a9a","2b500e4bc0ec5a6d2bdbdd0",
"c474aa53d70218761669360","8eba1a13db3390bd6718cec","753844673a27782cc42012e",
"06ff83a145c37035a5c1268","3b37417858cc2dd33ec3f62","9a4a5a28ee17ca9c324842c",
"bc29f465309c977e89610a4","2663ae6ddf8b5ce2bb29488","46f231efe457034c1814418",
"3fb2ce85abe9b0c72e06fbe","de87481f282c153971a0a2e","fcd7ccf23c69fa99bba1412",
"f0261447e9490ca8e474cec","4410115818196f95cdd7012","088fc31df4bfbde2a4eafb4",
"b8fef1b6307729fb0a078c0","5afea7acccb77bbc9d99a90","49a7016ac653f65ecdc9076",
"1944d085be4e7da8d6cc7d0","251f62adc4032f0ee714002","56471f8702a0721e00b12b8",
"2b8e4923f2dd51e2d537fa0","6b550a40a66f4755de95c26","a18ad28d4e27fe92a4f6c84",
"10c2e586388cb82a3d80758","ef34a41817ee02133db2eb0","7e9c0c54325a9c15836e000",
"3693e572d1fde4cdf079e86","bfb2cec5abe1b0c72e07fbe","7ee18230c583cccc57d4b08",
"a066cb2fedafc9f52664126","bb23725abc47cc5f4cc4cd2","ded9dba3bee40c59b5609b4",
"d9a7016ac653e6decdc9036","9ad46aed5f707f280ab5fc4","e5921c77822587316d7d3c2",
"4f14da8242a8b86dca73352","8b8b507ad467d4441df770e","22831c9cf1169467ad04b68",
"213b838fe2ae54c38ee7180","5d926b6dd71f085181a4e12","66ab79d4b29ee6e69509e56",
"958148682d748a38dd68baa","b8ce020cf069c32a723ab14","f4331d6d461607e95752746",
"6da23ba424b9596133cf9c8","a636bcbc7b30c5fbeae67fe","5cb0d86a07df654a9089a20",
"f11f106848780fc9ecdd80a","1fbb5364fb8d2c9d730d5ba","fcb86bc70a50c9d02a5d034",
"a534433029eac15f322e34c","c989d9c7c3d3b8c55d75130","7bb38b2f0186d46643ae962",
"2644ebadeb44b9467d1f42c","608cc857594bfbb55d69600"};

static int hexval(char ch){
    if(ch>='0'&&ch<='9') return ch-'0';
    if(ch>='a'&&ch<='f') return DIGIT_BASE+ch-'a';
    if(ch>='A'&&ch<='F') return DIGIT_BASE+ch-'A';
    return 0;
}

/* init_encode174_91_gen: gen(M=83,K=91) col-major from the hex g table */
static void init_gen_from_g(signed char *gen){
    for(int t=0;t<LDPC_M*LDPC_K;t++) gen[t]=0;
    for(int i=1;i<=LDPC_M;i++){
        for(int j=1;j<=GEN_DIGITS;j++){
            int istr=hexval(G_TAB[i-1][j-1]);
            int ibmax=(j==GEN_DIGITS)?GEN_LAST_BITS:HEX_BITS;
            for(int jj=1;jj<=ibmax;jj++){
                int icol=(j-1)*HEX_BITS+jj;
                if( (istr>>(HEX_BITS-jj)) & 1 ) gen[(i-1)+(icol-1)*LDPC_M]=1;
            }
        }
    }
}

/* the codeword of each single message bit: gen(K=91,N=174), column-major. The
 * code is systematic, so row i is bit i itself and column i of the parity table. */
static void init_osd_gen(const signed char *enc_gen, signed char *osd_gen){
    for(int i=0;i<LDPC_K;i++) for(int j=0;j<LDPC_N;j++) osd_gen[i+j*LDPC_K] = j<LDPC_K ? i==j : enc_gen[(j-LDPC_K)+i*LDPC_M];
}

static int nint_pos(float v){ return v>=0.0f ? (int)floorf(v+0.5f) : (int)ceilf(v-0.5f); }

/* Tables of the waveform generator. The decoder does not use them, so they are
 * made on first use. */
void *ctx_genwave_ctab(void *p){
    decode_context *c=p;
    if(!c->genwave_ctab){
        float twopi=(float)TWO_PI, *t=ft8_alloc(sizeof(float)*2*NTAB);
        for(int i=0;i<NTAB;i++){ float phi=(float)i*twopi/(float)NTAB; t[2*i]=cosf(phi); t[2*i+1]=sinf(phi); }
        c->genwave_ctab=t;
    }
    return c->genwave_ctab;
}
void *ctx_genwave_pulse(void *p){
    decode_context *c=p;
    if(!c->genwave_pulse){
        int nsps=c->nsps; float bt=GFSK_BT, *t=ft8_alloc(sizeof(float)*PULSE_SYMBOLS*nsps);
        for(int i=1;i<=PULSE_SYMBOLS*nsps;i++){ float tt=((float)i-PULSE_SYMBOLS/2.0f*(float)nsps)/(float)nsps; t[i-1]=gfsk_pulse(&bt,&tt); }
        c->genwave_pulse=t;
    }
    return c->genwave_pulse;
}
ft8_state *ctx_state(void *p){
    decode_context *c=p;
    if(!c->state){ c->state=ft8_alloc(sizeof(ft8_state)); state_alloc(c->state); }
    return c->state;
}

/* ======================= helpers init ======================= */

static void init_ft8b_helper(decode_context *c){
    static const int mcq[AP_CALL_BITS]    ={0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,0};
    static const int mcqru[AP_CALL_BITS]  ={0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,1,1,1,1,0,0,1,1,0,0};
    static const int mcqfd[AP_CALL_BITS]  ={0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,0,1,0,0,1,0,0,0,1,0};
    static const int mcqtest[AP_CALL_BITS]={0,0,0,0,0,0,0,0,0,1,1,0,0,0,0,1,0,1,0,1,1,1,1,1,1,0,0,1,0};
    static const int mcqww[AP_CALL_BITS]  ={0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,1,0,0,1,1,0,1,1,1,1,0};
    static const int mrrr[AP_END_BITS]   ={0,1,1,1,1,1,1,0,1,0,0,1,0,0,1,0,0,0,1};
    static const int m73[AP_END_BITS]    ={0,1,1,1,1,1,1,0,1,0,0,1,0,1,0,0,0,0,1};
    static const int mrr73[AP_END_BITS]  ={0,1,1,1,1,1,1,0,0,1,1,1,0,1,0,1,0,0,1};   /* as the locator RR73 */
    static const int mrr73r[AP_END_BITS] ={0,1,1,1,1,1,1,0,1,0,0,1,0,0,1,1,0,0,1};   /* as a report */
    /* as signs: bit 0 -> -1, bit 1 -> +1 */
    for(int i=0;i<AP_CALL_BITS;i++){ c->mcq[i]=2*mcq[i]-1; c->mcqru[i]=2*mcqru[i]-1; c->mcqfd[i]=2*mcqfd[i]-1; c->mcqtest[i]=2*mcqtest[i]-1; c->mcqww[i]=2*mcqww[i]-1; }
    for(int i=0;i<AP_END_BITS;i++){ c->mrrr[i]=2*mrrr[i]-1; c->m73[i]=2*m73[i]-1; c->mrr73[i]=2*mrr73[i]-1; c->mrr73r[i]=2*mrr73r[i]-1; }
}

static void init_ft8_decode_helper(decode_context *c){
    memset(c->itone_save,0,sizeof c->itone_save); memset(c->f1_save,0,sizeof c->f1_save);
    memset(c->xdt_save,0,sizeof c->xdt_save); memset(c->lsubtracted,0,sizeof c->lsubtracted);
    memset(c->allmessages,' ',sizeof c->allmessages);
    c->ndec_early=0;
}

static void init_packjt77_common(decode_context *c){
    memset(c->calls10,' ',HASH10_SIZE*CALL13LEN);
    memset(c->calls12,' ',HASH12_SIZE*CALL13LEN);
    memset(c->calls22,' ',MAXHASH*CALL13LEN);
    memset(c->recent_calls,' ',MAXRECENT*CALL13LEN);
    for(int i=0;i<MAXHASH;i++) c->ihash22[i]=-1;
    memset(c->mycall13,' ',CALL13LEN);
    memset(c->dxcall13,' ',CALL13LEN);
    memset(c->dxbase,' ',BASECALL_LEN);
    c->nzhash=0; c->n28a=0; c->n28b=0;
}

static void init_unpack77_common(decode_context *c){
    c->dxcall13_set=0; c->mycall13_set=0;
    memset(c->mycall13_0,' ',CALL13LEN);
    memset(c->dxcall13_0,' ',CALL13LEN);
}

static void alloc_context(decode_context *c){
    c->enc_gen       = malloc(LDPC_M*LDPC_K);
    c->genwave_ctab  = NULL; c->genwave_pulse = NULL; c->state = NULL;
    c->calls10=malloc(HASH10_SIZE*CALL13LEN); c->calls12=malloc(HASH12_SIZE*CALL13LEN);
    c->calls22=malloc(MAXHASH*CALL13LEN); c->recent_calls=malloc(MAXRECENT*CALL13LEN);
    c->ihash22=malloc(sizeof(int)*MAXHASH);
    init_gen_from_g(c->enc_gen);
}

/* what all contexts share is made by the first one */
static void init_shared(decode_context *c){
    static pthread_mutex_t mu=PTHREAD_MUTEX_INITIALIZER; static int done=0;
    pthread_mutex_lock(&mu);
    if(!done){
        signed char *gen=malloc(LDPC_K*LDPC_N); if(!gen) abort();
        init_osd_gen(c->enc_gen,gen); ft8_tables_init(gen); free(gen);
        ft8_kernels_init();
        done=1;
    }
    pthread_mutex_unlock(&mu);
}

/* ======================= hash-table persistence ======================= *
 * FT8 resolves the hashed callsigns (<...>) heard in one 15 s period using
 * full callsigns heard in the clear in earlier periods. Our CLI uses a fresh
 * context per file, so cross-period hashes never resolve. These two helpers
 * serialize the packjt77 hash tables to a small text sidecar so a persistent
 * table can survive across runs (or across streamed windows).
 *
 * Format (v1), one entry per line, trailing blanks trimmed:
 *   22 <ihash22> <callsign>     (in recency order, newest first == nzhash list)
 *   10 <n10>     <callsign>     (calls10 slot)
 *   12 <n12>     <callsign>     (calls12 slot)
 */
static int trim13(const char *e, char *out /* CALL13LEN+1 */){
    int L=CALL13LEN; while(L>0 && e[L-1]==' ') L--;
    memcpy(out,e,L); out[L]=0; return L;
}

/* Buffer variants of the hash-table export/import.
 *
 * The file versions below are now thin wrappers over these. They let a
 * program that embeds the decoder keep the table without touching the
 * filesystem.
 *
 * The format is the same "kind idx call" lines the file version writes.
 *
 * Returns the number of bytes the table needs (excluding the NUL). If that is
 * >= cap the output was truncated, so callers should size from the return value
 * and call again. */
/* How many 22-bit callsign hashes the table holds. The 10/12-bit tables are
 * fixed-size lookups; nzhash is the one that grows as callsigns are heard. */
int hash_table_count(void *p){ return ((decode_context*)p)->nzhash; }

size_t export_hash_table_buf(void *p, char *out, size_t cap){
    decode_context *c=(decode_context*)p;
    size_t o=0;
    #define EMIT(...) do{ int _n=snprintf(out?out+ (o<cap?o:cap) :NULL, \
                             (out&&o<cap)?cap-o:0, __VA_ARGS__); \
                          if(_n>0) o+=(size_t)_n; }while(0)
    EMIT(HASH_FILE_HEADER);
    for(int i=0;i<c->nzhash;i++){
        char t[CALL13LEN+1]; if(trim13(&c->calls22[i*CALL13LEN],t)>0) EMIT(TO_STR(HASH22_BITS) HASH_FILE_ROW,c->ihash22[i],t);
    }
    for(int a=0;a<HASH10_SIZE;a++){ char t[CALL13LEN+1]; if(trim13(&c->calls10[a*CALL13LEN],t)>0) EMIT(TO_STR(HASH10_BITS) HASH_FILE_ROW,a,t); }
    for(int b=0;b<HASH12_SIZE;b++){ char t[CALL13LEN+1]; if(trim13(&c->calls12[b*CALL13LEN],t)>0) EMIT(TO_STR(HASH12_BITS) HASH_FILE_ROW,b,t); }
    #undef EMIT
    if(out&&cap) out[o<cap?o:cap-1]='\0';
    return o;
}

int import_hash_table_buf(void *p, const char *buf, size_t len){
    decode_context *c=(decode_context*)p;
    if(!buf||!len) return 0;
    int nz=0, loaded=0;
    const char *q=buf, *end=buf+len;
    char line[HASH_LINE_LEN];
    while(q<end){
        const char *nl=memchr(q,'\n',(size_t)(end-q));
        size_t L=nl?(size_t)(nl-q):(size_t)(end-q);
        if(L>=sizeof line) L=sizeof line-1;
        memcpy(line,q,L); line[L]='\0';
        q = nl ? nl+1 : end;
        if(line[0]==HASH_FILE_COMMENT||line[0]=='\0') continue;
        int kind,idx; char call[HASH_WORD_LEN];
        if(sscanf(line,HASH_FILE_SCAN,&kind,&idx,call)!=HASH_FILE_FIELDS) continue;
        int n=(int)strlen(call); if(n>CALL13LEN)n=CALL13LEN; if(n<=0) continue;
        if(kind==HASH22_BITS){
            if(nz<MAXHASH){ c->ihash22[nz]=idx; memset(&c->calls22[nz*CALL13LEN],' ',CALL13LEN);
                            memcpy(&c->calls22[nz*CALL13LEN],call,n); nz++; loaded++; }
        } else if(kind==HASH10_BITS){
            if(idx>=0&&idx<HASH10_SIZE){ memset(&c->calls10[idx*CALL13LEN],' ',CALL13LEN);
                                  memcpy(&c->calls10[idx*CALL13LEN],call,n); loaded++; }
        } else if(kind==HASH12_BITS){
            if(idx>=0&&idx<HASH12_SIZE){ memset(&c->calls12[idx*CALL13LEN],' ',CALL13LEN);
                                  memcpy(&c->calls12[idx*CALL13LEN],call,n); loaded++; }
        }
    }
    c->nzhash=nz;
    return loaded;
}

/* Returns 0, or -1 if the file could not be written. */
int export_hash_table(void *p, const char *path){
    decode_context *c=(decode_context*)p;
    FILE *f=fopen(path,"w"); if(!f) return -1;
    fprintf(f,HASH_FILE_HEADER);
    for(int i=0;i<c->nzhash;i++){
        char t[CALL13LEN+1]; if(trim13(&c->calls22[i*CALL13LEN],t)>0) fprintf(f,TO_STR(HASH22_BITS) HASH_FILE_ROW,c->ihash22[i],t);
    }
    for(int a=0;a<HASH10_SIZE;a++){ char t[CALL13LEN+1]; if(trim13(&c->calls10[a*CALL13LEN],t)>0) fprintf(f,TO_STR(HASH10_BITS) HASH_FILE_ROW,a,t); }
    for(int b=0;b<HASH12_SIZE;b++){ char t[CALL13LEN+1]; if(trim13(&c->calls12[b*CALL13LEN],t)>0) fprintf(f,TO_STR(HASH12_BITS) HASH_FILE_ROW,b,t); }
    int bad=ferror(f);
    return (fclose(f)!=0 || bad) ? -1 : 0;
}

/* Load a sidecar into a (freshly-initialized, blank) context. Safe if absent. */
int import_hash_table(void *p, const char *path){
    decode_context *c=(decode_context*)p;
    FILE *f=fopen(path,"r"); if(!f) return 0;
    char line[HASH_LINE_LEN]; int nz=0, loaded=0;
    while(fgets(line,sizeof line,f)){
        if(line[0]==HASH_FILE_COMMENT) continue;
        int kind,idx; char call[HASH_WORD_LEN];
        if(sscanf(line,HASH_FILE_SCAN,&kind,&idx,call)!=HASH_FILE_FIELDS) continue;
        int L=(int)strlen(call); if(L>CALL13LEN)L=CALL13LEN; if(L<=0) continue;
        if(kind==HASH22_BITS){
            if(nz<MAXHASH){ c->ihash22[nz]=idx; memset(&c->calls22[nz*CALL13LEN],' ',CALL13LEN);
                            memcpy(&c->calls22[nz*CALL13LEN],call,L); nz++; loaded++; }
        } else if(kind==HASH10_BITS){
            if(idx>=0&&idx<HASH10_SIZE){ memset(&c->calls10[idx*CALL13LEN],' ',CALL13LEN);
                                  memcpy(&c->calls10[idx*CALL13LEN],call,L); loaded++; }
        } else if(kind==HASH12_BITS){
            if(idx>=0&&idx<HASH12_SIZE){ memset(&c->calls12[idx*CALL13LEN],' ',CALL13LEN);
                                  memcpy(&c->calls12[idx*CALL13LEN],call,L); loaded++; }
        }
    }
    c->nzhash=nz;
    fclose(f);
    return loaded;
}

/* ======================= create and destroy ======================= */

void new_decode_context(void **ctx_out, float *fsample){
    decode_context *c = calloc(1, sizeof *c);
    int nsps = nint_pos(*fsample/FT8_BAUD);
    if(*fsample <= 0.0f) nsps = NSPS;
    c->nsps = nsps;
    alloc_context(c);
    init_shared(c);
    init_ft8b_helper(c);
    init_ft8_decode_helper(c);
    init_packjt77_common(c);
    init_unpack77_common(c);
    *ctx_out = c;
}

void reset_decode_context(void **ctx_in){
    decode_context *c = (decode_context*)(*ctx_in);
    init_ft8b_helper(c);
    init_ft8_decode_helper(c);
    init_packjt77_common(c);
    init_unpack77_common(c);
}

void destroy_decode_context(void **ctx_in){
    decode_context *c = (decode_context*)(*ctx_in);
    if(!c) return;
    free(c->enc_gen);
    if(c->genwave_ctab) ft8_free(c->genwave_ctab);
    if(c->genwave_pulse) ft8_free(c->genwave_pulse);
    if(c->state){ state_free(c->state); ft8_free(c->state); }
    free(c->calls10); free(c->calls12); free(c->calls22); free(c->recent_calls);
    free(c->ihash22);
    free(c);
    *ctx_in = NULL;
}
