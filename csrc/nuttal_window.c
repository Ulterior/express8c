/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
#include <math.h>
#include "../ft8_constants.h"
/* Nuttall window of n points; port of WSJT-X nuttal_window. */
void nuttal_window(float *win, int *np) {
    int n = *np;
    float pi = (float)PI;
    float a0 = NUTTALL_A0, a1 = NUTTALL_A1, a2 = NUTTALL_A2, a3 = NUTTALL_A3;
    for (int i = 1; i <= n; i++) {
        win[i-1] = a0
            + a1 * cosf(2*pi*(i-1)/n)
            + a2 * cosf(4*pi*(i-1)/n)
            + a3 * cosf(6*pi*(i-1)/n);
    }
}
