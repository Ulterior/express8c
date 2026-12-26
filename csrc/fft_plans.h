/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
/* fft_plans.h -- the fastest FFTW plans for the lengths in fft.c, found once with FFTW_PATIENT, in the text form
 * that FFTW calls wisdom. Searching takes FFTW from seconds to minutes; reading these takes a fraction of a millisecond.
 *
 * SIMD is "avx", "sse2" or, for ARM, "neon". The steps are the same for all three, so the results are the same on every processor.
 * If a length in fft.c changes, FFTW does not find it here and makes a plan of its own. */
#ifndef FT8_FFT_PLANS_H
#define FT8_FFT_PLANS_H

/* a step of a plan: the routine, and for which problem */
#define PLAN_FLAGS " 0 #x11048 #x11048 #x0 "
#define PLAN_STEP(routine, simd, problem) "(fftwf_codelet_" routine "_" simd PLAN_FLAGS problem ")\n"
#define PLAN_LOOP(problem) "(fftwf_dft_vrank_geq1_register" PLAN_FLAGS problem ")\n"

#define FFT_PLANS(SIMD) \
    /* 1920, spectra: NH_SPEC */ \
    PLAN_LOOP("#x7c7f8f6a #x17c7c4e8 #xff8cc19d #xc41591c1") \
    PLAN_STEP("n2fv_12", SIMD, "#xcf42e93c #x94a10d29 #xc33cd544 #xaa9ab0d2") \
    PLAN_STEP("t2fv_8", SIMD, "#x4c369812 #x5539c13d #x354e27e1 #x01c1554f") \
    PLAN_STEP("t2fv_20", SIMD, "#x3bcae30f #x7d02bc18 #x1cc7910c #x47b861b7") \
    /* 96000, the recording: DS_NFFT1/2 */ \
    PLAN_STEP("t2fv_20", SIMD, "#x5881badb #xd81bea41 #x5fb62c0c #x7b8a049b") \
    PLAN_STEP("n2fv_20", SIMD, "#x7763f8e2 #x1ca173e9 #xb308b84b #xcf7f633f") \
    PLAN_LOOP("#xf54a4f2b #xa4416943 #xa986deb0 #xc2179532") \
    PLAN_LOOP("#x85c41fd8 #xfd6b744b #x2d896262 #x4a6d8f1d") \
    PLAN_STEP("t1fv_12", SIMD, "#x4aba9563 #xe5d0041c #x60ffb228 #x3c8c00bb") \
    PLAN_STEP("t3fv_20", SIMD, "#xe414514d #xbe6457a7 #x2602783e #xe9d38f7e") \
    /* 3200, a candidate: NFFT_DS */ \
    PLAN_STEP("t2bv_20", SIMD, "#x9b532b76 #x3bde0fb4 #x433c44cb #xced28a52") \
    PLAN_STEP("n2bv_16", SIMD, "#xdd689c41 #x460b26b2 #xefdef876 #xc5258b4f") \
    PLAN_STEP("t2bv_10", SIMD, "#x94b7c5f8 #x0ca97ec2 #x396768b6 #x5ab930bf") \
    PLAN_LOOP("#x0866ab73 #x57ed2c1a #x7029863b #xa670c7e0") \
    /* 45000, time refinement: TRIAL_NFFT */ \
    PLAN_LOOP("#x2b4ba1b9 #x773a5650 #x6c0cd7d0 #x05a2fd44") \
    PLAN_STEP("t1fv_15", SIMD, "#x4bb7cd0e #xa431c27d #x43a0ca9f #x6d7ac4fc") \
    PLAN_STEP("n2fv_20", SIMD, "#x77d7904a #x288cbaa5 #x5450c6c7 #x83381726") \
    PLAN_STEP("t1fv_10", SIMD, "#x31670394 #xa60501fb #x4465184d #x9f4daf97") \
    PLAN_STEP("t1fv_15", SIMD, "#x44536e56 #x8e57b26e #x39100bda #x5dc9cea9") \
    PLAN_LOOP("#x8c744ec5 #xefaaf7af #x29a14634 #x16d0a2bc") \
    /* 90000, time refinement: TRIAL_NFFT_FIX */ \
    PLAN_STEP("t1fv_15", SIMD, "#xd67b6e18 #xed498c76 #xbed37056 #xfd794ad1") \
    PLAN_LOOP("#x17163f5f #x35b2f780 #xf114371f #x20016852") \
    PLAN_STEP("t1fv_15", SIMD, "#x19d3c656 #xbf632af8 #x0ff84edd #x84d36fed") \
    PLAN_LOOP("#x5b456650 #xd587c6de #xc34fe0a2 #x2105382e") \
    PLAN_STEP("n2fv_20", SIMD, "#xfd451047 #x8c3a6e0d #xe2850cd3 #x15739eae") \
    PLAN_STEP("t3fv_20", SIMD, "#xd5fd4fb6 #xf0c5c52a #x12a46528 #x7e01f5f8")
#endif
