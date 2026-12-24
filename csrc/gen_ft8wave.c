/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
#include <math.h>
#include <stdlib.h>
#include "../ft8_constants.h"
/* The GFSK waveform of the 79 symbols; port of WSJT-X gen_ft8wave. */
extern void *ctx_genwave_ctab(void *);   /* 65536 complex */
extern void *ctx_genwave_pulse(void *);  /* 3*nsps floats, 1-based */
void synth_ft8wave(int *itone, int *nsymp, int *nspsp, float *btp, float *fsamplep,
                  float *f0p, float *cwave, float *wave, int *icmplxp, int *nwavep, void *ctx) {
    int nsym=*nsymp, nsps=*nspsp, icmplx=*icmplxp, nwave=*nwavep;
    float fsample=*fsamplep, f0=*f0p;
    const float *ctab  = (const float *)ctx_genwave_ctab(ctx);   /* ctab[2*i],[2*i+1] */
    const float *pulse = (const float *)ctx_genwave_pulse(ctx);  /* pulse[m]=pulse(m+1) */
    float hmod=1.0f, dt=1.0f/fsample, twopi=8.0f*atanf(1.0f);
    float dphi_peak=twopi*hmod/(float)nsps;
    int ndphi=(nsym+PULSE_SYMBOLS-1)*nsps;
    float *dphi=malloc(sizeof(float)*ndphi);
    /* Each symbol's pulse spans 3 symbol periods, so sample m is first touched by
     * symbol j=1 (m < 3*nsps) or by the symbol whose span it ends -- the last
     * nsps samples of each span. Those first touches store 0.0f + term, which
     * is exactly what zero-filling dphi and then adding computed (including the
     * sign of a zero term), so the 600 KB zero-fill per call is gone with no
     * change in any bit. Every sample of dphi is covered: j=nsym reaches
     * (nsym+2)*nsps = ndphi. */
    for (int j=1;j<=nsym;j++){
        int ib=(j-1)*nsps;
        float tone=(float)itone[j-1];
        int m=0;
        if (j>1) for (;m<(PULSE_SYMBOLS-1)*nsps;m++) dphi[ib+m] += dphi_peak*pulse[m]*tone;
        for (;m<PULSE_SYMBOLS*nsps;m++) dphi[ib+m] = 0.0f + dphi_peak*pulse[m]*tone;
    }
    for (int m=0;m<(PULSE_SYMBOLS-1)*nsps;m++) dphi[m]        += dphi_peak*(float)itone[0]*pulse[nsps+m];
    for (int m=0;m<(PULSE_SYMBOLS-1)*nsps;m++) dphi[nsym*nsps+m] += dphi_peak*(float)itone[nsym-1]*pulse[m];
    float phi=0.0f;
    for (int m=0;m<ndphi;m++) dphi[m] = dphi[m] + twopi*f0*dt;
    /* The synthesis loop below runs exactly nwave iterations (j = nsps ..
     * nsps+nwave-1, k = 1..nwave) and writes every element of wave/cwave, so
     * pre-zeroing them is dead: 12% of this function's time at nwave=151680.
     * The ramp only scales elements the loop already wrote. */
    int k=0;
    for (int j=nsps;j<=nsps+nwave-1;j++){
        k++;
        if (icmplx==0){ wave[k-1]=sinf(phi); }
        else { int i=(int)(phi*(float)NTAB/twopi); cwave[2*(k-1)]=ctab[2*i]; cwave[2*(k-1)+1]=ctab[2*i+1]; }
        /* Was fmodf(phi+dphi[j], twopi): one libm call per output sample, which
         * measured at 28% of subtractft8's time (151680 calls per subtraction).
         *
         * Bit-exact replacement. phi is always in [0,twopi) and dphi[j] >= 0 and
         * < twopi -- it is twopi*f0/fsample (<= ~2.1 rad at the top of the FT8
         * band) plus at most three overlapping GFSK pulse terms of
         * dphi_peak*7*pulse each (~0.07 rad total), so the sum is < 2*twopi.
         * For x in [y,2y) fmod(x,y) is exactly x-y, and by Sterbenz's lemma that
         * subtraction is exact in floating point, so the conditional reproduces
         * fmodf bit for bit. The loop (rather than a single if) costs nothing and
         * keeps this correct should dphi ever exceed twopi. */
        float t = phi + dphi[j];
        while (t >= twopi) t -= twopi;
        phi = t;
    }
    int nramp=(int)floorf(nsps/(float)RAMP_FRACTION+0.5f);   /* rounded */
    if (icmplx==0){
        for (int i=0;i<nramp;i++){ float f=(1.0f-cosf(twopi*i/(2.0f*nramp)))/2.0f; wave[i]*=f; }
        int k1=nsym*nsps-nramp+1;
        for (int i=0;i<nramp;i++){ float f=(1.0f+cosf(twopi*i/(2.0f*nramp)))/2.0f; wave[(k1-1)+i]*=f; }
    } else {
        for (int i=0;i<nramp;i++){ float f=(1.0f-cosf(twopi*i/(2.0f*nramp)))/2.0f; cwave[2*i]*=f; cwave[2*i+1]*=f; }
        int k1=nsym*nsps-nramp+1;
        for (int i=0;i<nramp;i++){ float f=(1.0f+cosf(twopi*i/(2.0f*nramp)))/2.0f; cwave[2*((k1-1)+i)]*=f; cwave[2*((k1-1)+i)+1]*=f; }
    }
    free(dphi);
}
