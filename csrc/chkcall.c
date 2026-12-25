/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
#include <stddef.h>
#include "../ft8_constants.h"
/* Validate a (possibly compound) callsign; port of WSJT-X chkcall. w has 13
 * characters and bc, the base call, 6. Both are padded with spaces and do not end
 * with a NUL. */
static int len_trim(const char *s, int n){ int i=n; while(i>0 && s[i-1]==' ') i--; return i; }
static int idx1(const char *s, int n, char ch){ for(int i=0;i<n;i++) if(s[i]==ch) return i+1; return 0; }
static int isletter(char c){ return c>='A' && c<='Z'; }
static int isdig(char c){ return c>='0' && c<='9'; }

void chkcall(char *w, char *bc, int *cok, size_t w_len, size_t bc_len) {
    (void)bc_len;
    int nw = (int)w_len;   /* CALL13LEN */
    *cok = 1;
    for (int i = 0; i < BASECALL_LEN; i++) bc[i] = w[i];        /* bc = w(1:6) */
    int n1 = len_trim(w, nw);
    if (n1 > CALL11LEN) goto L100;
    if (idx1(w,nw,'.') >= 1) goto L100;
    if (idx1(w,nw,'+') >= 1) goto L100;
    if (idx1(w,nw,'-') >= 1) goto L100;
    if (idx1(w,nw,'?') >= 1) goto L100;
    if (n1 > BASECALL_LEN && idx1(w,nw,'/') <= 0) goto L100;
    int i0 = idx1(w,nw,'/');
    { int m = (i0-1 > n1-i0) ? i0-1 : n1-i0; if (m > BASECALL_LEN) goto L100; }
    if (i0 >= 2 && i0 <= n1-1) {
        for (int k = 0; k < BASECALL_LEN; k++) bc[k] = ' ';
        if (i0-1 <= n1-i0) {                          /* bc = w(i0+1:n1)//'   ' */
            int len = n1 - i0;
            for (int k = 0; k < len && k < BASECALL_LEN; k++) bc[k] = w[(i0+1)-1+k];
        } else {                                      /* bc = w(1:i0-1)//'   ' */
            int len = i0 - 1;
            for (int k = 0; k < len && k < BASECALL_LEN; k++) bc[k] = w[k];
        }
    }
    int nbc = len_trim(bc, BASECALL_LEN);
    if (nbc > BASECALL_LEN) goto L100;
    if (!isletter(bc[0]) && !isletter(bc[1])) goto L100;
    if (bc[0] == 'Q') {                               /* allow QU1RK placeholder */
        const char *q = PLACEHOLDER_CALL; int eq = 1;
        for (int k = 0; k < STR_LEN(PLACEHOLDER_CALL); k++) if (bc[k] != q[k]) { eq = 0; break; }
        if (!eq) goto L100;
    }
    int i1 = 0;
    if (isdig(bc[CALL_AREA_MIN-1])) i1 = CALL_AREA_MIN;
    if (isdig(bc[CALL_AREA_MAX-1])) i1 = CALL_AREA_MAX;
    if (i1 == 0) goto L100;
    if (i1 == nbc) goto L100;
    { int n = 0;
      for (int i = i1+1; i <= nbc; i++) { char cc = bc[i-1]; if (cc < 'A' || cc > 'Z') goto L100; n++; }
      if (n >= 1 && n <= CALL_SUFFIX_MAX) goto L200;
    }
L100: *cok = 0;
L200: return;
}
