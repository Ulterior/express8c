/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* Port of WSJT-X stdcall.
 * Determines whether a 12-char callsign is a "standard" callsign.
 * std is 1 if it is and 0 if not. */
#include <stddef.h>
#include "../ft8_constants.h"

static int is_digit(char c){ return c>='0' && c<='9'; }
static int is_letter(char c){ return c>='A' && c<='Z'; }

void stdcall(char *callsign, int *std, size_t len){
    (void)len;
    int n=CALLLEN; while(n>0 && callsign[n-1]==' ') n--;     /* length without padding */
    int i, iarea;
    for(i=n; i>=2; i--){ if(is_digit(callsign[i-1])) break; }
    if(i<2) i=1;                                         /* loop fell through */
    iarea=i;                                             /* right-most digit  */
    int npdig=0, nplet=0;
    for(i=1;i<=iarea-1;i++){
        if(is_digit(callsign[i-1]))  npdig++;
        if(is_letter(callsign[i-1])) nplet++;
    }
    int nslet=0;
    for(i=iarea+1;i<=n;i++) if(is_letter(callsign[i-1])) nslet++;
    int s=1;
    if(iarea<CALL_AREA_MIN || iarea>CALL_AREA_MAX || nplet==0 || npdig>=iarea-1 || nslet>CALL_SUFFIX_MAX) s=0;
    *std=s;
}
