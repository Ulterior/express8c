/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* Offset of a peak from three points, by a parabola; port of WSJT-X peakup. */
void peakup(float *ym, float *y0, float *yp, float *dx) {
    float b = (*yp - *ym) / 2.0f;
    float c = (*yp + *ym - 2.0f * *y0) / 2.0f;
    *dx = -b / (2.0f * c);
}
