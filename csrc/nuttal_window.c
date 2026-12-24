/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
#include <math.h>
/* Nuttall window of n points; port of WSJT-X nuttal_window. */
void nuttal_window(float *win, int *np) {
    int n = *np;
    float pi = 4.0f * atanf(1.0f);
    float a0 = 0.3635819f, a1 = -0.4891775f, a2 = 0.1365995f, a3 = -0.0106411f;
    for (int i = 1; i <= n; i++) {
        win[i-1] = a0
            + a1 * cosf(2*pi*(i-1)/n)
            + a2 * cosf(4*pi*(i-1)/n)
            + a3 * cosf(6*pi*(i-1)/n);
    }
}
