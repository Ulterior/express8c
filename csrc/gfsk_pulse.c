/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
#include <math.h>
#include "../ft8_constants.h"
/* GFSK pulse shape; port of WSJT-X gfsk_pulse. */
float gfsk_pulse(float *b, float *t) {
    float pi = (float)PI;
    float c = pi * sqrtf(2.0f / logf(2.0f));
    return 0.5f * (erff(c * *b * (*t + 0.5f)) - erff(c * *b * (*t - 0.5f)));
}
